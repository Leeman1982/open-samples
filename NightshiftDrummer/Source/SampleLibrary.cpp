#include "SampleLibrary.h"
#include "NsData.h"

namespace ns
{
SampleLibrary::SampleLibrary() : juce::Thread ("NS84 sample loader")
{
    for (int i = 0; i < NsData::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* name = NsData::namedResourceList[i];
        if (const char* data = NsData::getNamedResource (name, size))
            resources[juce::String (NsData::getNamedResourceOriginalFilename (name))] = { data, size };
    }

    const auto it = resources.find ("library.json");
    jassert (it != resources.end());
    if (it == resources.end())
        return;

    const auto json = juce::JSON::parse (juce::String::fromUTF8 (it->second.first, it->second.second));
    nativeRate = (double) json.getProperty ("samplerate", 48000);

    if (auto* arr = json.getProperty ("sources", {}).getArray())
    {
        for (const auto& s : *arr)
        {
            auto src = std::make_unique<Source>();
            src->id       = s.getProperty ("id", {}).toString();
            src->name     = s.getProperty ("name", {}).toString();
            src->family   = s.getProperty ("family", {}).toString();
            src->kit      = s.getProperty ("kit", {}).toString();
            src->desc     = s.getProperty ("desc", {}).toString();
            src->multimic = (bool) s.getProperty ("multimic", false);
            src->gain     = juce::Decibels::decibelsToGain ((float) (double) s.getProperty ("gain_db", 0.0));
            src->tune     = (float) (double) s.getProperty ("tune", 0.0);

            if (auto* layers = s.getProperty ("layers", {}).getArray())
            {
                for (int li = 0; li < layers->size(); ++li)
                {
                    const auto& l = layers->getReference (li);
                    src->layerVel.push_back ((int) l.getProperty ("vel", 127));
                    int rrCount = 0;
                    if (auto* rrs = l.getProperty ("rr", {}).getArray())
                    {
                        rrCount = rrs->size();
                        for (int ri = 0; ri < rrs->size(); ++ri)
                            if (auto* obj = rrs->getReference (ri).getDynamicObject())
                                for (const auto& prop : obj->getProperties())
                                    src->files.push_back ({ li, ri, prop.name.toString(), prop.value.toString() });
                    }
                    src->layerRRCount.push_back (rrCount);
                }
            }
            sources.push_back (std::move (src));
        }
    }
}

SampleLibrary::~SampleLibrary()
{
    stopThread (4000);
}

int SampleLibrary::indexOf (const juce::String& id) const
{
    for (size_t i = 0; i < sources.size(); ++i)
        if (sources[i]->id == id)
            return (int) i;
    return -1;
}

void SampleLibrary::startLoading()
{
    if (! loaded.load() && ! isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void SampleLibrary::loadAllNow()
{
    const juce::ScopedLock sl (loadLock);
    for (size_t i = 0; i < sources.size(); ++i)
    {
        if (! sources[i]->ready.load())
            loadSource (*sources[i]);
        progress = (float) (i + 1) / (float) sources.size();
    }
    loaded = true;
}

void SampleLibrary::run()
{
    const juce::ScopedLock sl (loadLock);
    for (size_t i = 0; i < sources.size(); ++i)
    {
        if (threadShouldExit())
            return;
        if (! sources[i]->ready.load())
            loadSource (*sources[i]);
        progress = (float) (i + 1) / (float) sources.size();
    }
    loaded = true;
}

void SampleLibrary::loadSource (Source& src)
{
    std::vector<Layer> layers (src.layerVel.size());
    for (size_t li = 0; li < layers.size(); ++li)
    {
        layers[li].velHi = src.layerVel[li];
        layers[li].rr.resize ((size_t) src.layerRRCount[li]);
    }

    for (const auto& f : src.files)
    {
        const auto it = resources.find (f.file);
        if (it == resources.end())
        {
            jassertfalse;
            continue;
        }

        std::unique_ptr<juce::AudioFormatReader> reader (
            flac.createReaderFor (new juce::MemoryInputStream (it->second.first, (size_t) it->second.second, false), true));
        if (reader == nullptr)
            continue;

        MicData md;
        md.mic = f.mic;
        const auto len = (int) reader->lengthInSamples;
        md.audio.setSize ((int) reader->numChannels, len);
        reader->read (&md.audio, 0, len, 0, true, true);
        loadedBytes += (juce::int64) md.audio.getNumChannels() * len * (juce::int64) sizeof (float);

        auto& hit = layers[(size_t) f.layer].rr[(size_t) f.rr];
        hit.length = juce::jmax (hit.length, len);
        hit.mics.push_back (std::move (md));
    }

    src.layers = std::move (layers);
    src.ready.store (true, std::memory_order_release);
}
} // namespace ns
