#include "Theme.h"
#include "NsData.h"

namespace ns::ui
{
static juce::Typeface::Ptr loadFace (const char* original)
{
    for (int i = 0; i < NsData::namedResourceListSize; ++i)
        if (juce::String (NsData::getNamedResourceOriginalFilename (NsData::namedResourceList[i])) == original)
        {
            int size = 0;
            if (const char* d = NsData::getNamedResource (NsData::namedResourceList[i], size))
                return juce::Typeface::createSystemTypefaceFor (d, (size_t) size);
        }
    return {};
}

static juce::Typeface::Ptr vt323()
{
    static juce::Typeface::Ptr f = loadFace ("VT323-Regular.ttf");
    return f;
}

static juce::Typeface::Ptr jersey()
{
    static juce::Typeface::Ptr f = loadFace ("Jersey10-Regular.ttf");
    return f;
}

juce::Font pixel (float h)
{
    if (auto tf = vt323())
        return juce::Font (juce::FontOptions (tf).withHeight (h));
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h * 0.8f, juce::Font::plain));
}

juce::Font block (float h)
{
    if (auto tf = jersey())
        return juce::Font (juce::FontOptions (tf).withHeight (h));
    return pixel (h);
}

void frame (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float t)
{
    g.setColour (c);
    g.drawRect (r, t);
}

void segBar (juce::Graphics& g, juce::Rectangle<float> r, float v, int segs, juce::Colour on, juce::Colour off)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    const float gap = 2.0f;
    const float w = (r.getWidth() - gap * (float) (segs - 1)) / (float) segs;
    const int lit = (int) std::round (v * (float) segs);
    for (int i = 0; i < segs; ++i)
    {
        g.setColour (i < lit ? on : off);
        g.fillRect (r.getX() + (float) i * (w + gap), r.getY(), w, r.getHeight());
    }
}

void segBarBipolar (juce::Graphics& g, juce::Rectangle<float> r, float v, int segs)
{
    const float gap = 2.0f;
    const float w = (r.getWidth() - gap * (float) (segs - 1)) / (float) segs;
    const int centre = segs / 2;
    const int target = centre + (int) std::round (juce::jlimit (-1.0f, 1.0f, v) * (float) centre);
    for (int i = 0; i < segs; ++i)
    {
        const bool lit = (i >= juce::jmin (centre, target) && i <= juce::jmax (centre, target));
        g.setColour (i == centre ? col::redDim : (lit ? col::orange : col::segOff));
        if (lit && i == centre)
            g.setColour (col::orange);
        g.fillRect (r.getX() + (float) i * (w + gap), r.getY(), w, r.getHeight());
    }
}

void vSegBar (juce::Graphics& g, juce::Rectangle<float> r, float v, int segs, float peak)
{
    const float gap = 2.0f;
    const float h = (r.getHeight() - gap * (float) (segs - 1)) / (float) segs;
    const int lit = (int) std::round (juce::jlimit (0.0f, 1.0f, v) * (float) segs);
    const int pk = peak >= 0.0f ? (int) std::round (juce::jlimit (0.0f, 1.0f, peak) * (float) segs) : -1;
    for (int i = 0; i < segs; ++i)
    {
        const float y = r.getBottom() - (float) (i + 1) * h - (float) i * gap;
        juce::Colour c = col::segOff;
        if (i < lit)
            c = i > segs * 0.85f ? col::red : (i > segs * 0.65f ? col::amber : col::orange);
        if (i == pk - 1 && pk > lit)
            c = col::amber;
        g.setColour (c);
        g.fillRect (r.getX(), y, r.getWidth(), h);
    }
}

void dots (juce::Graphics& g, juce::Rectangle<float> area, int active, int count)
{
    // "▸▸▸ • • • ◂◂◂" page indicator
    const float s = area.getHeight();
    const float spacing = s * 1.25f;
    const float total = spacing * (float) (count + 6);
    float x = area.getCentreX() - total * 0.5f;
    const float cy = area.getCentreY();
    g.setColour (col::orange);
    for (int i = 0; i < 3; ++i, x += spacing * 0.8f)
    {
        juce::Path p;
        p.addTriangle (x, cy - s * 0.35f, x, cy + s * 0.35f, x + s * 0.5f, cy);
        g.fillPath (p);
    }
    x += spacing * 0.6f;
    for (int i = 0; i < count; ++i, x += spacing)
    {
        g.setColour (i == active ? col::amber : col::redDim);
        const float d = i == active ? s * 0.62f : s * 0.38f;
        g.fillEllipse (x - d * 0.5f + s * 0.25f, cy - d * 0.5f, d, d);
    }
    x += spacing * 0.2f;
    g.setColour (col::orange);
    for (int i = 0; i < 3; ++i, x += spacing * 0.8f)
    {
        juce::Path p;
        p.addTriangle (x + s * 0.5f, cy - s * 0.35f, x + s * 0.5f, cy + s * 0.35f, x, cy);
        g.fillPath (p);
    }
}

void stripedText (juce::Graphics& g, const juce::String& s, juce::Font f, juce::Rectangle<float> r,
                  juce::Colour top, juce::Colour bottom, juce::Justification j, float stripe)
{
    juce::GlyphArrangement ga;
    ga.addFittedText (f, s, r.getX(), r.getY(), r.getWidth(), r.getHeight(), j, 1, 1.0f);
    juce::Path path;
    ga.createPath (path);
    const auto b = path.getBounds();
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (path);
    for (float y = b.getY(); y < b.getBottom(); y += stripe)
    {
        const float t = (y - b.getY()) / juce::jmax (1.0f, b.getHeight());
        g.setColour (top.interpolatedWith (bottom, t));
        g.fillRect (b.getX(), y, b.getWidth(), stripe * 0.62f);
    }
}

void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Colour c, float h, juce::Justification j)
{
    g.setColour (c);
    g.setFont (pixel (h));
    g.drawText (s, r, j, false);
}

void tag (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r)
{
    g.setColour (col::bg);
    g.fillRect (r);
    frame (g, r, col::redDim);
    text (g, s, r, col::redDim, r.getHeight() * 0.95f, juce::Justification::centred);
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::PopupMenu::backgroundColourId, col::screen);
    setColour (juce::PopupMenu::textColourId, col::orange);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::grid);
    setColour (juce::PopupMenu::highlightedTextColourId, col::amber);
    setColour (juce::TooltipWindow::backgroundColourId, col::screen);
    setColour (juce::TooltipWindow::textColourId, col::orange);
    setColour (juce::TooltipWindow::outlineColourId, col::redDim);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (auto tf = vt323())
        return tf;
    return LookAndFeel_V4::getTypefaceForFont (f);
}
} // namespace ns::ui
