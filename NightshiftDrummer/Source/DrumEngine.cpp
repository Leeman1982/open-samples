#include "DrumEngine.h"

namespace ns
{
//==============================================================================
void KitModel::build (const SampleLibrary& lib)
{
    for (int s = 0; s < numSlots; ++s)
    {
        auto& c = candidates[(size_t) s];
        c.clear();
        const auto fams = juce::StringArray::fromTokens (slotDefs[s].families, ",", {});
        // family order = priority order in the list (a kick pad lists kicks before toms)
        for (const auto& fam : fams)
            for (int i = 0; i < lib.getNumSources(); ++i)
                if (lib.getSource (i).family == fam)
                    c.push_back (i);

        defaultChoice[(size_t) s] = juce::jmax (0, choiceFor (s, lib.indexOf (slotDefs[s].defaultSource)));
    }
}

int KitModel::choiceFor (int slot, int sourceIndex) const
{
    const auto& c = candidates[(size_t) slot];
    for (size_t i = 0; i < c.size(); ++i)
        if (c[i] == sourceIndex)
            return (int) i;
    return -1;
}

//==============================================================================
DrumEngine::DrumEngine (SampleLibrary& lib, const KitModel& k, juce::AudioProcessorValueTreeState& s)
    : library (lib), kit (k), state (s)
{
    for (int i = 0; i < numSlots; ++i)
    {
        auto get = [&] (const char* w) { return state.getRawParameterValue (slotParam (i, w)); };
        sp[(size_t) i] = { get ("src"), get ("lvl"), get ("pan"), get ("tune"), get ("dcy"), get ("vel"), get ("vary") };
    }
    for (int b = 0; b < numBuses; ++b)
    {
        auto get = [&] (const char* w) { return state.getRawParameterValue (busParam (b, w)); };
        bp[(size_t) b] = { get ("lvl"), get ("pan"), get ("mute"), get ("solo"), get ("room"), get ("out") };
    }
    fxDrive    = state.getRawParameterValue ("fx_drive");
    fxAge      = state.getRawParameterValue ("fx_age");
    fxComp     = state.getRawParameterValue ("fx_comp");
    fxWidth    = state.getRawParameterValue ("fx_width");
    fxRoomSize = state.getRawParameterValue ("fx_rsize");
    fxRoomDamp = state.getRawParameterValue ("fx_rdamp");
    fxOut      = state.getRawParameterValue ("fx_out");
    velCurve   = state.getRawParameterValue ("sys_velcurve");
    humanSound = state.getRawParameterValue ("sys_vary");

    rrCounters.assign ((size_t) library.getNumSources(), 0);
}

void DrumEngine::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    busBuffers.setSize (numBuses * 2, maxBlock);
    roomIn.setSize (2, maxBlock);

    room.setSampleRate (sr);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
    comp.prepare (spec);
    comp.setAttack (6.0f);
    comp.setRelease (120.0f);
    ageLP.prepare (spec);
    ageLP.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    ageHP.prepare (spec);
    ageHP.setType (juce::dsp::StateVariableTPTFilterType::highpass);

    for (auto& g : busGainL) g.reset (sr, 0.02);
    for (auto& g : busGainR) g.reset (sr, 0.02);
    outGain.reset (sr, 0.02);
    driveAmt.reset (sr, 0.05);
    widthAmt.reset (sr, 0.05);
    reset();
}

void DrumEngine::reset()
{
    for (auto& v : voices)
    {
        v.active = false;
        v.kitRef.reset();
    }
    room.reset();
    comp.reset();
    ageLP.reset();
    ageHP.reset();
}

//==============================================================================
void DrumEngine::chokeSlot (int slot, float ms)
{
    const float step = 1.0f / juce::jmax (1.0f, (float) (sampleRate * ms * 0.001));
    for (auto& v : voices)
        if (v.active && v.slot == slot)
            v.chokeStep = juce::jmax (v.chokeStep, step);
}

DrumEngine::Voice& DrumEngine::allocate (int slot)
{
    // per-pad polyphony cap
    if (slot >= 0)
    {
        int count = 0;
        Voice* oldest = nullptr;
        for (auto& v : voices)
            if (v.active && v.slot == slot && v.chokeStep <= 0.0f)
            {
                ++count;
                if (oldest == nullptr || v.order < oldest->order)
                    oldest = &v;
            }
        if (count >= maxVoicesPerSlot && oldest != nullptr)
            oldest->chokeStep = 1.0f / (float) (sampleRate * 0.012);
    }

    for (auto& v : voices)
        if (! v.active)
            return v;
    Voice* target = &voices[0];
    for (auto& v : voices)
        if (v.order < target->order)
            target = &v;
    return *target;
}

void DrumEngine::trigger (int slot, int velocity, int offset)
{
    if (slot < 0 || slot >= numSlots || velocity <= 0)
        return;

    const auto& prm = sp[(size_t) slot];
    const int choice = (int) p (prm.src);
    const Source* src = nullptr;
    std::shared_ptr<const Sf2Kit> kitRef;
    if (kit.isSf2 (slot, choice))
    {
        if (sf2 == nullptr)
            return;
        src = sf2->sourceForSlot (slot);
        kitRef = sf2;
    }
    else
    {
        const int si = kit.sourceFor (slot, choice);
        if (si < 0)
            return;
        src = &library.getSource (si);
        if (! src->ready.load (std::memory_order_acquire))
        {
            library.want (si);
            return;
        }
    }
    if (src == nullptr || src->layers.empty())
        return;

    // hi-hat: closed / pedal cut the open hat, a new open hat cuts the last one
    const int role = slotDefs[slot].hatRole;
    if (role == 1 || role == 2)
        for (int s = 0; s < numSlots; ++s)
            if (slotDefs[s].hatRole == 3)
                chokeSlot (s, role == 2 ? 18.0f : 30.0f);
    if (role == 3)
        chokeSlot (slot, 45.0f);

    Setup st;
    st.levelDb = p (prm.lvl);
    st.pan = p (prm.pan);
    st.tune = p (prm.tune);
    st.decay = p (prm.dcy);
    st.velSens = p (prm.vel);
    st.vary = p (prm.vary);
    launch (allocate (slot), *src, std::move (kitRef), slot, slotDefs[slot].bus, st, velocity, offset);
}

void DrumEngine::triggerSf2Note (int note, int velocity, int offset)
{
    if (sf2 == nullptr || velocity <= 0)
        return;
    const Source* src = sf2->sourceForNote (note);
    if (src == nullptr || src->layers.empty())
        return;
    launch (allocate (-1), *src, sf2, -1, busPerc, Setup(), velocity, offset);
}

void DrumEngine::launch (Voice& v, const Source& src, std::shared_ptr<const Sf2Kit> kitRef, int slot, int bus,
                         const Setup& st, int velocity, int offset)
{
    // SF2 exclusive classes (e.g. hi-hat groups inside a SoundFont kit)
    if (src.exclusiveClass > 0)
        for (auto& o : voices)
            if (o.active && o.src != nullptr && o.src->exclusiveClass == src.exclusiveClass
                && o.kitRef != nullptr && o.kitRef.get() == kitRef.get() && o.src != &src)
                o.chokeStep = juce::jmax (o.chokeStep, 1.0f / (float) (sampleRate * 0.02));

    const float curve = p (velCurve);
    const float v01 = std::pow (juce::jlimit (1, 127, velocity) / 127.0f, curve);
    const int vel = juce::jlimit (1, 127, (int) std::round (v01 * 127.0f));

    size_t li = 0;
    while (li + 1 < src.layers.size() && vel > src.layers[li].velHi)
        ++li;
    const Layer& layer = src.layers[li];
    if (layer.rr.empty())
        return;

    int& rr = src.index >= 0 ? rrCounters[(size_t) src.index] : sf2RR[(size_t) juce::jlimit (0, 127, src.note)];
    const Hit& hit = layer.rr[(size_t) (rr++ % (int) layer.rr.size())];
    if (hit.mics.empty() || hit.lengthSec <= 0.0)
        return;

    const bool layered = src.layers.size() > 1;
    const float vary = st.vary * p (humanSound);

    // Single-layer samples get dynamics from gain + a velocity-tracked low-pass (soft hits are darker).
    const float velGain = std::pow (v01, (layered ? 0.6f : 1.7f) * st.velSens);
    const float rrGain = juce::Decibels::decibelsToGain ((random.nextFloat() * 2.0f - 1.0f) * 1.5f * vary);

    v = Voice();
    v.active = true;
    v.slot = slot;
    v.bus = bus;
    v.src = &src;
    v.hit = &hit;
    v.kitRef = std::move (kitRef);
    v.delay = juce::jmax (0, offset);
    v.gain = src.gain * velGain * rrGain * juce::Decibels::decibelsToGain (st.levelDb, -60.0f);
    v.pan = st.pan;
    v.order = ++voiceCounter;

    const float semis = src.tune + st.tune + (random.nextFloat() * 2.0f - 1.0f) * 0.18f * vary;
    v.rate = std::pow (2.0, semis / 12.0) / sampleRate;

    float cutoff = 20000.0f;
    if (! layered)
        cutoff = juce::jlimit (1400.0f, 20000.0f, 20000.0f * std::pow (v01, 1.3f * st.velSens)
                                                    * (1.0f + (random.nextFloat() - 0.5f) * 0.2f * vary));
    v.lpCoef = cutoff >= 19000.0f ? 1.0f
                                  : 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sampleRate);

    const double len = hit.lengthSec;
    const double d = st.decay;
    v.fadeStart = d >= 0.995 ? 1.0e12 : len * d * d;
    v.fadeLen = d >= 0.995 ? 1.0 : juce::jmax (0.02, len * 0.1 * d);

}

static inline float hermite (const float* d, int len, double pos) noexcept
{
    const int i = (int) pos;
    const float f = (float) (pos - i);
    const float xm1 = i > 0 ? d[i - 1] : 0.0f;
    const float x0 = d[i];
    const float x1 = i + 1 < len ? d[i + 1] : 0.0f;
    const float x2 = i + 2 < len ? d[i + 2] : 0.0f;
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return (((a * f) - b) * f + c) * f + x0;
}

void DrumEngine::renderVoice (Voice& v, int numSamples)
{
    if (v.delay >= numSamples)
    {
        v.delay -= numSamples;
        return;
    }
    const int start = v.delay;
    v.delay = 0;
    const int n = numSamples - start;
    const Hit& hit = *v.hit;
    const double endSec = hit.lengthSec;

    float env[2048];
    int done = 0;
    while (done < n)
    {
        const int chunk = juce::jmin (2048, n - done);
        bool finished = false;
        for (int i = 0; i < chunk; ++i)
        {
            const double t = v.pos + (double) (done + i) * v.rate;
            float e = v.choke;
            if (v.chokeStep > 0.0f)
            {
                e = v.choke - v.chokeStep * (float) (done + i);
                if (e <= 0.0f) { e = 0.0f; finished = true; }
            }
            if (t > v.fadeStart)
            {
                const float f = 1.0f - (float) ((t - v.fadeStart) / v.fadeLen);
                if (f <= 0.0f) finished = true;
                e *= juce::jmax (0.0f, f);
            }
            if (t >= endSec)
            {
                e = 0.0f;
                finished = true;
            }
            if (hit.hasEnv)
                e *= hit.envelope (v.elapsed + (double) (done + i) / sampleRate);
            env[i] = e * v.gain;
        }

        int stateIdx = 0;
        for (const auto& m : hit.mics)
        {
            const auto& buf = *m.audio;
            const int bus = busForMic (m.mic, v.bus);
            const int nch = buf.getNumChannels();
            const int len = buf.getNumSamples();
            const double step = m.pitchedRate();
            const bool loop = m.loopEnd > m.loopStart + 4 && m.loopEnd <= len;
            const double loopLen = loop ? (double) (m.loopEnd - m.loopStart) : 1.0;
            float* outL = busBuffers.getWritePointer (bus * 2, start + done);
            float* outR = busBuffers.getWritePointer (bus * 2 + 1, start + done);

            const float pan = juce::jlimit (-1.0f, 1.0f, v.pan + (m.hasPan ? m.pan : 0.0f));
            const float theta = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float cl = std::cos (theta) * juce::MathConstants<float>::sqrt2;
            const float cr = std::sin (theta) * juce::MathConstants<float>::sqrt2;
            const float monoL = cl * m.gain, monoR = cr * m.gain;                     // constant power (mono)
            const float balL = juce::jmin (1.0f, cl * cl) * m.gain;                  // balance law (stereo)
            const float balR = juce::jmin (1.0f, cr * cr) * m.gain;

            for (int ch = 0; ch < juce::jmin (2, nch); ++ch)
            {
                const float* data = buf.getReadPointer (ch);
                float& lp = v.lpState[juce::jmin (31, stateIdx++)];
                float gl, gr;
                if (nch == 1) { gl = monoL; gr = monoR; }
                else          { gl = ch == 0 ? balL : 0.0f; gr = ch == 1 ? balR : 0.0f; }
                for (int i = 0; i < chunk; ++i)
                {
                    double idx = (v.pos + (double) (done + i) * v.rate) * step;
                    if (loop && idx >= (double) m.loopEnd)
                        idx = (double) m.loopStart + std::fmod (idx - (double) m.loopStart, loopLen);
                    if (idx >= (double) (len - 1))
                        break;
                    float x = hermite (data, len, idx);
                    lp += v.lpCoef * (x - lp);
                    x = lp * env[i];
                    outL[i] += x * gl;
                    outR[i] += x * gr;
                }
            }
        }

        done += chunk;
        if (finished)
        {
            v.active = false;
            v.kitRef.reset();
            return;
        }
    }

    v.pos += (double) n * v.rate;
    v.elapsed += (double) n / sampleRate;
    if (v.chokeStep > 0.0f)
        v.choke -= v.chokeStep * (float) n;
    if (v.pos >= endSec || v.choke <= 0.0f)
    {
        v.active = false;
        v.kitRef.reset();
    }
}

//==============================================================================
void DrumEngine::render (juce::AudioBuffer<float>& main, std::array<juce::AudioBuffer<float>*, numAuxOuts>& aux, int n)
{
    if (n > busBuffers.getNumSamples())   // host sent a bigger block than announced
    {
        busBuffers.setSize (numBuses * 2, n, false, false, true);
        roomIn.setSize (2, n, false, false, true);
    }
    busBuffers.clear (0, n);

    // make sure every sound currently on a pad gets decoded (lazy loading)
    for (int sl = 0; sl < numSlots; ++sl)
    {
        const int choice = (int) p (sp[(size_t) sl].src);
        if (! kit.isSf2 (sl, choice))
            library.want (kit.sourceFor (sl, choice));
    }

    int count = 0;
    for (auto& v : voices)
        if (v.active)
        {
            renderVoice (v, n);
            ++count;
        }
    activeVoices = count;

    bool anySolo = false;
    for (int b = 0; b < numBuses; ++b)
        anySolo = anySolo || p (bp[(size_t) b].solo) > 0.5f;

    auto applyBus = [&] (int b)
    {
        const auto& prm = bp[(size_t) b];
        const bool silent = p (prm.mute) > 0.5f || (anySolo && p (prm.solo) < 0.5f);
        const float g = silent ? 0.0f : juce::Decibels::decibelsToGain (p (prm.lvl), -60.0f);
        const float pan = p (prm.pan);
        busGainL[(size_t) b].setTargetValue (g * juce::jmin (1.0f, 1.0f - pan));
        busGainR[(size_t) b].setTargetValue (g * juce::jmin (1.0f, 1.0f + pan));
        const float l0 = busGainL[(size_t) b].getCurrentValue();
        const float r0 = busGainR[(size_t) b].getCurrentValue();
        busGainL[(size_t) b].skip (n);
        busGainR[(size_t) b].skip (n);
        busBuffers.applyGainRamp (b * 2, 0, n, l0, busGainL[(size_t) b].getCurrentValue());
        busBuffers.applyGainRamp (b * 2 + 1, 0, n, r0, busGainR[(size_t) b].getCurrentValue());
        const float pk = juce::jmax (busBuffers.getMagnitude (b * 2, 0, n), busBuffers.getMagnitude (b * 2 + 1, 0, n));
        busMeters[(size_t) b] = juce::jmax (pk, busMeters[(size_t) b].load() * 0.92f);
    };

    roomIn.clear (0, n);
    for (int b = 0; b < busRoom; ++b)
    {
        applyBus (b);
        const float send = p (bp[(size_t) b].room);
        if (send > 0.0001f)
        {
            roomIn.addFrom (0, 0, busBuffers, b * 2, 0, n, send);
            roomIn.addFrom (1, 0, busBuffers, b * 2 + 1, 0, n, send);
        }
    }

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.12f + 0.78f * p (fxRoomSize);
    rp.damping = p (fxRoomDamp);
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    room.setParameters (rp);
    room.processStereo (roomIn.getWritePointer (0), roomIn.getWritePointer (1), n);
    busBuffers.copyFrom (busRoom * 2, 0, roomIn, 0, 0, n);
    busBuffers.copyFrom (busRoom * 2 + 1, 0, roomIn, 1, 0, n);
    applyBus (busRoom);

    // routing: MAIN or one of the aux outputs (falls back to MAIN when that output is disabled)
    main.clear (0, n);
    for (auto* a : aux)
        if (a != nullptr)
            a->clear (0, n);

    for (int b = 0; b < numBuses; ++b)
    {
        const int out = (int) p (bp[(size_t) b].out);
        juce::AudioBuffer<float>* dst = &main;
        if (out > 0 && out <= numAuxOuts && aux[(size_t) out - 1] != nullptr)
            dst = aux[(size_t) out - 1];
        for (int ch = 0; ch < juce::jmin (2, dst->getNumChannels()); ++ch)
            dst->addFrom (ch, 0, busBuffers, b * 2 + ch, 0, n);
    }

    if (main.getNumChannels() < 2)
        return;

    // master: glue comp -> drive -> age -> width -> output
    juce::dsp::AudioBlock<float> block (main.getArrayOfWritePointers(), 2, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    const float c = p (fxComp);
    if (c > 0.001f)
    {
        comp.setThreshold (-30.0f * c);
        comp.setRatio (1.0f + 5.0f * c);
        comp.process (ctx);
        main.applyGain (0, n, juce::Decibels::decibelsToGain (10.0f * c));
    }

    driveAmt.setTargetValue (p (fxDrive));
    if (driveAmt.getTargetValue() > 0.001f || driveAmt.isSmoothing())
    {
        auto* l = main.getWritePointer (0);
        auto* r = main.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float d = driveAmt.getNextValue();
            const float g = juce::Decibels::decibelsToGain (24.0f * d);
            const float make = std::pow (g, 0.3f) / g;
            l[i] = std::tanh (g * l[i]) * make;
            r[i] = std::tanh (g * r[i]) * make;
        }
    }

    const float age = p (fxAge);
    if (age > 0.001f)
    {
        ageLP.setCutoffFrequency (20000.0f * std::pow (0.12f, age));
        ageHP.setCutoffFrequency (20.0f + 140.0f * age);
        ageLP.process (ctx);
        ageHP.process (ctx);
    }

    widthAmt.setTargetValue (p (fxWidth));
    {
        auto* l = main.getWritePointer (0);
        auto* r = main.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float w = widthAmt.getNextValue();
            const float m = 0.5f * (l[i] + r[i]);
            const float s = 0.5f * (l[i] - r[i]) * w;
            l[i] = m + s;
            r[i] = m - s;
        }
    }

    outGain.setTargetValue (juce::Decibels::decibelsToGain (p (fxOut), -60.0f));
    const float o0 = outGain.getCurrentValue();
    outGain.skip (n);
    main.applyGainRamp (0, n, o0, outGain.getCurrentValue());

    mainMeter = juce::jmax (main.getMagnitude (0, n), mainMeter.load() * 0.92f);
}
} // namespace ns
