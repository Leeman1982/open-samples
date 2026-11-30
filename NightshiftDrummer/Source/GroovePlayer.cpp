#include "GroovePlayer.h"

namespace ns
{
GroovePlayer::GroovePlayer (const GrooveLibrary& lib, juce::AudioProcessorValueTreeState& s)
    : library (lib), state (s)
{
    pSwing = state.getRawParameterValue ("g_swing");
    pDyn   = state.getRawParameterValue ("g_dyn");
    pGhost = state.getRawParameterValue ("g_ghost");
    pPush  = state.getRawParameterValue ("g_push");
    pFeel  = state.getRawParameterValue ("g_feel");
    pIndex = state.getRawParameterValue ("g_index");
    pPlay  = state.getRawParameterValue ("g_play");
    pSync  = state.getRawParameterValue ("g_sync");
    pLoop  = state.getRawParameterValue ("g_loop");
    pHuman = state.getRawParameterValue ("g_human");
    active.reserve (4096);
}

void GroovePlayer::prepare (double sr)
{
    sampleRate = sr;
    builtIndex = -1;
}

GrooveShape GroovePlayer::currentShape() const
{
    GrooveShape sh;
    sh.swing    = pSwing->load();
    sh.dynamics = pDyn->load();
    sh.ghosts   = pGhost->load();
    sh.pushMs   = pPush->load();
    sh.feel     = (int) pFeel->load();
    return sh;
}

double GroovePlayer::shapeGroove (const Groove& g, const GrooveShape& sh, double bpm, std::vector<GrooveEvent>& out)
{
    out.clear();
    const double scale = sh.feel == 0 ? 2.0 : (sh.feel == 2 ? 0.5 : 1.0);
    const double len = g.lenQn * scale;

    // Swing the finest grid the groove actually uses: 16ths if it has off-beat 16ths, else 8ths.
    int off16 = 0;
    for (const auto& e : g.events)
    {
        const double x = e.qn * 4.0;
        const double k = std::round (x);
        if (std::abs (x - k) < 0.2 && ((long long) k) % 2 != 0)
            ++off16;
    }
    const bool grid16 = g.events.size() > 0 && off16 * 10 > (int) g.events.size();
    const double gridMul = grid16 ? 4.0 : 2.0;
    const double swingQn = sh.swing * (grid16 ? 1.0 / 12.0 : 1.0 / 6.0);
    const double pushQn = sh.pushMs * bpm / 60000.0;

    for (const auto& e : g.events)
    {
        double t = e.qn;
        const double x = t * gridMul;
        const double k = std::round (x);
        if (std::abs (x - k) < 0.2 && ((long long) k) % 2 != 0)
            t += swingQn;
        t = t * scale + pushQn;
        t = std::fmod (t, len);
        if (t < 0.0)
            t += len;

        float v = (float) e.vel;
        if (v < 56.0f)
            v *= sh.ghosts;
        if (v < 6.0f)
            continue;
        v *= sh.dynamics;
        out.push_back ({ t, e.note, juce::jlimit (1, 127, (int) std::round (v)) });
    }
    std::sort (out.begin(), out.end(), [] (const GrooveEvent& a, const GrooveEvent& b) { return a.qn < b.qn; });
    return len;
}

void GroovePlayer::process (int numSamples, const juce::Optional<juce::AudioPlayHead::PositionInfo>& pos,
                            std::vector<Trigger>& out)
{
    const int idx = (int) pIndex->load();
    const bool armed = pPlay->load() > 0.5f;
    if (! armed || idx < 0 || idx >= library.getNumGrooves())
    {
        wasArmed = false;
        uiPos = -1.0;
        return;
    }

    if (! wasArmed || restartRequested.exchange (false))
    {
        internalQn = 0.0;
        previewActive = true;     // user pressed PLAY or picked a groove
    }
    wasArmed = true;

    const Groove& g = library.getGrooves()[(size_t) idx];
    const bool hostSync = (int) pSync->load() == 0;
    const bool hostPlaying = pos.hasValue() && pos->getIsPlaying();
    double hostBpm = 0.0;
    if (pos.hasValue() && pos->getBpm().hasValue())
        hostBpm = *pos->getBpm();

    // In HOST sync, stopping the DAW stops the groove; it only previews again on a new PLAY/selection.
    if (hostSync && hostWasPlaying && ! hostPlaying)
        previewActive = false;
    hostWasPlaying = hostPlaying;

    const bool followHost = hostSync && hostPlaying && pos->getPpqPosition().hasValue();
    if (! followHost && ! previewActive)
    {
        uiPos = -1.0;
        return;
    }
    const double bpm = (hostSync && hostBpm > 1.0) ? hostBpm : g.bpm;

    const auto shape = currentShape();
    if (idx != builtIndex || shape != builtShape || std::abs (bpm - builtBpm) > 0.01)
    {
        activeLen = shapeGroove (g, shape, bpm, active);
        builtIndex = idx;
        builtShape = shape;
        builtBpm = bpm;
    }
    uiLen = activeLen;

    const double qps = bpm / 60.0 / sampleRate;
    const double start = followHost ? *pos->getPpqPosition() : internalQn;
    const double end = start + numSamples * qps;
    if (! followHost)
        internalQn = end;

    const bool loop = followHost || pLoop->load() > 0.5f;
    if (! loop && start >= activeLen)
    {
        finished = true;
        uiPos = -1.0;
        return;
    }

    const float human = pHuman->load();
    const double maxDelay = human * 0.012 * sampleRate;
    for (double base = std::floor (start / activeLen) * activeLen; base < end; base += activeLen)
    {
        if (! loop && base > 0.0)
            break;
        for (const auto& e : active)
        {
            const double t = base + e.qn;
            if (t < start)
                continue;
            if (t >= end)
                break;
            int offset = (int) ((t - start) / qps);
            int vel = e.vel;
            if (human > 0.001f)
            {
                offset += (int) (rng.nextFloat() * maxDelay);
                vel += juce::roundToInt ((rng.nextFloat() * 2.0f - 1.0f) * 14.0f * human);
            }
            out.push_back ({ juce::jlimit (0, numSamples - 1, offset), e.note, juce::jlimit (1, 127, vel) });
        }
    }
    uiPos = std::fmod (juce::jmax (0.0, end), activeLen);
}
} // namespace ns
