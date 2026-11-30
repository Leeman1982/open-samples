#include "Sf2.h"

namespace ns
{
namespace
{
enum GenOp
{
    gStartOffs = 0, gEndOffs = 1, gStartLoopOffs = 2, gEndLoopOffs = 3, gStartCoarse = 4, gEndCoarse = 12,
    gPan = 17, gAttackVol = 34, gHoldVol = 35, gDecayVol = 36, gSustainVol = 37, gReleaseVol = 38, gInstrument = 41, gKeyRange = 43, gVelRange = 44,
    gStartLoopCoarse = 45, gAtten = 48, gEndLoopCoarse = 50, gCoarseTune = 51, gFineTune = 52, gSampleId = 53,
    gSampleModes = 54, gScaleTuning = 56, gExclusive = 57, gRootKey = 58, gNumGens = 61
};

juce::String fixedString (const char* p, int n)
{
    int len = 0;
    while (len < n && p[len] != 0)
        ++len;
    return juce::String::fromUTF8 (p, len).trim();
}

int lo (int amount) { return amount & 0xff; }
int hi (int amount) { return (amount >> 8) & 0xff; }

std::array<int, gNumGens> instDefaults()
{
    std::array<int, gNumGens> g {};
    g[8] = 13500;
    for (int i : { 21, 23, 25, 26, 27, 28, 30, 33, 34, 35, 36, 38 })
        g[(size_t) i] = -12000;
    g[gKeyRange] = 127 << 8;
    g[gVelRange] = 127 << 8;
    g[46] = -1;
    g[47] = -1;
    g[gScaleTuning] = 100;
    g[gRootKey] = -1;
    return g;
}

double timecents (int tc) { return std::pow (2.0, juce::jlimit (-12000, 8000, tc) / 1200.0); }
} // namespace

std::vector<Sf2File::Zone> Sf2File::zonesFor (const std::vector<int>& bagGen, const std::vector<Gen>& gens, int bagFrom, int bagTo) const
{
    std::vector<Zone> zones;
    for (int b = bagFrom; b < bagTo && b + 1 < (int) bagGen.size(); ++b)
    {
        Zone z;
        for (int gi = bagGen[(size_t) b]; gi < bagGen[(size_t) b + 1] && gi < (int) gens.size(); ++gi)
            z.gens.push_back (gens[(size_t) gi]);
        zones.push_back (std::move (z));
    }
    return zones;
}

bool Sf2File::open (const juce::File& f, juce::String& error)
{
    file = f;
    presets.clear();
    juce::FileInputStream in (f);
    if (! in.openedOk())
    {
        error = "CAN'T OPEN FILE";
        return false;
    }

    char id[4];
    if (in.read (id, 4) != 4 || memcmp (id, "RIFF", 4) != 0)
    {
        error = "NOT A RIFF FILE";
        return false;
    }
    in.readInt();
    in.read (id, 4);
    if (memcmp (id, "sfbk", 4) != 0)
    {
        error = "NOT A SOUNDFONT (SF2)";
        return false;
    }

    juce::MemoryBlock phdrData, pbagData, pgenData, instData, ibagData, igenData, shdrData;
    const auto total = in.getTotalLength();

    while (in.getPosition() + 8 <= total)
    {
        in.read (id, 4);
        const auto size = (juce::int64) (juce::uint32) in.readInt();
        const auto chunkStart = in.getPosition();
        if (memcmp (id, "LIST", 4) == 0)
        {
            char type[4];
            in.read (type, 4);
            const auto listEnd = chunkStart + size;
            while (in.getPosition() + 8 <= listEnd)
            {
                char sub[4];
                in.read (sub, 4);
                const auto sz = (juce::int64) (juce::uint32) in.readInt();
                const auto subStart = in.getPosition();
                auto grab = [&] (juce::MemoryBlock& mb)
                {
                    if (sz > 0 && sz < (64 << 20))
                    {
                        mb.setSize ((size_t) sz);
                        in.read (mb.getData(), (int) sz);
                    }
                };
                if (memcmp (sub, "smpl", 4) == 0)      { smplOffset = subStart; smplBytes = sz; }
                else if (memcmp (sub, "sm24", 4) == 0) { sm24Offset = subStart; sm24Bytes = sz; }
                else if (memcmp (sub, "phdr", 4) == 0) grab (phdrData);
                else if (memcmp (sub, "pbag", 4) == 0) grab (pbagData);
                else if (memcmp (sub, "pgen", 4) == 0) grab (pgenData);
                else if (memcmp (sub, "inst", 4) == 0) grab (instData);
                else if (memcmp (sub, "ibag", 4) == 0) grab (ibagData);
                else if (memcmp (sub, "igen", 4) == 0) grab (igenData);
                else if (memcmp (sub, "shdr", 4) == 0) grab (shdrData);
                in.setPosition (subStart + sz + (sz & 1));
            }
            in.setPosition (listEnd + (size & 1));
        }
        else
        {
            in.setPosition (chunkStart + size + (size & 1));
        }
    }

    if (smplOffset < 0 || phdrData.getSize() < 76 || shdrData.getSize() < 46)
    {
        error = "SF2 IS MISSING SAMPLES OR PRESETS";
        return false;
    }

    auto u16 = [] (const juce::MemoryBlock& m, size_t off) { return (int) juce::ByteOrder::littleEndianShort (static_cast<const char*> (m.getData()) + off); };
    auto s16 = [] (const juce::MemoryBlock& m, size_t off) { return (int) (juce::int16) juce::ByteOrder::littleEndianShort (static_cast<const char*> (m.getData()) + off); };
    auto u32 = [] (const juce::MemoryBlock& m, size_t off) { return (juce::uint32) juce::ByteOrder::littleEndianInt (static_cast<const char*> (m.getData()) + off); };
    auto str = [] (const juce::MemoryBlock& m, size_t off, int n) { return fixedString (static_cast<const char*> (m.getData()) + off, n); };

    phdr.clear(); inst.clear(); shdr.clear(); pbagGen.clear(); ibagGen.clear(); pgen.clear(); igen.clear();
    for (size_t o = 0; o + 38 <= phdrData.getSize(); o += 38)
        phdr.push_back ({ str (phdrData, o, 20), u16 (phdrData, o + 20), u16 (phdrData, o + 22), u16 (phdrData, o + 24) });
    for (size_t o = 0; o + 4 <= pbagData.getSize(); o += 4)
        pbagGen.push_back (u16 (pbagData, o));
    for (size_t o = 0; o + 4 <= pgenData.getSize(); o += 4)
        pgen.push_back ({ u16 (pgenData, o), s16 (pgenData, o + 2) });
    for (size_t o = 0; o + 22 <= instData.getSize(); o += 22)
        inst.push_back ({ str (instData, o, 20), u16 (instData, o + 20) });
    for (size_t o = 0; o + 4 <= ibagData.getSize(); o += 4)
        ibagGen.push_back (u16 (ibagData, o));
    for (size_t o = 0; o + 4 <= igenData.getSize(); o += 4)
        igen.push_back ({ u16 (igenData, o), s16 (igenData, o + 2) });
    for (size_t o = 0; o + 46 <= shdrData.getSize(); o += 46)
    {
        const auto* d = static_cast<const char*> (shdrData.getData()) + o;
        shdr.push_back ({ str (shdrData, o, 20), u32 (shdrData, o + 20), u32 (shdrData, o + 24), u32 (shdrData, o + 28),
                          u32 (shdrData, o + 32), u32 (shdrData, o + 36), (int) (juce::uint8) d[40], (int) (juce::int8) d[41],
                          u16 (shdrData, o + 42), u16 (shdrData, o + 44) });
    }

    // last phdr record is the terminal "EOP"
    for (int i = 0; i + 1 < (int) phdr.size(); ++i)
        presets.push_back ({ phdr[(size_t) i].name, phdr[(size_t) i].bank, phdr[(size_t) i].program, i });
    std::sort (presets.begin(), presets.end(), [] (const Preset& a, const Preset& b)
    {
        const bool da = a.bank == 128, db = b.bank == 128;
        if (da != db) return da;
        if (a.bank != b.bank) return a.bank < b.bank;
        return a.program < b.program;
    });
    if (presets.empty())
    {
        error = "NO PRESETS IN SF2";
        return false;
    }
    return true;
}

int Sf2File::findPreset (int bank, int program) const
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].bank == bank && presets[i].program == program)
            return (int) i;
    return -1;
}

std::shared_ptr<Sf2Kit> Sf2File::buildKit (int presetListIndex, juce::String& error) const
{
    if (presetListIndex < 0 || presetListIndex >= (int) presets.size())
    {
        error = "NO SUCH PRESET";
        return {};
    }
    const auto& pr = presets[(size_t) presetListIndex];
    auto kit = std::make_shared<Sf2Kit>();
    kit->path = file.getFullPathName();
    kit->fileName = file.getFileName();
    kit->presetName = pr.name;
    kit->bank = pr.bank;
    kit->program = pr.program;

    juce::FileInputStream in (file);
    if (! in.openedOk())
    {
        error = "CAN'T OPEN FILE";
        return {};
    }

    // ---- resolve preset zones x instrument zones into flat zone records
    struct Rec { int key0, key1, vel0, vel1; std::array<int, gNumGens> g; };
    std::vector<Rec> recs;

    const auto pz = zonesFor (pbagGen, pgen, phdr[(size_t) pr.index].bagIndex, phdr[(size_t) pr.index + 1].bagIndex);
    std::array<int, gNumGens> pGlobal {};
    bool pHasGlobal = false;
    for (size_t zi = 0; zi < pz.size(); ++zi)
    {
        const auto& z = pz[zi];
        const bool isGlobal = z.gens.empty() || z.gens.back().oper != gInstrument;
        if (isGlobal)
        {
            if (zi == 0)
            {
                for (const auto& gen : z.gens)
                    if (gen.oper < gNumGens) pGlobal[(size_t) gen.oper] = gen.amount;
                pHasGlobal = true;
            }
            continue;
        }
        std::array<int, gNumGens> pg = pHasGlobal ? pGlobal : std::array<int, gNumGens> {};
        int pk0 = 0, pk1 = 127, pv0 = 0, pv1 = 127;
        if (pHasGlobal)
        {
            if (pGlobal[gKeyRange] != 0) { pk0 = lo (pGlobal[gKeyRange]); pk1 = hi (pGlobal[gKeyRange]); }
            if (pGlobal[gVelRange] != 0) { pv0 = lo (pGlobal[gVelRange]); pv1 = hi (pGlobal[gVelRange]); }
        }
        int instIndex = -1;
        for (const auto& gen : z.gens)
        {
            if (gen.oper == gKeyRange) { pk0 = lo (gen.amount); pk1 = hi (gen.amount); }
            else if (gen.oper == gVelRange) { pv0 = lo (gen.amount); pv1 = hi (gen.amount); }
            else if (gen.oper == gInstrument) instIndex = gen.amount & 0xffff;
            else if (gen.oper < gNumGens) pg[(size_t) gen.oper] = gen.amount;
        }
        if (instIndex < 0 || instIndex + 1 >= (int) inst.size())
            continue;

        const auto iz = zonesFor (ibagGen, igen, inst[(size_t) instIndex].bagIndex, inst[(size_t) instIndex + 1].bagIndex);
        auto iGlobal = instDefaults();
        for (size_t k = 0; k < iz.size(); ++k)
        {
            const auto& zz = iz[k];
            const bool global = zz.gens.empty() || zz.gens.back().oper != gSampleId;
            if (global)
            {
                if (k == 0)
                    for (const auto& gen : zz.gens)
                        if (gen.oper < gNumGens) iGlobal[(size_t) gen.oper] = gen.amount;
                continue;
            }
            auto g = iGlobal;
            for (const auto& gen : zz.gens)
                if (gen.oper < gNumGens) g[(size_t) gen.oper] = gen.amount;

            const int k0 = juce::jmax (pk0, lo (g[gKeyRange])), k1 = juce::jmin (pk1, hi (g[gKeyRange]));
            const int v0 = juce::jmax (pv0, lo (g[gVelRange])), v1 = juce::jmin (pv1, hi (g[gVelRange]));
            if (k0 > k1 || v0 > v1)
                continue;
            // preset-level generators are offsets added to the instrument's
            for (int op = 0; op < gNumGens; ++op)
            {
                if (op == gKeyRange || op == gVelRange || op == gInstrument || op == gSampleId || op == gSampleModes
                    || op == gExclusive || op == gRootKey || op == 46 || op == 47 || op <= gEndLoopOffs
                    || op == gStartCoarse || op == gEndCoarse || op == gStartLoopCoarse || op == gEndLoopCoarse)
                    continue;
                g[(size_t) op] += pg[(size_t) op];
            }
            recs.push_back ({ k0, k1, v0, v1, g });
        }
    }

    if (recs.empty())
    {
        error = "PRESET HAS NO SAMPLE ZONES";
        return {};
    }

    // ---- sample cache (shared between notes)
    std::map<std::pair<juce::int64, juce::int64>, std::shared_ptr<juce::AudioBuffer<float>>> cache;
    const juce::int64 totalFrames = smplBytes / 2;
    auto readSample = [&] (juce::int64 start, juce::int64 end) -> std::shared_ptr<juce::AudioBuffer<float>>
    {
        start = juce::jlimit<juce::int64> (0, totalFrames, start);
        end = juce::jlimit<juce::int64> (start, totalFrames, end);
        const auto n = end - start;
        if (n < 4 || n > (juce::int64) 48000 * 60)
            return {};
        const auto key = std::make_pair (start, end);
        if (auto it = cache.find (key); it != cache.end())
            return it->second;

        juce::MemoryBlock raw ((size_t) n * 2);
        in.setPosition (smplOffset + start * 2);
        if (in.read (raw.getData(), (int) raw.getSize()) != (int) raw.getSize())
            return {};
        juce::MemoryBlock low;
        const bool has24 = sm24Offset >= 0 && sm24Bytes >= totalFrames;
        if (has24)
        {
            low.setSize ((size_t) n);
            in.setPosition (sm24Offset + start);
            in.read (low.getData(), (int) n);
        }
        auto buf = std::make_shared<juce::AudioBuffer<float>> (1, (int) n);
        auto* dst = buf->getWritePointer (0);
        const auto* s = static_cast<const juce::uint8*> (raw.getData());
        const auto* l = static_cast<const juce::uint8*> (low.getData());
        for (juce::int64 i = 0; i < n; ++i)
        {
            const int v16 = (juce::int16) (s[i * 2] | (s[i * 2 + 1] << 8));
            dst[i] = has24 ? (float) (v16 * 256 + (int) l[i]) / 8388608.0f : (float) v16 / 32768.0f;
        }
        kit->bytes += n * (juce::int64) sizeof (float);
        cache[key] = buf;
        return buf;
    };

    // ---- one Source per note, velocity segments -> layers
    for (int note = 0; note < 128; ++note)
    {
        std::vector<const Rec*> hits;
        for (const auto& r : recs)
            if (note >= r.key0 && note <= r.key1)
                hits.push_back (&r);
        if (hits.empty())
            continue;

        std::vector<int> bounds;
        for (const auto* r : hits)
        {
            bounds.push_back (r->vel0);
            bounds.push_back (r->vel1 + 1);
        }
        std::sort (bounds.begin(), bounds.end());
        bounds.erase (std::unique (bounds.begin(), bounds.end()), bounds.end());

        auto src = std::make_unique<Source>();
        src->id = "sf2_" + juce::String (note);
        src->note = note;
        src->name = "SF2 " + juce::MidiMessage::getMidiNoteName (note, true, true, 3);
        src->family = "sf2";
        src->kit = "SF2";
        src->desc = kit->displayName() + " note " + juce::String (note);
        src->gain = 1.0f;

        std::vector<const Rec*> previous;
        for (size_t b = 0; b + 1 < bounds.size(); ++b)
        {
            const int v0 = bounds[b], v1 = bounds[b + 1] - 1;
            std::vector<const Rec*> cover;
            for (const auto* r : hits)
                if (r->vel0 <= v0 && r->vel1 >= v1)
                    cover.push_back (r);
            if (cover.empty())
                continue;
            if (cover == previous && ! src->layers.empty())
            {
                src->layers.back().velHi = v1;
                continue;
            }
            previous = cover;

            Hit hit;
            for (const auto* r : cover)
            {
                const auto& g = r->g;
                const int sid = g[gSampleId] & 0xffff;
                if (sid < 0 || sid >= (int) shdr.size())
                    continue;
                const auto& sh = shdr[(size_t) sid];
                if (sh.type & 0x8000)          // ROM sample - not in the file
                    continue;
                const juce::int64 start = (juce::int64) sh.start + g[gStartOffs] + (juce::int64) g[gStartCoarse] * 32768;
                const juce::int64 end = (juce::int64) sh.end + g[gEndOffs] + (juce::int64) g[gEndCoarse] * 32768;
                auto buf = readSample (start, end);
                if (buf == nullptr)
                    continue;

                MicData md;
                md.mic = "SELF";
                md.audio = buf;
                md.sampleRate = sh.rate > 0 ? (double) sh.rate : 44100.0;
                md.gain = juce::Decibels::decibelsToGain (-0.04f * (float) juce::jmax (0, g[gAtten]));
                md.pan = juce::jlimit (-1.0f, 1.0f, (float) g[gPan] / 500.0f);
                md.hasPan = true;
                const int root = g[gRootKey] >= 0 ? g[gRootKey] : sh.pitch;
                md.tune = (float) ((note - root) * g[gScaleTuning]) / 100.0f + (float) g[gCoarseTune]
                          + (float) (g[gFineTune] + sh.correction) / 100.0f;
                // volume envelope -> how long this zone sounds. Drums get no note-off here, so:
                //  - zones that decay to silence play out their decay
                //  - one-shots held at sustain play to the end of the sample
                //  - looped zones get an implicit gate (>= 250 ms), then their release
                const int modes = g[gSampleModes] & 3;
                const bool wantsLoop = modes == 1 || modes == 3;
                const float eA = (float) timecents (g[gAttackVol]), eH = (float) timecents (g[gHoldVol]);
                const float eD = (float) timecents (g[gDecayVol]), eR = (float) timecents (g[gReleaseVol]);
                const float susDb = -0.1f * (float) juce::jlimit (0, 1440, g[gSustainVol]);
                const float decTo = susDb <= -96.0f ? eD : eD * (-susDb / 96.0f);
                float relAt = 1.0e9f;
                double envTotal = 1.0e9;
                if (susDb <= -96.0f)
                    envTotal = (double) (eA + eH + eD);
                else if (wantsLoop)
                {
                    relAt = juce::jmax (0.25f, eA + eH + decTo);
                    envTotal = (double) (relAt + eR);
                }
                if (! hit.hasEnv || envTotal > (double) (hit.envRelAt + hit.envR))
                {
                    hit.hasEnv = true;
                    hit.envA = eA; hit.envH = eH; hit.envD = eD; hit.envSusDb = susDb; hit.envR = eR; hit.envRelAt = relAt;
                }

                const double sampleSec = buf->getNumSamples() / md.pitchedRate();
                if (wantsLoop)
                {
                    const juce::int64 ls = (juce::int64) sh.loopStart + g[gStartLoopOffs] + (juce::int64) g[gStartLoopCoarse] * 32768 - start;
                    const juce::int64 le = (juce::int64) sh.loopEnd + g[gEndLoopOffs] + (juce::int64) g[gEndLoopCoarse] * 32768 - start;
                    if (ls >= 0 && le > ls + 8 && le <= buf->getNumSamples())
                    {
                        md.loopStart = (int) ls;
                        md.loopEnd = (int) le;
                        hit.looped = true;
                    }
                }
                if (md.loopEnd < 0 && envTotal > sampleSec)
                    envTotal = sampleSec;
                if (md.loopEnd >= 0 && envTotal > 9.0)
                    envTotal = 9.0;
                hit.lengthSec = juce::jmax (hit.lengthSec, juce::jlimit (0.02, 10.0, envTotal));
                src->exclusiveClass = juce::jmax (src->exclusiveClass, g[gExclusive]);
                hit.mics.push_back (std::move (md));
                ++kit->zoneCount;
            }
            if (hit.mics.empty())
                continue;
            Layer layer;
            layer.velHi = v1;
            layer.rr.push_back (std::move (hit));
            src->layers.push_back (std::move (layer));
        }
        if (src->layers.empty())
            continue;
        src->layerVel.clear();
        for (const auto& l : src->layers)
        {
            src->layerVel.push_back (l.velHi);
            src->layerRRCount.push_back ((int) l.rr.size());
        }
        src->ready = true;
        kit->notes[(size_t) note] = std::move (src);
    }

    // level the kit near the built-in ones: loudest zone peaks at -10 dBFS (SF2 samples are usually normalised hot)
    float kitPeak = 0.0f;
    for (const auto& src : kit->notes)
        if (src != nullptr)
            for (const auto& l : src->layers)
                for (const auto& h : l.rr)
                    for (const auto& m : h.mics)
                        kitPeak = juce::jmax (kitPeak, m.audio->getMagnitude (0, m.audio->getNumSamples()) * m.gain);
    const float trim = juce::Decibels::decibelsToGain (-10.0f) / juce::jmax (1.0e-4f, kitPeak);
    for (auto& src : kit->notes)
        if (src != nullptr)
            src->gain = trim;

    // pads -> notes (General MIDI first, then fallbacks)
    for (int s = 0; s < numSlots; ++s)
    {
        kit->slotNote[(size_t) s] = -1;
        for (const auto& t : juce::StringArray::fromTokens (slotDefs[s].sf2Notes, ",", {}))
            if (kit->notes[(size_t) juce::jlimit (0, 127, t.getIntValue())] != nullptr)
            {
                kit->slotNote[(size_t) s] = t.getIntValue();
                break;
            }
    }

    if (kit->zoneCount == 0)
    {
        error = "NO PLAYABLE SAMPLES";
        return {};
    }
    return kit;
}
} // namespace ns
