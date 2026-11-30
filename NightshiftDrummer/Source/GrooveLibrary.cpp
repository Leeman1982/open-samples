#include "GrooveLibrary.h"
#include "NsData.h"

namespace ns
{
static std::unique_ptr<juce::InputStream> openResource (const char* originalName)
{
    for (int i = 0; i < NsData::namedResourceListSize; ++i)
    {
        if (juce::String (NsData::getNamedResourceOriginalFilename (NsData::namedResourceList[i])) == originalName)
        {
            int size = 0;
            if (const char* d = NsData::getNamedResource (NsData::namedResourceList[i], size))
                return std::make_unique<juce::MemoryInputStream> (d, (size_t) size, false);
        }
    }
    return {};
}

GrooveLibrary::GrooveLibrary()
{
    auto stream = openResource ("grooves.zip");
    jassert (stream != nullptr);
    if (stream == nullptr)
        return;

    juce::ZipFile zip (std::move (stream));

    const int idxEntry = zip.getIndexOfFileName ("index.json");
    if (idxEntry < 0)
        return;

    std::unique_ptr<juce::InputStream> idxStream (zip.createStreamForEntry (idxEntry));
    const auto index = juce::JSON::parse (idxStream->readEntireStreamAsString());

    std::map<juce::String, int> styleLookup;
    if (auto* arr = index.getProperty ("styles", {}).getArray())
    {
        for (const auto& s : *arr)
        {
            GrooveStyle st;
            st.id   = s.getProperty ("id", {}).toString();
            st.name = s.getProperty ("name", {}).toString();
            st.bpm  = (double) s.getProperty ("bpm", 120.0);
            if (auto* sig = s.getProperty ("sig", {}).getArray(); sig != nullptr && sig->size() == 2)
            {
                st.num = (int) sig->getReference (0);
                st.den = (int) sig->getReference (1);
            }
            styleLookup[st.id] = (int) styles.size();
            styles.push_back (st);
        }
    }

    if (auto* arr = index.getProperty ("grooves", {}).getArray())
    {
        for (const auto& g : *arr)
        {
            Groove gr;
            gr.styleId = g.getProperty ("style", {}).toString();
            gr.section = g.getProperty ("section", {}).toString();
            gr.name    = g.getProperty ("name", {}).toString();
            gr.file    = g.getProperty ("file", {}).toString();
            gr.bpm     = (double) g.getProperty ("bpm", 120.0);
            gr.bars    = (int) g.getProperty ("bars", 1);
            gr.lenQn   = (double) g.getProperty ("len_qn", 4.0);
            if (auto* sig = g.getProperty ("sig", {}).getArray(); sig != nullptr && sig->size() == 2)
            {
                gr.num = (int) sig->getReference (0);
                gr.den = (int) sig->getReference (1);
            }

            const auto sIt = styleLookup.find (gr.styleId);
            if (sIt == styleLookup.end())
                continue;
            gr.styleName = styles[(size_t) sIt->second].name;

            const int entry = zip.getIndexOfFileName (gr.file);
            if (entry < 0)
                continue;
            std::unique_ptr<juce::InputStream> ms (zip.createStreamForEntry (entry));
            juce::MidiFile mf;
            if (ms == nullptr || ! mf.readFrom (*ms))
                continue;

            const double ppq = juce::jmax (1, (int) mf.getTimeFormat());
            for (int t = 0; t < mf.getNumTracks(); ++t)
            {
                const auto* track = mf.getTrack (t);
                for (const auto* e : *track)
                    if (e->message.isNoteOn())
                        gr.events.push_back ({ e->message.getTimeStamp() / ppq, e->message.getNoteNumber(),
                                               (int) e->message.getVelocity() });
            }
            std::sort (gr.events.begin(), gr.events.end(),
                       [] (const GrooveEvent& a, const GrooveEvent& b) { return a.qn < b.qn; });

            styles[(size_t) sIt->second].grooves.push_back ((int) grooves.size());
            grooves.push_back (std::move (gr));
        }
    }
}

juce::MidiFile GrooveLibrary::makeMidiFile (const std::vector<GrooveEvent>& events, double lenQn, double bpm,
                                            int num, int den, const juce::String& trackName)
{
    constexpr int ppq = 480;
    juce::MidiMessageSequence seq;

    auto name = juce::MidiMessage::textMetaEvent (3, trackName);
    name.setTimeStamp (0);
    seq.addEvent (name);
    auto tempo = juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / bpm));
    tempo.setTimeStamp (0);
    seq.addEvent (tempo);
    auto ts = juce::MidiMessage::timeSignatureMetaEvent (num, den);
    ts.setTimeStamp (0);
    seq.addEvent (ts);

    const double endTick = std::round (lenQn * ppq);
    for (const auto& e : events)
    {
        const double t = juce::jlimit (0.0, endTick - 2.0, std::round (e.qn * ppq));
        seq.addEvent (juce::MidiMessage::noteOn (10, e.note, (juce::uint8) juce::jlimit (1, 127, e.vel)), t);
        seq.addEvent (juce::MidiMessage::noteOff (10, e.note), juce::jmin (endTick - 1.0, t + ppq / 8));
    }
    auto eot = juce::MidiMessage::endOfTrack();
    eot.setTimeStamp (endTick);
    seq.addEvent (eot);
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (seq);
    return mf;
}

int GrooveLibrary::exportAll (const juce::File& folder) const
{
    int n = 0;
    for (const auto& g : grooves)
    {
        auto f = folder.getChildFile (g.file);
        f.getParentDirectory().createDirectory();
        auto mf = makeMidiFile (g.events, g.lenQn, g.bpm, g.num, g.den, g.styleName + " " + g.name);
        juce::FileOutputStream out (f);
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            if (mf.writeTo (out, 0))
                ++n;
        }
    }
    return n;
}
} // namespace ns
