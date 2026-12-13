#include "BirdBank.h"
#include <mutex>

namespace
{
juce::File locateBank()
{
    // JUCE resolves currentExecutableFile to the module containing JUCE when
    // compiled into a plug-in. The host application's path is a separate value.
    auto module = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    auto dir = module.getParentDirectory();
    for (auto candidate : {dir.getParentDirectory().getChildFile("Resources/Dengue Birds.bank"),
                           dir.getChildFile("Dengue Birds.bank")})
        if (candidate.existsAsFile()) return candidate;
    return {};
}

juce::String value(const juce::var& row, const char* field)
{
    return row.getProperty(field, {}).toString();
}
}

std::shared_ptr<const BirdBank> BirdBank::acquire()
{
    static std::mutex mutex;
    static std::weak_ptr<const BirdBank> shared;
    const std::lock_guard<std::mutex> guard(mutex);
    if (auto existing = shared.lock()) return existing;
    auto fresh = load(locateBank());
    shared = fresh;
    return fresh;
}

std::shared_ptr<const BirdBank> BirdBank::load(const juce::File& file)
{
    return std::shared_ptr<const BirdBank>(new BirdBank(file));
}

BirdBank::BirdBank(const juce::File& file)
{
    if (!file.existsAsFile()) return;
    juce::ZipFile archive(file);
    const int entry = archive.getIndexOfFileName("catalog.json");
    if (entry < 0) return;
    std::unique_ptr<juce::InputStream> manifest(archive.createStreamForEntry(entry));
    // Every index returned by ZipFile for this immutable archive has a stream.
    auto data = juce::JSON::parse(manifest->readEntireStreamAsString());
    const auto* rows = data.getArray();
    if (!rows) return;
    juce::WavAudioFormat format;
    for (const auto& row : *rows)
    {
        auto index = archive.getIndexOfFileName(value(row, "filename"));
        if (index < 0) { birds.clear(); return; }
        auto stream = std::unique_ptr<juce::InputStream>(archive.createStreamForEntry(index));
        // Decode from a seekable buffer; deflated ZIP streams are forward-only.
        juce::MemoryBlock wav;
        stream->readIntoMemoryBlock(wav);
        auto source = std::make_unique<juce::MemoryInputStream>(wav, false);
        std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(source.release(), true));
        if (!reader || reader->numChannels != 1 || reader->sampleRate < 8000
            || reader->lengthInSamples < 2 || reader->lengthInSamples > 11520000)
        { birds.clear(); return; }

        auto& bird = birds.emplace_back();
        bird.id = value(row, "id");
        bird.name = value(row, "name");
        bird.scientific = value(row, "scientific");
        bird.credit = value(row, "attribution") + "\n" + value(row, "license") + "\n"
                    + value(row, "source") + "\n" + value(row, "modifications");
        bird.rate = reader->sampleRate;
        bird.pcm.setSize(1, static_cast<int>(reader->lengthInSamples));
        // This memory-backed JUCE WAV reader always succeeds and pads short files.
        reader->read(&bird.pcm, 0, bird.pcm.getNumSamples(), 0, true, false);
    }
}

juce::StringArray BirdBank::names() const
{
    juce::StringArray result;
    for (const auto& bird : birds) result.add(bird.name);
    return result;
}

int BirdBank::find(const juce::String& id) const
{
    for (size_t i = 0; i < birds.size(); ++i)
        if (birds[i].id == id) return static_cast<int>(i);
    return -1;
}

const BirdRecording* BirdBank::at(int index) const
{
    return juce::isPositiveAndBelow(index, static_cast<int>(birds.size()))
        ? &birds[static_cast<size_t>(index)] : nullptr;
}
