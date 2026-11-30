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
    if (it != resources.end())
    {
        const auto json = juce::JSON::parse (juce::String::fromUTF8 (it->second.first, it->second.second));
        nativeRate = (double) json.getProperty ("samplerate", 48000);

        if (auto* arr = json.getProperty ("sources", {}).getArray())
        {
            for (const auto& s : *arr)
            {
                auto src = std::make_unique<Source>();
                src->index    = (int) sources.size();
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

    wanted = std::make_unique<std::atomic<bool>[]> (sources.size() + 1);
    for (size_t i = 0; i < sources.size(); ++i)
        wanted[i] = false;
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

juce::StringArray SampleLibrary::getKits() const
{
    juce::StringArray kits;
    for (const auto& s : sources)
        kits.addIfNotAlreadyThere (s->kit);
    return kits;
}

void SampleLibrary::start()
{
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void SampleLibrary::want (int index) noexcept
{
    if (index < 0 || index >= (int) sources.size())
        return;
    if (! sources[(size_t) index]->ready.load (std::memory_order_relaxed)
        && ! wanted[(size_t) index].exchange (true))
        ++pending;
}

void SampleLibrary::loadNow (int index)
{
    if (index < 0 || index >= (int) sources.size())
        return;
    const juce::ScopedLock sl (loadLock);
    auto& s = *sources[(size_t) index];
    if (! s.ready.load())
    {
        loadSource (s);
        if (wanted[(size_t) index].exchange (false))
            --pending;
    }
}

void SampleLibrary::loadAllNow()
{
    for (int i = 0; i < (int) sources.size(); ++i)
        loadNow (i);
}

void SampleLibrary::run()
{
    while (! threadShouldExit())
    {
        bool did = false;
        for (size_t i = 0; i < sources.size() && ! threadShouldExit(); ++i)
        {
            if (wanted[i].load() && ! sources[i]->ready.load())
            {
                const juce::ScopedLock sl (loadLock);
                if (! sources[i]->ready.load())
                    loadSource (*sources[i]);
                if (wanted[i].exchange (false))
                    --pending;
                did = true;
            }
        }
        if (! did)
            wait (25);
    }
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

        const auto len = (int) reader->lengthInSamples;
        auto buf = std::make_shared<juce::AudioBuffer<float>> ((int) reader->numChannels, len);
        reader->read (buf.get(), 0, len, 0, true, true);
        loadedBytes += (juce::int64) buf->getNumChannels() * len * (juce::int64) sizeof (float);

        MicData md;
        md.mic = f.mic;
        md.audio = std::move (buf);
        md.sampleRate = reader->sampleRate > 0 ? reader->sampleRate : nativeRate;

        auto& hit = layers[(size_t) f.layer].rr[(size_t) f.rr];
        hit.lengthSec = juce::jmax (hit.lengthSec, (double) len / md.sampleRate);
        hit.mics.push_back (std::move (md));
    }

    src.layers = std::move (layers);
    src.ready.store (true, std::memory_order_release);
    ++loadedCount;
}
} // namespace ns
