#include "UpdatePanelTests.h"
#include "BirdsProcessor.h"
#include "BirdsEditor.h"
#include "BirdsLanguages.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <stdexcept>
#include <vector>

namespace {
using Signal = std::vector<float>;
constexpr int blockSize = 256;
constexpr int note = 60;

void require(bool value, const juce::String& message)
{
    if (!value)
        throw std::runtime_error(message.toStdString());
}

class Bank
{
public:
    Bank() : zip(juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                     .getSiblingFile("Dengue Birds.bank"))
    {
        auto manifest = stream("catalog.json");
        entries = juce::JSON::parse(*manifest);
        require(entries.isArray() && entries.size() > 0, "Empty or invalid catalog.json");
    }

    juce::String field(int index, const juce::String& key) const
    {
        return entries[index].getProperty(key, {}).toString();
    }

    std::unique_ptr<juce::AudioFormatReader> wave(int index)
    {
        juce::WavAudioFormat format;
        juce::MemoryBlock bytes;
        stream(field(index, "filename"))->readIntoMemoryBlock(bytes);
        auto seekable = std::make_unique<juce::MemoryInputStream>(std::move(bytes));
        auto* reader = format.createReaderFor(seekable.release(), true);
        require(reader != nullptr, "Invalid WAV for " + field(index, "id"));
        return std::unique_ptr<juce::AudioFormatReader>(reader);
    }

    int size() const { return entries.size(); }

private:
    std::unique_ptr<juce::InputStream> stream(const juce::String& name)
    {
        const int index = zip.getIndexOfFileName(name);
        require(index >= 0, "Bank file missing: " + name);
        auto result = std::unique_ptr<juce::InputStream>(zip.createStreamForEntry(index));
        require(result != nullptr, "Unreadable bank entry: " + name);
        return result;
    }

    juce::ZipFile zip;
    juce::var entries;
};

juce::RangedAudioParameter& param(BirdsProcessor& p, const juce::String& id)
{
    for (auto* item : p.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(item))
            if (ranged->paramID == id)
                return *ranged;
    throw std::runtime_error(("Missing parameter " + id).toStdString());
}

void set(BirdsProcessor& p, const juce::String& id, float nativeValue)
{
    auto& parameter = param(p, id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(nativeValue));
}

void dry(BirdsProcessor& p, int species)
{
    set(p, "species", static_cast<float>(species));
    set(p, "gain", 1.0f);
    set(p, "tone", 1.0f);
    set(p, "vowel", .45f);
    set(p, "voice", .5f);
    set(p, "attack", .002f);
    set(p, "release", .045f);
    set(p, "time", .233f);
    set(p, "feedback", .36f);
    for (const auto* name : {"drive", "echo", "space", "glide", "vibrato"})
        set(p, name, 0.0f);
}

// Render the exact sample offsets a DAW would pass to the processor. Return
// the left channel, and check finiteness on both instrument outputs.
Signal render(BirdsProcessor& p, int frames, const juce::MidiBuffer& events)
{
    Signal result;
    result.reserve(static_cast<size_t>(frames));
    for (int start = 0; start < frames; start += blockSize)
    {
        const int count = std::min(blockSize, frames - start);
        juce::AudioBuffer<float> audio(2, count);
        audio.clear();
        juce::MidiBuffer midi;
        midi.addEvents(events, start, count, -start);
        p.processBlock(audio, midi);
        for (int c = 0; c < audio.getNumChannels(); ++c)
        {
            const auto* data = audio.getReadPointer(c);
            require(std::all_of(data, data + count, [](float v) { return std::isfinite(v); }),
                    "Non-finite audio");
        }
        const auto* left = audio.getReadPointer(0);
        result.insert(result.end(), left, left + count);
    }
    return result;
}

Signal render(BirdsProcessor& processor, int frames, int on = -1, int off = -1)
{
    juce::MidiBuffer events;
    if (on >= 0)
        events.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(127)), on);
    if (off >= 0)
        events.addEvent(juce::MidiMessage::noteOff(1, note), off);
    return render(processor, frames, events);
}

double energy(const Signal& signal)
{
    double value = 0.0;
    for (auto sample : signal)
        value += static_cast<double>(sample) * sample;
    return value;
}

double difference(const Signal& a, const Signal& b)
{
    require(a.size() == b.size(), "Incompatible render lengths");
    double value = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        const double delta = static_cast<double>(a[i]) - b[i];
        value += delta * delta;
    }
    return value;
}

void checkSamples(BirdsProcessor& p, Bank& bank)
{
    require(p.speciesNames().size() == bank.size(), "Selector count disagrees with bank");
    constexpr int offset = 139;
    for (int species = 0; species < bank.size(); ++species)
    {
        const auto id = bank.field(species, "id");
        require(p.speciesScientific(species) == bank.field(species, "scientific"), id + ": wrong selector order");
        require(p.speciesCredit(species).isNotEmpty(), id + ": missing displayed credit");
        auto wav = bank.wave(species);
        const int frames = static_cast<int>(std::min<juce::int64>(wav->lengthInSamples, juce::roundToInt(5.0 * wav->sampleRate)));
        require(frames > 1000 && wav->numChannels == 1, id + ": invalid mono recording");
        juce::AudioBuffer<float> reference(1, frames);
        require(wav->read(&reference, 0, frames, 0, true, false), id + ": WAV decode failed");

        dry(p, species);
        p.prepareToPlay(wav->sampleRate, blockSize);
        const auto played = render(p, frames + offset, offset);
        require(std::all_of(played.begin(), played.begin() + offset, [](float v) { return v == 0.0f; }),
                id + ": output before MIDI note");
        // Compare the recorded waveform after the short attack. An unrelated
        // sound or a fallback oscillator cannot pass normalized correlation.
        double dot = 0.0, sourceEnergy = 0.0, outputEnergy = 0.0;
        const auto* source = reference.getReadPointer(0);
        for (int i = juce::roundToInt(0.02 * wav->sampleRate); i < frames * 3 / 4; ++i)
        {
            const double input = source[i];
            const double output = played[static_cast<size_t>(offset + i)];
            dot += input * output;
            sourceEnergy += input * input;
            outputEnergy += output * output;
        }
        const double correlation = dot / std::sqrt(std::max(1.0e-20, sourceEnergy * outputEnergy));
        require(outputEnergy > 1.0e-6 && correlation > 0.95,
                id + ": rendered/source waveform correlation " + juce::String(correlation, 5));
        std::cout << id << " correlation=" << correlation << '\n';
        p.releaseResources();
    }
}

void checkEffects(BirdsProcessor& p, Bank& bank)
{
    // Use the recording with the strongest first second. This keeps the
    // comparison meaningful for quiet species and recordings with lead-in.
    double best = -1;
    int species = 0;
    for (int i = 0; i < bank.size(); ++i)
    {
        auto wav = bank.wave(i);
        const int n = static_cast<int>(std::min<juce::int64>(wav->lengthInSamples, juce::roundToInt(wav->sampleRate)));
        juce::AudioBuffer<float> buf(1, n);
        require(wav->read(&buf, 0, n, 0, true, false), "Could not decode effect reference");
        const double level = buf.getRMSLevel(0, 0, n);
        if (level > best) { best = level; species = i; }
    }
    const auto play = [&](const char* effect, float value) {
        dry(p, species);
        if (effect != nullptr)
            set(p, effect, value);
        p.prepareToPlay(48000.0, blockSize);
        auto output = render(p, 120000, 17, 48000);
        p.releaseResources();
        return output;
    };
    const auto baseline = play(nullptr, 0.0f);
    const double baselineEnergy = energy(baseline);
    require(baselineEnergy > 1.0e-6, "Dry reference is silent");
    require(std::all_of(baseline.begin() + 72000, baseline.end(), [](float v) { return std::abs(v) < 1.0e-6f; }),
            "Note-off did not release the dry voice");
    require(energy(play("gain", 0.0f)) < baselineEnergy * 1.0e-5, "Gain at zero is audible");
    for (const auto* id : {"tone", "drive", "echo", "space"})
    {
        const auto wet = play(id, juce::String(id) == "tone" ? 0.0f : 1.0f);
        require(difference(wet, baseline) > baselineEnergy * 1.0e-6, juce::String(id) + ": inaudible parameter change");
    }
    juce::MidiBuffer phrase;
    phrase.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(127)), 29);
    phrase.addEvent(juce::MidiMessage::noteOn(1, 72, static_cast<juce::uint8>(113)), 9631);
    phrase.addEvent(juce::MidiMessage::noteOff(1, 60), 11341);
    phrase.addEvent(juce::MidiMessage::noteOff(1, 72), 20127);
    const auto phraseWith = [&](const char* effect, float value, bool delay) {
        dry(p, species);
        if (delay) set(p, "echo", .85f);
        if (effect != nullptr) set(p, effect, value);
        p.prepareToPlay(48000.0, blockSize);
        return render(p, 96000, phrase);
    };
    const auto plain = phraseWith(nullptr, 0, false);
    const auto delayed = phraseWith(nullptr, 0, true);
    for (const auto* effect : {"vowel", "voice", "glide", "vibrato", "attack", "release"}) {
        const auto changed = phraseWith(effect, .8f, false);
        require(difference(plain, changed) > energy(plain) * 1e-5,
                juce::String(effect) + ": no response to changing Power control");
    }
    for (const auto* effect : {"time", "feedback"}) {
        const auto changed = phraseWith(effect, .8f, true);
        require(difference(delayed, changed) > energy(delayed) * 1e-5,
                juce::String(effect) + ": delay did not respond");
    }
    dry(p, species);
    p.prepareToPlay(44100.0, blockSize);
    require(energy(render(p, 4096)) == 0.0, "Spontaneous instrument output");
    p.previewNote(true);
    require(energy(render(p, 44100)) > 1.0e-6, "Preview did not produce audio");
    p.previewNote(false);
    render(p, 11025);
    require(energy(render(p, 4096)) < 1.0e-8, "Preview release did not silence the instrument");
    p.releaseResources();
}

void checkMidiActivity(BirdsProcessor& p, Bank& bank)
{
    const int species = 0;
    const auto recording = bank.wave(species);
    const int rate = juce::roundToInt(recording->sampleRate);
    dry(p, species);
    set(p, "gain", 0.0f); // The editor must follow voices even with the output muted.
    set(p, "release", .1f);
    p.prepareToPlay(rate, blockSize);
    const auto before = p.noteGeneration();
    require(p.voiceActivity() == 0, "No note is active before host input");

    juce::MidiBuffer held;
    held.addEvent(juce::MidiMessage::noteOn(2, 62, static_cast<juce::uint8>(112)), 93);
    held.addEvent(juce::MidiMessage::controllerEvent(2, 64, 127), 151);
    held.addEvent(juce::MidiMessage::noteOff(2, 62), 213);
    render(p, blockSize, held);
    require(p.noteGeneration() == before + 1 && p.voiceActivity() > 0.9f,
            "Host note or sustain pedal failed to drive the editor");
    const int longHold = static_cast<int>(recording->lengthInSamples * 3 + 103);
    require(energy(render(p, longHold)) < 1e-10 && p.voiceActivity() > 0.9f,
            "Muted MIDI activity ended at the first sample boundary");

    juce::MidiBuffer otherChannel;
    otherChannel.addEvent(juce::MidiMessage::controllerEvent(3, 64, 0), 39);
    render(p, blockSize, otherChannel);
    require(p.voiceActivity() > 0.9f, "Unrelated channel released a sustained note");
    juce::MidiBuffer liftPedal;
    liftPedal.addEvent(juce::MidiMessage::controllerEvent(2, 64, 0), 71);
    render(p, blockSize, liftPedal);
    render(p, blockSize); // Entire observation block is inside the release.
    require(p.voiceActivity() > 0 && p.voiceActivity() < 1, "Voice activity ignored the release envelope");
    render(p, rate / 5);
    require(p.voiceActivity() == 0 && p.noteGeneration() == before + 1,
            "Animation remained active after the pedal and release ended");

    // Even a very short host note must be observable between editor timer ticks.
    juce::MidiBuffer tap;
    tap.addEvent(juce::MidiMessage::noteOn(4, 84, static_cast<juce::uint8>(70)), 139);
    tap.addEvent(juce::MidiMessage::noteOff(4, 84), 150);
    render(p, rate / 4, tap);
    require(p.noteGeneration() == before + 2 && p.voiceActivity() == 0,
            "Short MIDI note lost or latched in the UI bridge");
    p.releaseResources();

    // Compare a short event with an otherwise identical held note. Anything
    // before the exact note-off sample must be the same, even inside a block.
    dry(p, species);
    p.prepareToPlay(rate, blockSize);
    constexpr int on = 139;
    const int searchFrames = static_cast<int>(recording->lengthInSamples * 3 / 4);
    juce::AudioBuffer<float> source(1, searchFrames);
    require(recording->read(&source, 0, searchFrames, 0, true, false), "Could not choose note-off position");
    int off = blockSize + 83;
    float largest = -1.f;
    for (int at = blockSize + 83; at - on + blockSize < searchFrames; at += blockSize) {
        const auto loudness = source.getRMSLevel(0, at - on, blockSize);
        if (loudness > largest) { largest = loudness; off = at; }
    }
    const int end = off + rate / 7;
    const auto sustained = render(p, end, on);
    p.prepareToPlay(rate, blockSize);
    const auto stopped = render(p, end, on, off);
    require(std::equal(stopped.begin(), stopped.begin() + off, sustained.begin()),
            "Note-off changed samples before its MIDI offset");
    bool diverged = false;
    for (int i = off; i < off + rate / 20; ++i)
        diverged |= std::abs(stopped[static_cast<size_t>(i)] - sustained[static_cast<size_t>(i)]) > 1e-6f;
    require(diverged, "Note-off did not alter the sounding voice");
    require(std::all_of(stopped.begin() + off + rate / 16, stopped.end(),
                        [](float x) { return std::abs(x) < 1e-6f; }),
            "Dry instrument stayed active past release");
    p.releaseResources();
}

void checkState(BirdsProcessor& p, Bank& bank)
{
    const juce::StringArray ids { "species", "gain", "tone", "drive", "echo", "space", "vowel", "voice",
                                  "glide", "vibrato", "time", "feedback", "attack", "release" };
    std::vector<float> saved;
    for (int i = 0; i < ids.size(); ++i)
    {
        auto& control = param(p, ids[i]);
        const float position = static_cast<float>(i + 1) / static_cast<float>(ids.size() + 1);
        set(p, ids[i], i == 0 ? static_cast<float>(bank.size() - 1) : control.convertFrom0to1(position));
        saved.push_back(param(p, ids[i]).getValue());
    }
    p.setLanguage("ja");
    juce::MemoryBlock data;
    p.getStateInformation(data);
    require(data.getSize() > 0, "Empty host state");
    juce::TemporaryFile tempPreference;
    const auto preference = tempPreference.getFile();
    BirdsProcessor fresh{preference};
    require(!preference.existsAsFile(), "Creating a new instance wrote user preferences");
    fresh.setLanguage("ar");
    require(preference.loadFileAsString().trim() == "ar", "User preference did not save");
    fresh.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    require(fresh.language() == "ja", "Restoring a session lost the editor language");
    require(preference.loadFileAsString().trim() == "ar", "Host recall changed the global language");
    require(BirdsProcessor(preference).language() == "ar", "New instance did not recall the selected language");
    for (int i = 0; i < ids.size(); ++i)
        require(std::abs(param(fresh, ids[i]).getValue() - saved[static_cast<size_t>(i)]) < 0.0001f,
                "Lost state for " + ids[i]);

    // Build the exact APVTS payload used by 0.1.0. An existing 0.1.1
    // instance may already have non-neutral settings when the host loads it.
    juce::ValueTree legacy("DengueBirds");
    const int legacySpecies = bank.size() / 2;
    legacy.setProperty("birdID", bank.field(legacySpecies, "id"), nullptr);
    const std::array<float, 6> legacyValues { 0.f, .31f, .82f, .19f, .43f, .23f };
    for (int i = 0; i < 6; ++i) {
        juce::ValueTree node("PARAM");
        node.setProperty("id", ids[i], nullptr);
        node.setProperty("value", legacyValues[static_cast<size_t>(i)], nullptr);
        legacy.appendChild(node, nullptr);
    }
    for (int i = 6; i < ids.size(); ++i) {
        auto& control = param(fresh, ids[i]);
        control.setValueNotifyingHost(control.getDefaultValue() < .5f ? .88f : .12f);
        require(std::abs(control.getValue() - control.getDefaultValue()) > .1f, "Legacy test setup failed");
    }
    juce::MemoryBlock packedLegacy;
    juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), packedLegacy);
    fresh.setStateInformation(packedLegacy.getData(), static_cast<int>(packedLegacy.getSize()));
    require(fresh.language() == "ja", "A legacy preset changed the current language");
    legacy.setProperty("uiLanguage", "invalid-lang", nullptr);
    juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), packedLegacy);
    fresh.setStateInformation(packedLegacy.getData(), static_cast<int>(packedLegacy.getSize()));
    fresh.setLanguage("invalid-lang");
    require(fresh.language() == "ja" && preference.loadFileAsString().trim() == "ar",
            "An unknown locale changed the session or preference");
    for (int i = 0; i < ids.size(); ++i) {
        auto& control = param(fresh, ids[i]);
        const float expected = i >= 6 ? control.getDefaultValue()
            : control.convertTo0to1(i == 0 ? static_cast<float>(legacySpecies) : legacyValues[static_cast<size_t>(i)]);
        require(std::abs(control.getValue() - expected) < .0001f,
                "0.1.0 preset did not restore " + ids[i]);
    }
}

void checkHostBoundaries()
{
    std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    auto& p = dynamic_cast<BirdsProcessor&>(*plugin);
    require(!plugin->producesMidi() && plugin->getNumPrograms() == 1
                && plugin->getCurrentProgram() == 0 && plugin->getProgramName(0).isEmpty(),
            "Unexpected host program or MIDI output");
    plugin->setCurrentProgram(1);
    plugin->changeProgramName(0, "Other");
    require(plugin->getCurrentProgram() == 0 && plugin->getProgramName(0).isEmpty(),
            "Host program contract changed");
    auto layout = plugin->getBusesLayout();
    require(plugin->checkBusesLayoutSupported(layout), "Stereo layout refused");
    layout.outputBuses.set(0, juce::AudioChannelSet::quadraphonic());
    require(!p.isBusesLayoutSupported(layout), "Quadraphonic layout accepted");
    layout.outputBuses.set(0, juce::AudioChannelSet::mono());
    require(plugin->setBusesLayout(layout), "Mono layout refused");
    layout.inputBuses.add(juce::AudioChannelSet::stereo());
    require(!p.isBusesLayoutSupported(layout), "Audio input accepted by a synthesizer");

    juce::MidiBuffer events;
    juce::AudioBuffer<float> mono(1, blockSize), empty(1, 0), noOutputs(0, blockSize);
    mono.setSample(0, 0, .9f);
    p.processBlock(mono, events);
    require(mono.getMagnitude(0, blockSize) == 0.f, "Unprepared processor leaked audio");
    p.prepareToPlay(std::numeric_limits<double>::quiet_NaN(), blockSize);
    p.processBlock(empty, events);
    p.processBlock(noOutputs, events);
    dry(p, 0);
    set(p, "feedback", 0.f);
    const double dryTail = p.getTailLengthSeconds();
    set(p, "echo", .8f);
    const double oneRepeat = p.getTailLengthSeconds();
    set(p, "feedback", .65f);
    const double repeated = p.getTailLengthSeconds();
    set(p, "space", .7f);
    require(dryTail > 0 && oneRepeat > dryTail && repeated > oneRepeat
                && p.getTailLengthSeconds() >= repeated + 4.,
            "Host tail length did not include the active sends");
    require(p.speciesScientific(-1).isEmpty() && p.speciesCredit(9999).contains("Dengue Birds.bank"),
            "Invalid selection returned another bird's credit");

    events.addEvent(juce::MidiMessage::noteOn(1, 60, 1.f), 9);
    events.addEvent(juce::MidiMessage::midiClock(), 10);
    const uint8_t sysex[] {0x7d, 0x30, 0x31, 0x32};
    events.addEvent(juce::MidiMessage::createSysExMessage(sysex, sizeof(sysex)), 11);
    events.addEvent(juce::MidiMessage::programChange(1, 3), 12);
    for (const auto cc : {1, 5, 12, 13, 91})
        events.addEvent(juce::MidiMessage::controllerEvent(1, cc, 80), 30);
    p.processBlock(mono, events);
    p.syncKeyboardDisplay();
    require(events.isEmpty() && p.keyboard.isNoteOn(15, 60)
                && p.activity() > 0.f && p.voiceActivity() > 0.f
                && mono.getMagnitude(0, blockSize) > 0.f,
            "Mono MIDI processing or the display mirror failed");
    set(p, "space", 0.f);
    events.addEvent(juce::MidiMessage::controllerEvent(1, 7, 0), 0);
    render(p, 2048, events);
    require(energy(render(p, 1024)) == 0., "MIDI channel volume did not mute the output");
    events.clear();
    events.addEvent(juce::MidiMessage::allSoundOff(1), 0);
    p.processBlock(mono, events);
    p.syncKeyboardDisplay();
    require(!p.keyboard.isNoteOn(15, 60) && p.voiceActivity() == 0.f,
            "All Sound Off left the host keyboard or a voice active");

    const auto ceiling = std::numeric_limits<unsigned>::max();
    require(birds::incrementHeldNotes(ceiling - 1) == ceiling
                && birds::incrementHeldNotes(ceiling) == ceiling,
            "Overlapping MIDI note accounting wrapped around");
}

void checkVoiceLimits()
{
    BirdsProcessor p{juce::File{}};
    dry(p, 0);
    p.prepareToPlay(48000., blockSize);
    juce::MidiBuffer events;
    auto add = [&](const juce::MidiMessage& message, int start = 0) { events.addEvent(message, start); };
    add(juce::MidiMessage::noteOff(1, 41));
    add(juce::MidiMessage::noteOn(1, 60, 1.f), 10);
    add(juce::MidiMessage::noteOn(1, 60, .7f), 11);
    add(juce::MidiMessage::noteOff(1, 60), 20);
    require(energy(render(p, blockSize, events)) > 0. && p.noteGeneration() == 2,
            "Overlapping MIDI notes should consume a single release");
    p.syncKeyboardDisplay();
    require(p.keyboard.isNoteOn(15, 60), "A duplicate note-off cleared the remaining key");
    events.clear();
    for (int pitch = 61; pitch < 74; ++pitch)
        add(juce::MidiMessage::noteOn(1, pitch, .6f), pitch - 60);
    add(juce::MidiMessage::noteOn(1, 60, .7f), 34);
    add(juce::MidiMessage::noteOff(1, 61), 35);
    add(juce::MidiMessage::noteOff(1, 60), 40);
    add(juce::MidiMessage::controllerEvent(1, 64, 0), 50);
    add(juce::MidiMessage::allNotesOff(2), 57);
    require(energy(render(p, blockSize, events)) > 0. && p.noteGeneration() == 16,
            "Voice stealing did not start each note or broke the remaining voices");
    p.syncKeyboardDisplay();
    require(p.keyboard.isNoteOn(15, 60), "Releasing a stolen note cleared its replacement");

    events.clear();
    add(juce::MidiMessage::allNotesOff(1));
    add(juce::MidiMessage::allNotesOff(1), 12);
    render(p, 4800, events);
    p.syncKeyboardDisplay();
    require(!p.keyboard.isNoteOn(15, 60) && energy(render(p, 1024)) == 0.,
            "Channel-wide release was not completed");

    const auto queue = [&](int count) {
        for (int i = 0; i < count; ++i)
            if (i % 2 == 0) p.keyboard.noteOn(16, 75, .8f);
            else p.keyboard.noteOff(16, 75, 0.f);
    };
    queue(220);
    render(p, blockSize);
    const auto generation = p.noteGeneration();
    queue(80);
    render(p, blockSize);
    require(p.noteGeneration() == generation + 40, "GUI notes were lost when the MIDI queue wrapped");
    p.releaseResources();
    p.previewNote(true);
    events.clear();
    add(juce::MidiMessage::noteOn(1, 84, 1.f));
    render(p, 1024, events);
    queue(700);
    render(p, 4800);
    p.syncKeyboardDisplay();
    require(p.keyboard.isNoteOn(15, 84) && energy(render(p, 1024)) > 0.,
            "GUI overflow discarded the independent host note");
    events.clear();
    add(juce::MidiMessage::allSoundOff(1));
    render(p, 4800, events);
    require(energy(render(p, 1024)) == 0., "GUI overflow stranded an active audition");

    p.releaseResources();
    events.clear();
    for (int strike = 0; strike < 13; ++strike)
        add(juce::MidiMessage::noteOn(1, 59, .6f), strike);
    add(juce::MidiMessage::noteOff(1, 59), 18);
    add(juce::MidiMessage::noteOff(1, 59), 19);
    add(juce::MidiMessage::noteOff(1, 59), 20);
    require(energy(render(p, 1024, events)) > 0. && p.voiceActivity() > 0.,
            "Repeated pitches released all surviving copies after voice stealing");

    p.releaseResources();
    p.keyboard.noteOn(1, 60, .8f);
    events.clear();
    add(juce::MidiMessage::noteOn(2, 60, .7f), 2);
    add(juce::MidiMessage::noteOn(1, 60, .6f), 5);
    add(juce::MidiMessage::noteOff(2, 60), 8);
    add(juce::MidiMessage::noteOff(1, 60), 10);
    require(energy(render(p, 4800, events)) > 0. && p.voiceActivity() > 0.,
            "Host note-off interrupted a GUI note on the same channel and pitch");
    p.keyboard.noteOff(1, 60, 0.f);
    render(p, 4800);
    require(p.voiceActivity() == 0.f, "Releasing both note sources left a held voice");

    const auto pitch = [&](int bend) {
        p.releaseResources();
        events.clear();
        add(juce::MidiMessage::pitchWheel(1, bend));
        add(juce::MidiMessage::noteOn(1, 60, 1.f), 3);
        return render(p, 4096, events);
    };
    const auto centre = pitch(8192);
    const auto bent = pitch(16383);
    require(difference(centre, bent) > .01 && energy(bent) > 0., "Pitch wheel did not bend the sampler");
}

void checkLanguageEdges()
{
    const auto& catalog = BirdsLanguages::get();
    const juce::StringArray traditional {"zh_TW.UTF-8", "zh-HK", "zh-MO"};
    for (const auto& locale : traditional)
        require(catalog.at(catalog.indexFor(locale)).tag == "zh-Hant", "Traditional Chinese alias differs");
    require(catalog.indexFor("zh-XX") == catalog.indexFor("zh")
                && catalog.indexFor("iw") == catalog.indexFor("he")
                && catalog.indexFor("es-XX") == catalog.indexFor("es"),
            "System language fallback differs");
    require(catalog.preferredIndex("ja", "fr") == catalog.indexFor("ja")
                && catalog.preferredIndex("unknown", "fr") == catalog.indexFor("fr")
                && catalog.preferredIndex("unknown", "invented") == 0
                && catalog.at(-2).route == catalog.at(0).route && catalog.text(0, "").isEmpty(),
            "Language priority or fallback differs");
    const BirdsLanguages invalid(juce::var{}, juce::var{});
    require(invalid.count() == 0 && invalid.text(0, "species").isEmpty(),
            "Missing locale data should have no translation");
    const BirdsLanguages fixture(juce::JSON::parse(R"([{"route":"test-route","tag":"test-tag","native":"Test","dir":"ltr"}])"), {});
    require(fixture.indexFor("test-tag") == 0, "Language selection must accept a language tag distinct from its route");

    const juce::TemporaryFile temp;
    const auto preference = temp.getFile();
    require(preference.replaceWithText(juce::String::repeatedString("a", 180)), "Preference fixture was not written");
    const auto systemLanguage = catalog.at(catalog.systemIndex()).route;
    BirdsProcessor p(preference);
    require(p.language() == systemLanguage, "An oversized preference changed the initial locale");
    BirdsProcessor failedWrite(preference.getChildFile("birds-language"));
    failedWrite.setLanguage("ja");
    failedWrite.setLanguage("ja");
    require(failedWrite.language() == "ja" && !preference.getChildFile("birds-language").exists(),
            "The session lost its selection when preferences could not be written");
    const auto initial = p.language();
    juce::ValueTree foreign("AnUnrelatedPlugin");
    juce::MemoryBlock info;
    juce::AudioProcessor::copyXmlToBinary(*foreign.createXml(), info);
    p.setStateInformation(info.getData(), static_cast<int>(info.getSize()));
    const char corrupt[] = "incomplete state";
    p.setStateInformation(corrupt, sizeof(corrupt));
    require(p.language() == initial, "Invalid state altered the active locale");
    juce::ValueTree noCatalogId("DengueBirds");
    juce::AudioProcessor::copyXmlToBinary(*noCatalogId.createXml(), info);
    p.setStateInformation(info.getData(), static_cast<int>(info.getSize()));
    require(p.language() == initial, "A legacy state without a bird ID changed the active locale");
}

int checkExternalBank(bool missing)
{
    auto loaded = BirdBank::acquire();
    BirdsProcessor p{juce::File{}};
    p.prepareToPlay(48000., blockSize);
    if (missing)
    {
        require(loaded->names().isEmpty() && loaded->find("unknown") == -1, "An absent bank was found");
        p.setLanguage("es");
        auto editor = std::unique_ptr<juce::AudioProcessorEditor>(p.createEditor());
        const auto* pad = editor->findChildWithID("xy");
        const auto* button = editor->findChildWithID("preview");
        const auto* chooser = editor->findChildWithID("species");
        require(pad && button && chooser && !pad->isEnabled() && !button->isEnabled() && !chooser->isEnabled(),
                "Missing bank left a performance control enabled");
        juce::MemoryBlock state;
        p.getStateInformation(state);
        const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
        require(xml && !xml->hasAttribute("birdID") && energy(render(p, blockSize, 0)) == 0.
                    && p.noteGeneration() == 0, "Missing bank reported a bird or rendered audio");
        return 0;
    }
    require(loaded->names() == juce::StringArray{"Last", "First"}
                && loaded->find("tail") == 0 && loaded->find("head") == 1 && loaded->find("removed") == -1,
            "The VST resource folder did not load the short recordings");
    for (int species = 0; species < 2; ++species)
    {
        p.releaseResources();
        dry(p, species);
        require(energy(render(p, 2000, 0)) > 0., "Short sample fell silent or failed to loop");
    }
    return 0;
}

int checkBankFiles(char** files, int count)
{
    require(count > 0, "Bank fixtures are missing");
    for (int i = 0; i < count; ++i)
    {
        auto file = juce::File(juce::String::fromUTF8(files[i]));
        require(BirdBank::load(file)->names().isEmpty(), "Invalid bank was partially loaded: " + file.getFileName());
    }
    return 0;
}

void checkCatalog(Bank& bank)
{
    std::set<juce::String> names;
    std::set<juce::String> hashes;
    for (int i = 0; i < bank.size(); ++i)
    {
        for (const auto* field : {"id", "name", "scientific", "filename", "author", "license", "source", "attribution", "modifications", "sha256"})
            require(bank.field(i, field).trim().isNotEmpty(), bank.field(i, "id") + ": missing field " + field);
        const auto label = bank.field(i, "license").trim().toLowerCase();
        const juce::StringArray allowed {"public domain", "cc0", "cc0 1.0", "cc by 4.0", "cc by-sa 4.0"};
        require(allowed.contains(label), "Unaudited licence for " + bank.field(i, "id") + ": " + label);
        require(juce::URL(bank.field(i, "source")).getScheme() == "https", "Missing source URL");
        const auto credit = bank.field(i, "attribution") + " " + bank.field(i, "licenseUrl");
        if (label == "cc by-sa 4.0")
            require(credit.containsIgnoreCase("creativecommons.org/licenses/by-sa/4.0"),
                    "Missing ShareAlike licence link: " + bank.field(i, "id"));
        if (label == "cc by 4.0")
            require(credit.containsIgnoreCase("creativecommons.org/licenses/by/4.0"),
                    "Missing attribution licence link: " + bank.field(i, "id"));
        require(names.insert(bank.field(i, "scientific").toLowerCase()).second, "Duplicate species");
        require(hashes.insert(bank.field(i, "sha256").toLowerCase()).second, "Duplicate recorded audio");
    }
    std::vector<juce::String> missing;
    const auto hasGenus = [&](const juce::StringArray& genera) {
        return std::any_of(names.begin(), names.end(), [&](const juce::String& name) {
            return genera.contains(name.upToFirstOccurrenceOf(" ", false, false));
        });
    };
    if (!hasGenus({"rhea"})) missing.push_back("ñandú");
    if (!hasGenus({"aptenodytes","eudyptes","eudyptula","megadyptes","pygoscelis","spheniscus"})) missing.push_back("pingüino");
    if (!hasGenus({"phoenicopterus","phoenicoparrus","phoeniconaias"})) missing.push_back("flamenco");
    for (auto name : {"ramphastos toco", "eudocimus ruber", "theristicus melanopis", "vanellus chilensis"})
        if (names.count(name) == 0) missing.push_back(name);
    std::cout << bank.size() << " distinct recordings; missing mandatory species:";
    for (const auto& name : missing) std::cout << " " << name;
    std::cout << '\n';
    require(bank.size() >= 50 && missing.empty(), "Catalog acceptance requires 50 species and all seven mandatory birds");
}
}

int runEditorChecks();

int main(int argc, char** argv)
{
    try
    {
        require(argc >= 2, "Expected test mode: audio, catalog, editor or bank");
        if (updateTests::receiveWorkerArguments(argc, argv)) return 0;
        juce::ScopedJuceInitialiser_GUI runtime;
        if (juce::String(argv[1]) == "--update-panel") { updateTests::run([](const auto& location) {
                BirdsProcessor processor;
                BirdsEditor editor(processor, juce::KeyPress::isKeyCurrentlyDown, location);
                editor.setSize(620, 565);
                const auto* updates = editor.findChildWithID("desktop-updates");
                require(updates != nullptr && updates->isVisible(), "Validated package shows the update checkbox");
                require(updates->getBottom() <= editor.getHeight(), "Birds update panel stays inside the editor");
                auto& species = *processor.parameters.getParameter("species");
                for (int i = 0; i < processor.speciesNames().size(); ++i) {
                    if (processor.speciesScientific(i).startsWith("Phoenicopterus ")) {
                        species.setValueNotifyingHost(species.convertTo0to1(float(i)));
                        break;
                    }
                }
                editor.setSize(1000, 720);
                updateTests::capture(editor, "flamenco-0.2.4");
            }); return 0; }
        if (juce::String(argv[1]) == "editor") return runEditorChecks();
        if (juce::String(argv[1]) == "bank-absent") return checkExternalBank(true);
        if (juce::String(argv[1]) == "bank-short") return checkExternalBank(false);
        if (juce::String(argv[1]) == "bank-invalid") return checkBankFiles(argv + 2, argc - 2);
        Bank bank;
        if (juce::String(argv[1]) == "catalog")
            checkCatalog(bank);
        else
        {
            require(juce::String(argv[1]) == "audio", "Unknown mode");
            BirdsProcessor processor{juce::File{}};
            require(processor.getName() == "Dengue Birds" && processor.acceptsMidi() && processor.hasEditor(),
                    "Instrument identity or host contract");
            checkSamples(processor, bank);
            checkEffects(processor, bank);
            checkMidiActivity(processor, bank);
            checkState(processor, bank);
            checkHostBoundaries();
            checkVoiceLimits();
            checkLanguageEdges();
        }
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
