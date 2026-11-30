#include "Widgets.h"
#include "../PluginProcessor.h"

namespace ns::ui
{
//==============================================================================
KSlot::KSlot (int n) : number (n) {}

void KSlot::bind (juce::RangedAudioParameter* p, const juce::String& l)
{
    unbind();
    param = p;
    label = l;
    if (param != nullptr)
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        attachment->sendInitialUpdate();
        defaultNorm = param->getDefaultValue();
    }
    repaint();
}

void KSlot::bindCustom (const juce::String& l, std::function<float()> g, std::function<void (float)> s,
                        std::function<juce::String()> t, int steps, float def)
{
    unbind();
    label = l;
    getN = std::move (g);
    setN = std::move (s);
    textFn = std::move (t);
    customSteps = steps;
    defaultNorm = def;
    repaint();
}

void KSlot::unbind()
{
    attachment.reset();
    param = nullptr;
    getN = nullptr;
    setN = nullptr;
    textFn = nullptr;
    textOverride = nullptr;
    onClick = nullptr;
    customSteps = 0;
    label = {};
    bipolar = false;
    repaint();
}

float KSlot::getNorm() const
{
    if (param != nullptr) return param->getValue();
    if (getN) return getN();
    return 0.0f;
}

void KSlot::setNorm (float v, bool gesture)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (param != nullptr && attachment != nullptr)
    {
        const float real = param->convertFrom0to1 (v);
        if (gesture) attachment->setValueAsPartOfGesture (real);
        else         attachment->setValueAsCompleteGesture (real);
    }
    else if (setN)
    {
        setN (v);
    }
    repaint();
}

int KSlot::numSteps() const
{
    if (param != nullptr)
        return (param->isDiscrete() && param->getNumSteps() <= 64) ? param->getNumSteps() : 0;
    return customSteps;
}

juce::String KSlot::getValueText() const
{
    if (textOverride) return textOverride().toUpperCase();
    if (param != nullptr) return param->getCurrentValueAsText().toUpperCase();
    if (textFn) return textFn().toUpperCase();
    return "--";
}

void KSlot::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool active = param != nullptr || (bool) getN;
    frame (g, r, (dragging || isMouseOver()) && active ? col::gridHi : col::grid);
    text (g, "K" + juce::String (number), { r.getX() + 5.0f, r.getY() + 1.0f, 30.0f, 16.0f }, col::redDim, 17.0f);

    const auto bar = juce::Rectangle<float> (r.getX() + 8.0f, r.getBottom() - 15.0f, r.getWidth() - 16.0f, 7.0f);
    if (! active)
    {
        segBar (g, bar, 0.0f, 12);
        return;
    }

    text (g, label.toUpperCase(), { r.getX() + 8.0f, r.getY() + 13.0f, r.getWidth() - 12.0f, 24.0f },
          col::orange.withAlpha (0.9f), 25.0f);

    g.setColour (col::orange);
    g.setFont (pixel (juce::jmin (44.0f, r.getHeight() * 0.42f)));
    g.drawFittedText (getValueText(), juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 34.0f, r.getWidth() - 14.0f,
                                                              r.getHeight() - 54.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.55f);

    if (bipolar) segBarBipolar (g, bar, getNorm() * 2.0f - 1.0f, 13);
    else         segBar (g, bar, getNorm(), 12);
}

void KSlot::mouseDown (const juce::MouseEvent&)
{
    if (param == nullptr && ! getN)
        return;
    dragStart = getNorm();
    dragging = true;
    moved = false;
    if (attachment != nullptr)
        attachment->beginGesture();
    if (onTouch) onTouch (label, getValueText());
    repaint();
}

void KSlot::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    if (e.getDistanceFromDragStart() < 3 && ! moved)
        return;
    moved = true;
    const float dy = (float) -e.getDistanceFromDragStartY();
    const int steps = numSteps();
    float v;
    if (steps > 1)
    {
        const float pxPerStep = juce::jlimit (4.0f, 14.0f, 220.0f / (float) (steps - 1));
        v = dragStart + std::round (dy / pxPerStep) / (float) (steps - 1);
    }
    else
    {
        v = dragStart + dy / (e.mods.isShiftDown() ? 900.0f : 220.0f);
    }
    setNorm (v, true);
    if (onTouch) onTouch (label, getValueText());
}

void KSlot::mouseUp (const juce::MouseEvent&)
{
    if (dragging && attachment != nullptr)
        attachment->endGesture();
    dragging = false;
    if (! moved && onClick)
        onClick();
    repaint();
}

void KSlot::mouseDoubleClick (const juce::MouseEvent&)
{
    if (param == nullptr && ! getN)
        return;
    setNorm (defaultNorm, false);
    if (onTouch) onTouch (label, getValueText());
}

void KSlot::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (param == nullptr && ! getN)
        return;
    const int steps = numSteps();
    const float dir = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
    const float delta = steps > 1 ? dir / (float) (steps - 1) : dir * 0.02f;
    setNorm (getNorm() + delta, false);
    if (onTouch) onTouch (label, getValueText());
}

//==============================================================================
LcdButton::LcdButton (const juce::String& name, bool isToggle) : juce::Button (name)
{
    setClickingTogglesState (isToggle);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LcdButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    if (on && filledWhenOn)
    {
        g.setColour (down ? col::amber : col::orange);
        g.fillRect (r);
        ns::ui::text (g, getButtonText(), r, col::bg, textHeight, juce::Justification::centred);
        return;
    }
    if (on || down)
    {
        g.setColour (col::grid);
        g.fillRect (r);
    }
    frame (g, r, on ? col::orange : (highlighted ? col::gridHi.brighter (0.4f) : col::redDim));
    ns::ui::text (g, getButtonText(), r, on ? col::amber : (highlighted ? col::orange : col::redDim), textHeight,
          juce::Justification::centred);
}

//==============================================================================
juce::Rectangle<float> LcdList::listArea() const
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    if (header.isNotEmpty())
        r.removeFromTop (rowHeight);
    return r.reduced (2.0f, 2.0f);
}

int LcdList::visibleRows() const
{
    return juce::jmax (1, (int) (listArea().getHeight() / rowHeight));
}

void LcdList::setSelected (int row, bool scrollIntoView)
{
    selected = row;
    if (scrollIntoView && row >= 0)
    {
        const int vis = visibleRows();
        if (row < scroll) scroll = row;
        if (row >= scroll + vis) scroll = row - vis + 1;
    }
    repaint();
}

int LcdList::rowAt (juce::Point<int> p) const
{
    const auto a = listArea();
    if (! a.contains (p.toFloat()))
        return -1;
    const int row = scroll + (int) ((p.y - a.getY()) / rowHeight);
    return (numRows && row < numRows()) ? row : -1;
}

void LcdList::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    frame (g, r, col::grid);
    if (header.isNotEmpty())
    {
        auto h = r.removeFromTop (rowHeight);
        g.setColour (col::grid);
        g.fillRect (h);
        text (g, "> " + header, h.reduced (6.0f, 0.0f), col::red, rowHeight);
        if (numRows)
            text (g, juce::String (numRows()), h.reduced (6.0f, 0.0f), col::redDim, rowHeight, juce::Justification::centredRight);
    }
    const auto a = listArea();
    const int n = numRows ? numRows() : 0;
    const int vis = visibleRows();
    scroll = juce::jlimit (0, juce::jmax (0, n - vis), scroll);
    for (int i = 0; i < vis && scroll + i < n; ++i)
    {
        const int row = scroll + i;
        auto rr = juce::Rectangle<float> (a.getX(), a.getY() + (float) i * rowHeight, a.getWidth() - 8.0f, rowHeight);
        const bool sel = row == selected;
        if (sel)
        {
            g.setColour (col::grid);
            g.fillRect (rr);
        }
        const auto t = (sel ? "> " : "  ") + (rowText ? rowText (row) : juce::String());
        text (g, t, rr.reduced (4.0f, 0.0f), sel ? col::amber : col::orange, rowHeight);
        if (rowRight)
            text (g, rowRight (row), rr.reduced (4.0f, 0.0f), sel ? col::orange : col::redDim, rowHeight - 3.0f,
                  juce::Justification::centredRight);
    }
    if (n > vis)
    {
        const float th = a.getHeight() * (float) vis / (float) n;
        const float ty = a.getY() + (a.getHeight() - th) * (float) scroll / (float) (n - vis);
        g.setColour (col::segOff);
        g.fillRect (a.getRight() - 4.0f, a.getY(), 3.0f, a.getHeight());
        g.setColour (col::redDim);
        g.fillRect (a.getRight() - 4.0f, ty, 3.0f, th);
    }
}

void LcdList::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.getPosition());
    if (row >= 0)
    {
        setSelected (row, false);
        if (onClick) onClick (row, false);
    }
}

void LcdList::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int row = rowAt (e.getPosition());
    if (row >= 0 && onClick)
        onClick (row, true);
}

void LcdList::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    scroll -= (int) std::round (w.deltaY * 12.0f);
    if (std::abs (w.deltaY) > 0.0f && std::abs (w.deltaY * 12.0f) < 1.0f)
        scroll -= w.deltaY > 0 ? 1 : -1;
    repaint();
}

void LcdList::mouseDrag (const juce::MouseEvent&) {}

//==============================================================================
PadGrid::PadGrid (NightshiftProcessor& p) : proc (p)
{
    startTimerHz (30);
}

juce::Rectangle<float> PadGrid::padBounds (int slot) const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromTop (28.0f);
    const int rows = (numSlots + cols - 1) / cols;
    const float w = r.getWidth() / (float) cols;
    const float h = r.getHeight() / (float) rows;
    return { r.getX() + (float) (slot % cols) * w, r.getY() + (float) (slot / cols) * h, w, h };
}

void PadGrid::paint (juce::Graphics& g)
{
    text (g, "> PADS", { 4.0f, 0.0f, 120.0f, 26.0f }, col::red, 26.0f);
    text (g, juce::String (numSlots) + " PIECES", { 0.0f, 0.0f, (float) getWidth() - 4.0f, 26.0f }, col::redDim, 20.0f,
          juce::Justification::centredRight);

    for (int s = 0; s < numSlots; ++s)
    {
        auto r = padBounds (s).reduced (3.0f);
        const float lv = level[(size_t) s];
        g.setColour (col::screen);
        g.fillRect (r);
        if (lv > 0.01f)
        {
            g.setColour (col::orange.withAlpha (juce::jlimit (0.0f, 0.9f, lv)));
            g.fillRect (r);
        }
        frame (g, r, s == selected ? col::amber : col::grid, s == selected ? 2.0f : 1.0f);
        const bool lit = lv > 0.45f;
        text (g, slotDefs[s].name, { r.getX() + 6.0f, r.getY() + 3.0f, r.getWidth() - 10.0f, 24.0f },
              lit ? col::bg : (s == selected ? col::amber : col::orange), 24.0f);
        const int note = proc.noteForSlot (s);
        text (g, note >= 0 ? noteName (note) : juce::String ("--"),
              { r.getX() + 6.0f, r.getY() + 26.0f, r.getWidth() - 10.0f, 18.0f }, lit ? col::bg : col::redDim, 18.0f);
        text (g, proc.sourceNameFor (s), { r.getX() + 6.0f, r.getBottom() - 20.0f, r.getWidth() - 10.0f, 18.0f },
              lit ? col::bg : col::redDim, 17.0f);
    }
}

void PadGrid::mouseDown (const juce::MouseEvent& e)
{
    for (int s = 0; s < numSlots; ++s)
    {
        const auto r = padBounds (s);
        if (r.contains (e.position))
        {
            const float rel = (e.position.y - r.getY()) / r.getHeight();
            const int vel = juce::jlimit (30, 127, (int) std::round (127.0f - rel * 85.0f));
            proc.auditionPad (s, vel);
            selected = s;
            if (onSelect) onSelect (s);
            repaint();
            return;
        }
    }
}

void PadGrid::timerCallback()
{
    bool dirty = false;
    for (int s = 0; s < numSlots; ++s)
    {
        const float f = proc.padFlash[(size_t) s].exchange (0.0f);
        float& lv = level[(size_t) s];
        if (f > 0.0f)
        {
            lv = juce::jmax (lv, 0.35f + 0.65f * f);
            dirty = true;
        }
        else if (lv > 0.0f)
        {
            lv = lv < 0.02f ? 0.0f : lv * 0.82f;
            dirty = true;
        }
    }
    if (dirty)
        repaint();
}

//==============================================================================
StepRow::StepRow (NightshiftProcessor& p) : proc (p) {}

void StepRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const int gi = (int) proc.getParam ("g_index");
    if (gi < 0 || gi >= proc.grooves.getNumGrooves())
        return;
    const auto& gr = proc.grooves.getGrooves()[(size_t) gi];
    const int feel = (int) proc.getParam ("g_feel");
    const double scale = feel == 0 ? 2.0 : (feel == 2 ? 0.5 : 1.0);

    int trip = 0;
    for (const auto& e : gr.events)
    {
        const double a = e.qn * 3.0, b = e.qn * 4.0;
        if (std::abs (a - std::round (a)) < 0.06 && std::abs (b - std::round (b)) > 0.12)
            ++trip;
    }
    const double stepQn = (trip * 6 > (int) gr.events.size()) ? 1.0 / 3.0 : 0.25;
    const double barQn = gr.barQn();
    const int steps = juce::jlimit (1, 64, (int) std::round (barQn / stepQn));

    const double pos = proc.player.getPositionQn();
    const bool playing = pos >= 0.0 && proc.getParam ("g_play") > 0.5f;
    const int bar = playing ? juce::jlimit (0, gr.bars - 1, (int) std::floor (pos / (barQn * scale))) : 0;
    const double inBar = playing ? pos / scale - bar * barQn : -1.0;
    const int playStep = playing ? (int) std::floor (inBar / stepQn + 0.001) : -1;

    std::array<float, 64> lv {};
    for (const auto& e : gr.events)
    {
        const double rel = e.qn - bar * barQn;
        if (rel < -stepQn * 0.5 || rel >= barQn - stepQn * 0.5)
            continue;
        const int k = juce::jlimit (0, steps - 1, (int) std::round (rel / stepQn));
        lv[(size_t) k] = juce::jmax (lv[(size_t) k], (float) e.vel / 127.0f);
    }

    auto labelArea = r.removeFromLeft (92.0f);
    text (g, "BAR " + juce::String (bar + 1) + "/" + juce::String (gr.bars), labelArea, col::redDim, 22.0f);

    const float gap = 4.0f;
    const float w = (r.getWidth() - gap * (float) (steps - 1)) / (float) steps;
    const int stepsPerBeat = (int) std::round (1.0 / stepQn);
    for (int k = 0; k < steps; ++k)
    {
        auto sq = juce::Rectangle<float> (r.getX() + (float) k * (w + gap), r.getY() + 4.0f, w, r.getHeight() - 12.0f);
        juce::Colour c = col::segOff;
        if (lv[(size_t) k] > 0.0f)
            c = lv[(size_t) k] > 0.85f ? col::orange : (lv[(size_t) k] > 0.5f ? col::red : col::redDim);
        if (k == playStep)
            c = col::white;
        g.setColour (c);
        g.fillRect (sq);
        if (k % stepsPerBeat == 0)
        {
            g.setColour (col::redDim);
            g.fillRect (sq.getX(), r.getBottom() - 5.0f, w, 3.0f);
        }
    }
}

//==============================================================================
MixStrip::MixStrip (NightshiftProcessor& p, int b) : proc (p), bus (b)
{
    addAndMakeVisible (mute);
    addAndMakeVisible (solo);
    mute.textHeight = solo.textHeight = 20.0f;
    mute.attach (*prm ("mute"));
    solo.attach (*prm ("solo"));
    for (const char* w : { "lvl", "pan", "room", "out" })
        attachments.push_back (std::make_unique<juce::ParameterAttachment> (*prm (w), [this] (float) { repaint(); }));
}

juce::RangedAudioParameter* MixStrip::prm (const char* what) const
{
    return proc.state.getParameter (busParam (bus, what));
}

void MixStrip::resized()
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    r.removeFromTop (44.0f);
    outArea = r.removeFromBottom (24.0f);
    r.removeFromBottom (4.0f);
    auto ms = r.removeFromBottom (24.0f).toNearestInt();
    mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0));
    solo.setBounds (ms.reduced (1, 0));
    r.removeFromBottom (6.0f);
    roomArea = r.removeFromBottom (24.0f);
    r.removeFromBottom (4.0f);
    panArea = r.removeFromBottom (24.0f);
    r.removeFromBottom (6.0f);
    meterArea = r;
}

void MixStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    frame (g, r, col::grid);
    text (g, busNames[bus], { r.getX(), r.getY() + 2.0f, r.getWidth(), 22.0f }, col::orange, 24.0f, juce::Justification::centred);
    text (g, prm ("lvl")->getCurrentValueAsText(), { r.getX(), r.getY() + 22.0f, r.getWidth(), 20.0f }, col::amber, 20.0f,
          juce::Justification::centred);

    // meter (left, bright) + fader (right, dim fill with amber cap)
    const float meterDb = juce::Decibels::gainToDecibels (proc.engine.getBusMeter (bus), -60.0f);
    const float meterNorm = (meterDb + 60.0f) / 66.0f;
    if (meterNorm > peakHold || ++peakAge > 40) { peakHold = meterNorm; peakAge = 0; }
    auto m = meterArea;
    const int segs = juce::jmax (8, (int) (m.getHeight() / 9.0f));
    vSegBar (g, m.removeFromLeft (m.getWidth() * 0.5f), meterNorm, segs, peakHold);
    m.removeFromLeft (6.0f);
    const float lvlNorm = prm ("lvl")->getValue();
    g.setColour (col::segOff);
    g.fillRect (m.withSizeKeepingCentre (4.0f, m.getHeight()));
    const float fy = juce::jlimit (m.getY(), m.getBottom() - 3.0f, m.getBottom() - lvlNorm * m.getHeight());
    g.setColour (col::redDim);
    g.fillRect (m.withSizeKeepingCentre (4.0f, m.getHeight()).withTop (fy));
    g.setColour (col::amber);
    g.fillRect (m.getX(), fy - 3.0f, m.getWidth(), 7.0f);
    g.setColour (col::bg);
    g.fillRect (m.getX() + 2.0f, fy, m.getWidth() - 4.0f, 1.0f);

    text (g, "PAN " + prm ("pan")->getCurrentValueAsText(), panArea.withHeight (14.0f), col::redDim, 16.0f, juce::Justification::centred);
    segBarBipolar (g, panArea.withTrimmedTop (15.0f), prm ("pan")->getValue() * 2.0f - 1.0f, 9);
    if (bus != busRoom)
    {
        text (g, "RM " + prm ("room")->getCurrentValueAsText(), roomArea.withHeight (14.0f), col::redDim, 16.0f, juce::Justification::centred);
        segBar (g, roomArea.withTrimmedTop (15.0f), prm ("room")->getValue(), 8);
    }
    else
    {
        text (g, "RETURN", roomArea, col::redDim, 16.0f, juce::Justification::centred);
    }
    frame (g, outArea, col::grid);
    const bool aux = (int) proc.getParam (busParam (bus, "out")) > 0;
    text (g, prm ("out")->getCurrentValueAsText(), outArea, aux ? col::amber : col::redDim, 19.0f, juce::Justification::centred);
}

MixStrip::Zone MixStrip::zoneAt (juce::Point<float> p) const
{
    if (meterArea.expanded (0, 6).contains (p)) return Zone::level;
    if (panArea.contains (p)) return Zone::pan;
    if (roomArea.contains (p) && bus != busRoom) return Zone::room;
    if (outArea.contains (p)) return Zone::out;
    return Zone::none;
}

void MixStrip::mouseDown (const juce::MouseEvent& e)
{
    dragZone = zoneAt (e.position);
    auto* target = dragZone == Zone::level ? prm ("lvl") : dragZone == Zone::pan ? prm ("pan")
                 : dragZone == Zone::room ? prm ("room") : nullptr;
    if (dragZone == Zone::out)
    {
        auto* o = prm ("out");
        const int n = o->getNumSteps();
        const int cur = (int) proc.getParam (busParam (bus, "out"));
        const int next = e.mods.isPopupMenu() ? 0 : (cur + 1) % n;
        o->beginChangeGesture();
        o->setValueNotifyingHost (o->convertTo0to1 ((float) next));
        o->endChangeGesture();
        if (onTouch) onTouch (juce::String (busNames[bus]) + " OUT", o->getCurrentValueAsText());
        dragZone = Zone::none;
        return;
    }
    if (target != nullptr)
    {
        target->beginChangeGesture();
        dragStartNorm = target->getValue();
        if (dragZone == Zone::level)
        {
            // click-to-position on the fader
            const float v = 1.0f - (e.position.y - meterArea.getY()) / meterArea.getHeight();
            if (! e.mods.isShiftDown())
                dragStartNorm = juce::jlimit (0.0f, 1.0f, v);
            target->setValueNotifyingHost (dragStartNorm);
        }
        if (onTouch) onTouch (juce::String (busNames[bus]) + " " + target->getName (16).fromLastOccurrenceOf (" ", false, false).toUpperCase(),
                              target->getCurrentValueAsText());
    }
}

void MixStrip::mouseDrag (const juce::MouseEvent& e)
{
    auto* target = dragZone == Zone::level ? prm ("lvl") : dragZone == Zone::pan ? prm ("pan")
                 : dragZone == Zone::room ? prm ("room") : nullptr;
    if (target == nullptr)
        return;
    float v;
    if (dragZone == Zone::level)
        v = dragStartNorm - (float) e.getDistanceFromDragStartY() / (meterArea.getHeight() * (e.mods.isShiftDown() ? 4.0f : 1.0f));
    else
        v = dragStartNorm + (float) e.getDistanceFromDragStartX() / 120.0f;
    target->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
    if (onTouch) onTouch (juce::String (busNames[bus]), target->getCurrentValueAsText());
    repaint();
}

void MixStrip::mouseUp (const juce::MouseEvent&)
{
    auto* target = dragZone == Zone::level ? prm ("lvl") : dragZone == Zone::pan ? prm ("pan")
                 : dragZone == Zone::room ? prm ("room") : nullptr;
    if (target != nullptr)
        target->endChangeGesture();
    dragZone = Zone::none;
}

void MixStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto z = zoneAt (e.position);
    auto* target = z == Zone::level ? prm ("lvl") : z == Zone::pan ? prm ("pan") : z == Zone::room ? prm ("room") : nullptr;
    if (target != nullptr)
    {
        target->beginChangeGesture();
        target->setValueNotifyingHost (target->getDefaultValue());
        target->endChangeGesture();
    }
}

//==============================================================================
DragBox::DragBox (NightshiftProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Drag this groove (with current swing/feel/dynamics) into your DAW");
}

void DragBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool hot = isMouseOver() || dragging;
    if (hot)
    {
        g.setColour (col::grid);
        g.fillRect (r);
    }
    frame (g, r, hot ? col::amber : col::orange);
    text (g, "DRAG MIDI", r.withTrimmedRight (30.0f), hot ? col::amber : col::orange, 26.0f, juce::Justification::centred);
    // little "out of the box" arrow
    auto a = r.removeFromRight (34.0f).reduced (9.0f, 12.0f);
    g.setColour (hot ? col::amber : col::orange);
    g.drawRect (a.withTrimmedTop (a.getHeight() * 0.35f).withTrimmedRight (a.getWidth() * 0.35f), 2.0f);
    juce::Path arrow;
    arrow.startNewSubPath (a.getCentreX() - 1.0f, a.getCentreY() + 1.0f);
    arrow.lineTo (a.getRight(), a.getY());
    g.strokePath (arrow, juce::PathStrokeType (2.0f));
    g.fillRect (a.getRight() - 7.0f, a.getY(), 7.0f, 2.0f);
    g.fillRect (a.getRight() - 2.0f, a.getY(), 2.0f, 7.0f);
}

void DragBox::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    const auto file = proc.writeGrooveForDrag ((int) proc.getParam ("g_index"));
    if (! file.existsAsFile())
        return;
    dragging = true;
    if (onStatus) onStatus ("DRAG > " + file.getFileName().toUpperCase());
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                [safe = juce::Component::SafePointer<DragBox> (this)]
                                                                {
                                                                    if (safe != nullptr)
                                                                    {
                                                                        safe->dragging = false;
                                                                        safe->repaint();
                                                                    }
                                                                });
}
} // namespace ns::ui
