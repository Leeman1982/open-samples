#include "PluginEditor.h"

using namespace ns;
using namespace ns::ui;

//==============================================================================
namespace
{
void wordmark (juce::Graphics& g, juce::Rectangle<float> r, float height)
{
    stripedText (g, "NIGHTSHIFT", block (height), r, col::red, col::orange.interpolatedWith (col::red, 0.4f),
                 juce::Justification::centredLeft, juce::jmax (2.0f, height / 14.0f));
}

// Value pop-up shown while dragging a control (like the hardware's fader toast).
struct Toast : public juce::Component
{
    juce::String label, value;
    float alpha = 0.0f;
    juce::uint32 lastTouch = 0;

    void show (const juce::String& l, const juce::String& v)
    {
        label = l.toUpperCase();
        value = v.toUpperCase();
        alpha = 1.0f;
        lastTouch = juce::Time::getMillisecondCounter();
        setVisible (true);
        repaint();
    }

    void tick()
    {
        if (! isVisible())
            return;
        if (juce::Time::getMillisecondCounter() - lastTouch > 900)
        {
            alpha -= 0.12f;
            if (alpha <= 0.0f)
                setVisible (false);
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setOpacity (juce::jlimit (0.0f, 1.0f, alpha));
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (col::bg.withAlpha (alpha));
        g.fillRect (r);
        g.setColour (col::orange.withAlpha (alpha));
        g.drawRect (r, 2.0f);
        g.drawRect (r.reduced (5.0f), 1.0f);
        text (g, label, r.removeFromTop (r.getHeight() * 0.5f).withTrimmedTop (8.0f), col::white.withAlpha (alpha), 40.0f,
              juce::Justification::centred);
        text (g, value, r.withTrimmedBottom (8.0f), col::orange.withAlpha (alpha), 34.0f, juce::Justification::centred);
    }
};

// Boot screen in the style of the Nightshift 84 splash - doubles as the sample-loading progress.
struct Splash : public juce::Component
{
    explicit Splash (NightshiftProcessor& p) : proc (p) {}
    NightshiftProcessor& proc;
    float alpha = 1.0f;
    bool dismissed = false;
    int ticks = 0;
    int readyTicks = 0;

    void tick()
    {
        ++ticks;
        if (ready())
            ++readyTicks;
        if (dismissed || readyTicks > 22)
        {
            alpha -= 0.1f;
            if (alpha <= 0.0f)
            {
                setVisible (false);
                return;
            }
        }
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override { dismissed = true; }

    bool ready() const { return proc.library.getPendingCount() == 0 && proc.library.getLoadedCount() > 0; }
    float progress() const
    {
        const float loaded = (float) proc.library.getLoadedCount(), pend = (float) proc.library.getPendingCount();
        return loaded + pend > 0.0f ? loaded / (loaded + pend) : 0.0f;
    }

    void paint (juce::Graphics& g) override
    {
        g.setOpacity (juce::jlimit (0.0f, 1.0f, alpha));
        const auto r = getLocalBounds().toFloat();
        g.setColour (col::bg);
        g.fillRect (r);
        juce::Graphics::ScopedSaveState ss (g);

        const bool ok = ready();
        const float x = 40.0f;
        text (g, "> NS-84 // DRUM SAMPLER", { x, 26.0f, 600.0f, 34.0f }, col::red, 36.0f);
        text (g, "> SAMPLE FONT", { x, 60.0f, 600.0f, 34.0f }, col::red, 36.0f);
        text (g, ok ? "OK" : juce::String (juce::roundToInt (progress() * 100.0f)) + "%",
              { r.getWidth() - 200.0f, 60.0f, 160.0f, 34.0f }, col::redDim, 36.0f, juce::Justification::centredRight);
        text (g, "> GROOVE ROM " + juce::String (proc.grooves.getNumGrooves()) + "  SOUNDS " + juce::String (proc.library.getNumSources()),
              { x, 94.0f, 700.0f, 34.0f }, col::red, 36.0f);
        text (g, ok ? juce::String ("> READY") + ((ticks / 8) % 2 == 0 ? "_" : " ") : "> LOADING", { x, 128.0f, 600.0f, 34.0f },
              col::red, 36.0f);

        wordmark (g, { 140.0f, 196.0f, 860.0f, 190.0f }, 190.0f);
        text (g, "D R U M   M A C H I N E", { 150.0f, 392.0f, 560.0f, 44.0f }, col::red, 46.0f);
        text (g, "KITS & GROOVES", { 150.0f, 434.0f, 560.0f, 40.0f }, col::redDim, 40.0f);
        stripedText (g, "84", block (210.0f), { 730.0f, 360.0f, 260.0f, 180.0f }, col::orange, col::amber,
                     juce::Justification::centred, 14.0f);

        auto bar = juce::Rectangle<float> (150.0f, 560.0f, 820.0f, 34.0f);
        g.setColour (col::orange);
        g.drawRect (bar, 2.0f);
        g.fillRect (bar.reduced (5.0f).withWidth ((bar.getWidth() - 10.0f) * progress()));
        text (g, ok ? "READY" : "LOADING", { 0.0f, 604.0f, r.getWidth(), 40.0f }, col::red, 40.0f, juce::Justification::centred);
        tag (g, "NS84", { r.getWidth() - 110.0f, r.getHeight() - 52.0f, 84.0f, 32.0f });
    }
};
} // namespace

//==============================================================================
struct NightshiftEditor::Content : public juce::Component
{
    explicit Content (NightshiftProcessor& p)
        : proc (p), kitPage (p), mixPage (p), groovePage (p), fxPage (p), sysPage (p),
          pads (p), steps (p), drag (p), splash (p)
    {
        const char* names[] = { "KIT", "MIX", "GROOVE", "FX", "SYS" };
        pages = { &kitPage, &mixPage, &groovePage, &fxPage, &sysPage };
        for (int i = 0; i < 5; ++i)
        {
            auto b = std::make_unique<LcdButton> (names[i], true);
            b->setRadioGroupId (84);
            b->textHeight = 26.0f;
            b->onClick = [this, i] { show (i); };
            addAndMakeVisible (*b);
            tabs.push_back (std::move (b));
        }
        for (auto* pg : pages)
        {
            addChildComponent (*pg);
            pg->onTouch = [this] (const juce::String& l, const juce::String& v) { toast.show (l, v); };
            pg->onStatus = [this] (const juce::String& s) { setStatus (s); };
        }

        addAndMakeVisible (pads);
        pads.onSelect = [this] (int s)
        {
            kitPage.setSlot (s);
            setStatus (juce::String (slotDefs[s].name) + "  >  " + proc.sourceNameFor (s));
        };
        pads.setSelected (1);

        addAndMakeVisible (play);
        play.filledWhenOn = true;
        play.textHeight = 28.0f;
        play.attach (*proc.state.getParameter ("g_play"));

        addAndMakeVisible (steps);
        addAndMakeVisible (drag);
        drag.onStatus = [this] (const juce::String& s) { setStatus (s); };

        addChildComponent (toast);
        toast.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (splash);
        if (splash.ready())
            splash.dismissed = true;

        show (2);
        setStatus ("CLICK A GROOVE TO AUDITION  -  DRAG MIDI INTO YOUR DAW");
    }

    void show (int i)
    {
        current = i;
        for (int p = 0; p < 5; ++p)
        {
            pages[(size_t) p]->setVisible (p == i);
            tabs[(size_t) p]->setToggleState (p == i, juce::dontSendNotification);
        }
    }

    void setStatus (const juce::String& s)
    {
        status = s.toUpperCase();
        repaint (footer);
    }

    void resized() override
    {
        int x = 470;
        for (auto& t : tabs)
        {
            t->setBounds (x, 10, 94, 32);
            x += 100;
        }
        const juce::Rectangle<int> pageArea (12, 56, 700, 530);
        for (auto* pg : pages)
            pg->setBounds (pageArea);
        pads.setBounds (726, 56, 382, 530);
        bottom = { 12, 594, 1096, 116 };
        play.setBounds (22, 602, 110, 40);
        drag.setBounds (bottom.getRight() - 222, 602, 212, 40);
        groovLabel = { 146, 600, 700, 44 };
        steps.setBounds (22, 648, 1076, 36);
        footer = { 22, 686, 1076, 22 };
        toast.setBounds (pageArea.getCentreX() - 160, pageArea.getCentreY() - 60, 320, 120);
        splash.setBounds (getLocalBounds());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);

        // header
        wordmark (g, { 14.0f, 2.0f, 240.0f, 48.0f }, 46.0f);
        stripedText (g, "84", block (46.0f), { 252.0f, 2.0f, 60.0f, 48.0f }, col::orange, col::amber,
                     juce::Justification::centredLeft, 3.5f);
        text (g, "DRUMMER", { 312.0f, 6.0f, 150.0f, 22.0f }, col::red, 24.0f);
        text (g, "KITS & GROOVES", { 312.0f, 26.0f, 150.0f, 20.0f }, col::redDim, 20.0f);

        const double host = proc.hostBpm.load();
        const int gi = (int) proc.getParam ("g_index");
        double bpm = host > 1.0 ? host : 120.0;
        if ((int) proc.getParam ("g_sync") == 1 && gi >= 0 && gi < proc.grooves.getNumGrooves())
            bpm = proc.grooves.getGrooves()[(size_t) gi].bpm;
        g.setColour (col::orange);
        g.fillRect (970.0f, 18.0f, 8.0f, 18.0f);
        text (g, juce::String (juce::roundToInt (bpm)), { 986.0f, 8.0f, 80.0f, 38.0f }, col::orange, 40.0f);
        text (g, "BPM", { 1056.0f, 18.0f, 52.0f, 24.0f }, col::redDim, 22.0f);

        // bottom transport panel
        g.setColour (col::screen);
        g.fillRect (bottom);
        frame (g, bottom.toFloat(), col::grid);
        if (gi >= 0 && gi < proc.grooves.getNumGrooves())
        {
            const auto& gr = proc.grooves.getGrooves()[(size_t) gi];
            text (g, gr.styleName + " / " + gr.name, groovLabel.toFloat().withHeight (26.0f), col::amber, 30.0f);
            text (g, juce::String (gr.num) + "/" + juce::String (gr.den) + "  " + juce::String (gr.bars) + " BAR  ORIG "
                         + juce::String ((int) gr.bpm) + " BPM  #" + juce::String (gi + 1) + " OF "
                         + juce::String (proc.grooves.getNumGrooves()),
                  groovLabel.toFloat().withTrimmedTop (26.0f), col::redDim, 20.0f);
        }
        text (g, status, footer.toFloat().withTrimmedRight (90.0f), col::redDim, 21.0f);
        tag (g, "NS84", footer.toFloat().removeFromRight (64.0f));
    }

    void tick()
    {
        splash.tick();
        toast.tick();
        pages[(size_t) current]->refresh();
        steps.repaint();

        if (proc.player.consumeFinished())
            proc.setParam ("g_play", 0.0f);

        const int gi = (int) proc.getParam ("g_index");
        const double bpm = proc.hostBpm.load();
        if (gi != lastIndex || std::abs (bpm - lastBpm) > 0.01)
        {
            lastIndex = gi;
            lastBpm = bpm;
            repaint();
        }
    }

    NightshiftProcessor& proc;
    KitPage kitPage;
    MixPage mixPage;
    GroovePage groovePage;
    FxPage fxPage;
    SysPage sysPage;
    std::array<Page*, 5> pages {};
    std::vector<std::unique_ptr<LcdButton>> tabs;
    PadGrid pads;
    LcdButton play { "PLAY", true };
    StepRow steps;
    DragBox drag;
    Toast toast;
    Splash splash;

    juce::Rectangle<int> bottom, groovLabel, footer;
    juce::String status;
    int current = 2;
    int lastIndex = -2;
    double lastBpm = -1.0;
};

//==============================================================================
NightshiftEditor::NightshiftEditor (NightshiftProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    content->setBounds (0, 0, baseW, baseH);
    addAndMakeVisible (*content);
    tooltips = std::make_unique<juce::TooltipWindow> (this, 700);

    setResizable (true, true);
    setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

NightshiftEditor::~NightshiftEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void NightshiftEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
}

void NightshiftEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    content->setTransform (juce::AffineTransform::scale (s));
}

void NightshiftEditor::showPage (int index)  { content->show (index); }
void NightshiftEditor::selectPad (int slot)  { content->pads.setSelected (slot); content->kitPage.setSlot (slot); }
void NightshiftEditor::dismissSplash()       { content->splash.setVisible (false); }
juce::Component& NightshiftEditor::getContent() { return *content; }

void NightshiftEditor::timerCallback()
{
    content->tick();
}
