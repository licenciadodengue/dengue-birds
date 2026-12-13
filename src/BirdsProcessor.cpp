#include "BirdsProcessor.h"
#include "BirdsEditor.h"
#include "BirdsLanguages.h"
#include <algorithm>
#include <cmath>

const std::array<BirdsProcessor::Definition, BirdsProcessor::controlCount> BirdsProcessor::definitions {{
    {"gain", "Salida", 0.f, 1.f, .8f}, {"tone", "Tono", 0.f, 1.f, 1.f},
    {"drive", "Saturacion", 0.f, 1.f, 0.f}, {"echo", "Eco", 0.f, 1.f, 0.f},
    {"space", "Espacio", 0.f, 1.f, 0.f}, {"vowel", "Vocal", 0.f, 1.f, .45f},
    {"voice", "Carácter", 0.f, 1.f, .5f}, {"glide", "Portamento", 0.f, 2.f, 0.f},
    {"vibrato", "Vibrato", 0.f, 1.f, 0.f}, {"time", "Tiempo de eco", .02f, 1.5f, .233f},
    {"feedback", "Repeticiones", 0.f, .85f, .36f}, {"attack", "Ataque", .002f, 1.f, .002f},
    {"release", "Liberación", .005f, 3.f, .045f}
}};

juce::AudioProcessorValueTreeState::ParameterLayout BirdsProcessor::layout(const BirdBank& samples)
{
    juce::AudioProcessorValueTreeState::ParameterLayout params;
    auto names = samples.names();
    const int initialBird = std::max(0, samples.find("ramphastos-toco"));
    if (names.isEmpty()) names.add(juce::String::fromUTF8("Banco de aves ausente"));
    params.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"species", 1}, "Especie", names, initialBird));
    for (size_t i = 0; i < definitions.size(); ++i)
    {
        const auto& d = definitions[i];
        params.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{d.id, i <= space ? 1 : 2},
            juce::String::fromUTF8(d.name), juce::NormalisableRange<float>(d.min, d.max), d.initial));
    }
    return params;
}

BirdsProcessor::Loop BirdsProcessor::analyzeLoop(const BirdRecording& b)
{
    const auto last = b.pcm.getNumSamples() - 1;
    const auto* pcm = b.pcm.getReadPointer(0);
    const float threshold = b.pcm.getMagnitude(0, 0, last + 1) * .025f;
    int firstCall = 0, lastCall = last;
    while (firstCall < last && std::abs(pcm[firstCall]) < threshold) ++firstCall;
    while (lastCall > firstCall && std::abs(pcm[lastCall]) < threshold) --lastCall;
    // Preserve the initial attack. Only the repeated phrase skips quiet margins.
    const int start = std::max(0, firstCall - juce::roundToInt(b.rate * .010));
    const int end = std::min(last, lastCall + juce::roundToInt(b.rate * .015));
    return {start, std::max(start + 1, end), std::min((end - start) / 4, juce::roundToInt(b.rate * .025))};
}

BirdsProcessor::BirdsProcessor()
    : BirdsProcessor(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                         .getChildFile("Smegmo Company").getChildFile("Dengue Birds")
                         .getChildFile("language.txt"))
{
}

BirdsProcessor::BirdsProcessor(const juce::File& preferenceFile)
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      bank(BirdBank::acquire()), parameters(*this, nullptr, "DengueBirds", layout(*bank)),
      languagePreference(preferenceFile)
{
    const auto& languages = BirdsLanguages::get();
    int preferred = -1;
    if (languagePreference.existsAsFile() && languagePreference.getSize() <= 128)
        preferred = languages.indexFor(languagePreference.loadFileAsString().trim());
    languageIndex.store(preferred >= 0 ? preferred : languages.systemIndex(), std::memory_order_relaxed);
    species = parameters.getRawParameterValue("species");
    for (size_t i = 0; i < definitions.size(); ++i)
        raw[i] = parameters.getRawParameterValue(definitions[i].id);
    for (int index = 0; const auto* bird = bank->at(index); ++index)
        loops.push_back(analyzeLoop(*bird));
    overrides.fill(-1.f);
    keyboard.addListener(this);
}

BirdsProcessor::~BirdsProcessor() { keyboard.removeListener(this); }

juce::String BirdsProcessor::language() const
{
    return BirdsLanguages::get().at(languageSelection()).route;
}

int BirdsProcessor::languageSelection() const { return languageIndex.load(std::memory_order_relaxed); }

void BirdsProcessor::setLanguage(const juce::String& locale)
{
    const auto& languages = BirdsLanguages::get();
    const int index = languages.indexFor(locale);
    if (index < 0) return;

    const bool changed = languageIndex.exchange(index, std::memory_order_relaxed) != index;
    if (languagePreference != juce::File{} && languagePreference.getParentDirectory().createDirectory().wasOk())
        languagePreference.replaceWithText(languages.at(index).route);
    if (changed)
        updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

juce::String BirdsProcessor::speciesScientific(int index) const
{
    if (auto* b = bank->at(index)) return b->scientific;
    return {};
}

juce::String BirdsProcessor::speciesCredit(int index) const
{
    if (auto* b = bank->at(index)) return b->credit;
    return juce::String::fromUTF8("Instale Dengue Birds.bank junto al instrumento.");
}

bool BirdsProcessor::isBusesLayoutSupported(const BusesLayout& b) const
{
    const auto output = b.getMainOutputChannelSet();
    return b.getMainInputChannelSet().isDisabled()
        && (output == juce::AudioChannelSet::stereo() || output == juce::AudioChannelSet::mono());
}

double BirdsProcessor::getTailLengthSeconds() const
{
    const auto parameter = [&](Control c) { return static_cast<double>(raw[c]->load(std::memory_order_relaxed)); };
    double tail = parameter(releaseTime) + .005;
    const double mix = std::max(parameter(echo), static_cast<double>(tailEchoOverride.load(std::memory_order_relaxed)));
    if (mix > .00001)
    {
        // Return enough cross-feedback taps for a full-amplitude repeat to fall
        // below -90 dB. Each tap passes through the wet send and return.
        const double fb = parameter(feedback);
        const double first = std::max(.000032, .72 * mix * mix);
        const double repeats = fb > 0. ? 1. + std::max(0., std::ceil(std::log(.000032 / first) / std::log(fb))) : 1.;
        const double longestTap = parameter(time) * 1.13 + (.317 - .233 * 1.13);
        tail += longestTap * repeats + .012;
    }
    // At roomSize .55, the longest JUCE comb decays below -90 dB in under 3 s.
    if (parameter(space) > 0.) tail += 4.;
    return tail;
}

void BirdsProcessor::prepareToPlay(double sampleRate, int)
{
    rate = juce::jlimit(1., 384000., std::isfinite(sampleRate) ? sampleRate : 44100.);
    delays.setSize(2, juce::roundToInt(2.0 * rate) + 4);
    reverb.setSampleRate(rate);
    stealDecay = static_cast<float>(std::exp(-1. / std::max(1., .00045 * rate)));
    for (auto* ramp : {&outputGain, &tonePole, &driveAmount, &echoAmount, &delayTime,
                       &delayFeedback, &formant1, &formant2, &formantMix, &vibratoDepth})
        ramp->reset(rate, .012);
    releaseResources();
    readParameters(true);
}

void BirdsProcessor::releaseResources()
{
    voices = {};
    sustained.fill(false);
    for (auto& channel : midiHeld) channel.fill(0);
    for (auto& channel : guiHeld) channel.fill(0);
    bendRatio.fill(1.);
    for (auto& key : hostKeys) key.store(0, std::memory_order_relaxed);
    keyboard.reset();
    { const auto discard = guiFifo.read(guiFifo.getNumReady()); }
    guiOverflow.store(false);
    overrides.fill(-1.f);
    delays.clear();
    delayPos = 0;
    reverb.reset();
    lastSpace = -1.f;
    phase = 0.;
    stealResidue = 0.f;
    tailEchoOverride.store(-1.f, std::memory_order_relaxed);
    filtered = low1 = band1 = low2 = band2 = 0.f;
    meter.store(0.f);
    voiceGate.store(0.f);
}

void BirdsProcessor::previewNote(bool down)
{
    if (down) keyboard.noteOn(16, 60, .9f);
    else keyboard.noteOff(16, 60, 0.f);
}

void BirdsProcessor::syncKeyboardDisplay()
{
    // Channel 15 is a display mirror only. The original MIDI channel still drives the voices.
    reflectingHost = true;
    for (int note = 0; note < 128; ++note)
    {
        const bool down = hostKeys[static_cast<size_t>(note)].load(std::memory_order_relaxed) != 0;
        if (down != keyboard.isNoteOn(15, note))
            keyboard.processNextMidiEvent(down ? juce::MidiMessage::noteOn(15, note, .8f)
                                               : juce::MidiMessage::noteOff(15, note));
    }
    reflectingHost = false;
}

void BirdsProcessor::queueGui(juce::MidiMessage msg)
{
    if (reflectingHost) return;
    const auto slot = guiFifo.write(1);
    if (slot.blockSize1 != 0)
        guiEvents[static_cast<size_t>(slot.startIndex1)] = {std::move(msg), juce::Time::getMillisecondCounterHiRes()};
    else
        guiOverflow.store(true);
}

void BirdsProcessor::handleNoteOn(juce::MidiKeyboardState*, int ch, int note, float velocity)
{
    queueGui(juce::MidiMessage::noteOn(ch, note, velocity));
}

void BirdsProcessor::handleNoteOff(juce::MidiKeyboardState*, int ch, int note, float)
{
    queueGui(juce::MidiMessage::noteOff(ch, note));
}

void BirdsProcessor::readParameters(bool snap)
{
    bool changed = snap;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const float value = raw[i]->load(std::memory_order_relaxed);
        if (snap || value != values[i])
        {
            values[i] = value;
            overrides[i] = -1.f;
            changed = true;
        }
    }
    if (changed) setControls(snap);
}

void BirdsProcessor::setControls(bool snap)
{
    auto set = [snap](juce::SmoothedValue<float>& ramp, float value)
    {
        if (snap) ramp.setCurrentAndTargetValue(value);
        else ramp.setTargetValue(value);
    };
    set(outputGain, control(gain));
    const float colour = control(tone);
    const double cutoff = 220. * std::pow(85., colour);
    set(tonePole, colour >= .9999f ? 1.f : static_cast<float>(1. - std::exp(-juce::MathConstants<double>::twoPi * cutoff / rate)));
    set(driveAmount, control(drive));
    set(echoAmount, control(echo));
    tailEchoOverride.store(overrides[echo], std::memory_order_relaxed);
    set(delayTime, control(time) * static_cast<float>(rate));
    set(delayFeedback, control(feedback));
    set(vibratoDepth, control(vibrato));
    const float shape = control(vowel), character = control(voice);
    const double scale = std::exp2((character - .5) * 1.5);
    // Power's two formants and damping operate on the recorded bird itself.
    auto pole = [&](double hz, double limit) {
        return static_cast<float>(2. * std::sin(juce::MathConstants<double>::pi * std::min(limit, hz * scale / rate)));
    };
    set(formant1, pole(300. + 1000. * shape, .16));
    set(formant2, pole(2400. - 1300. * shape, .18));
    set(formantMix, std::min(1.f, 2.f * std::max(std::abs(shape - .45f), std::abs(character - .5f))));
    glideCoefficient = control(glide) > 0.f ? -std::expm1(-1. / (rate * control(glide))) : 1.;
    attackStep = static_cast<float>(1. / std::max(1., rate * control(attack)));

    const float room = control(space);
    if (room != lastSpace)
    {
        // When bypassed, discard the previous room tail before re-enabling.
        if (room <= 0.f && lastSpace > 0.f) reverb.reset();
        juce::Reverb::Parameters settings;
        settings.roomSize = .55f;
        settings.damping = .52f;
        settings.dryLevel = .5f; // JUCE scales dryLevel by 2.
        settings.wetLevel = room * .24f;
        settings.width = .9f;
        reverb.setParameters(settings);
        lastSpace = room;
    }
}

void BirdsProcessor::release(Voice& v)
{
    v.held = false;
    if (v.releaseStep == 0.f)
        v.releaseStep = std::max(v.level, .001f) / static_cast<float>(std::max(1., rate * control(releaseTime)));
}

void BirdsProcessor::startNote(const juce::MidiMessage& msg, int selected, bool fromGui)
{
    const auto* sample = bank->at(selected);
    if (!sample) return;
    const double target = std::exp2((msg.getNoteNumber() - 60.) / 12.);
    double previous = target;
    uint64_t newest = 0;
    for (const auto& v : voices)
        if (v.bird && v.channel == msg.getChannel() && v.age > newest)
        {
            newest = v.age;
            previous = v.ratio;
        }
    auto slot = std::find_if(voices.begin(), voices.end(), [](const Voice& v) { return !v.bird; });
    if (slot == voices.end())
    {
        slot = std::min_element(voices.begin(), voices.end(), [](const Voice& a, const Voice& b) { return a.age < b.age; });
        // Carry the stolen voice's instantaneous amplitude into a very short
        // decay. Its replacement can begin on the exact requested sample.
        stealResidue += slot->lastOutput;
    }
    *slot = {};
    slot->bird = sample;
    slot->loop = loops[static_cast<size_t>(selected)];
    slot->channel = msg.getChannel();
    slot->note = msg.getNoteNumber();
    slot->sourceRateRatio = sample->rate / rate;
    slot->targetRatio = target;
    slot->ratio = control(glide) > 0.f ? previous : target;
    slot->velocity = msg.getFloatVelocity();
    slot->held = true;
    slot->fromGui = fromGui;
    slot->age = ++serial;
    noteCounter.fetch_add(1, std::memory_order_relaxed);
}

void BirdsProcessor::midiEvent(const juce::MidiMessage& msg, int selected, bool fromGui)
{
    const int channel = msg.getChannel();
    // The host dispatcher accepts only channel messages. The GUI queues only notes.
    const auto ch = static_cast<size_t>(channel - 1);
    const auto mask = static_cast<uint16_t>(1u << ch);
    if (msg.isNoteOn())
    {
        const auto note = static_cast<size_t>(msg.getNoteNumber());
        auto& count = (fromGui ? guiHeld : midiHeld)[ch][note];
        count = birds::incrementHeldNotes(count);
        if (!fromGui) hostKeys[note].fetch_or(mask, std::memory_order_relaxed);
        startNote(msg, selected, fromGui);
    }
    else if (msg.isNoteOff())
    {
        const auto note = static_cast<size_t>(msg.getNoteNumber());
        auto& count = (fromGui ? guiHeld : midiHeld)[ch][note];
        if (count == 0) return;
        Voice* oldest = nullptr;
        unsigned heldCount = 0;
        for (auto& v : voices)
        {
            if (!v.bird || !v.held || v.channel != channel || v.note != msg.getNoteNumber() || v.fromGui != fromGui) continue;
            ++heldCount;
            if (!oldest || v.age < oldest->age) oldest = &v;
        }
        // If an older matching voice was stolen, consume its outstanding
        // note-off without cutting the newer instance of this pitch.
        if (oldest && heldCount == count)
        {
            oldest->held = false;
            if (!sustained[ch]) release(*oldest);
        }
        if (--count == 0 && !fromGui) hostKeys[note].fetch_and(static_cast<uint16_t>(~mask), std::memory_order_relaxed);
    }
    else if (msg.isPitchWheel())
        bendRatio[ch] = std::exp2((msg.getPitchWheelValue() - 8192) / (4096. * 12.));
    else if (msg.isSustainPedalOn()) sustained[ch] = true;
    else if (msg.isSustainPedalOff() || msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            midiHeld[ch].fill(0);
            guiHeld[ch].fill(0);
            for (auto& key : hostKeys) key.fetch_and(static_cast<uint16_t>(~mask), std::memory_order_relaxed);
        }
        sustained[ch] = false;
        for (auto& v : voices)
        {
            if (!v.bird || v.channel != channel) continue;
            if (msg.isAllSoundOff()) v = {};
            else if (msg.isAllNotesOff() || !v.held) release(v);
        }
    }
    else if (msg.isController())
    {
        const float value = static_cast<float>(msg.getControllerValue()) / 127.f;
        switch (msg.getControllerNumber())
        {
            case 1: overrides[vibrato] = value; break;
            case 5: overrides[glide] = value * 2.f; break;
            case 7: overrides[gain] = value; break;
            case 12: overrides[echo] = value; break;
            case 13: overrides[voice] = value; break;
            default: return;
        }
        setControls(false);
    }
}

float BirdsProcessor::nextSample(double vibratoRatio)
{
    float sum = stealResidue;
    stealResidue *= stealDecay;
    for (auto& v : voices)
    {
        if (!v.bird) continue;
        if (v.releaseStep > 0.f && v.level <= v.releaseStep)
        {
            v = {};
            continue;
        }
        const auto& loop = v.loop;
        const float* pcm = v.bird->pcm.getReadPointer(0);
        auto sampleAt = [pcm](double position) {
            const int idx = static_cast<int>(position);
            return pcm[idx] + static_cast<float>(position - idx) * (pcm[idx + 1] - pcm[idx]);
        };
        float value = sampleAt(v.position);
        const int fadeStart = loop.end - loop.overlap;
        if (loop.overlap > 0 && v.position >= fadeStart)
        {
            const double offset = v.position - fadeStart;
            const double angle = juce::MathConstants<double>::halfPi * offset / loop.overlap;
            value = static_cast<float>(std::cos(angle) * value + std::sin(angle) * sampleAt(loop.start + offset));
        }
        v.level = v.releaseStep > 0.f ? v.level - v.releaseStep : std::min(1.f, v.level + attackStep);
        v.lastOutput = value * v.level * v.velocity;
        sum += v.lastOutput;
        v.ratio += (v.targetRatio - v.ratio) * glideCoefficient;
        v.position += v.sourceRateRatio * v.ratio * bendRatio[static_cast<size_t>(v.channel - 1)] * vibratoRatio;
        if (v.position >= loop.end)
        {
            const int resume = loop.start + loop.overlap;
            // Keep fractional overshoot at all MIDI pitches and host sample rates.
            v.position = resume + std::fmod(v.position - loop.end, static_cast<double>(loop.end - resume));
        }
    }
    return sum;
}

float BirdsProcessor::renderSpan(float* left, float* right, int count)
{
    const int length = delays.getNumSamples();
    auto* delayL = delays.getWritePointer(0);
    auto* delayR = delays.getWritePointer(1);
    auto tap = [this, length](const float* buffer, float samples) {
        const float distance = juce::jlimit(1.f, static_cast<float>(length - 2), samples);
        const int integral = static_cast<int>(distance);
        int index = delayPos - integral;
        if (index < 0) index += length;
        const int older = index == 0 ? length - 1 : index - 1;
        return buffer[index] + (distance - static_cast<float>(integral)) * (buffer[older] - buffer[index]);
    };
    for (int i = 0; i < count; ++i)
    {
        const float depth = vibratoDepth.getNextValue();
        phase += 5.4 / rate;
        if (phase >= 1.) phase -= std::floor(phase);
        const double modulation = depth > 0.f ? std::exp2(std::sin(phase * juce::MathConstants<double>::twoPi) * depth * .12) : 1.;
        const float source = nextSample(modulation);
        const float a = formant1.getNextValue(), b = formant2.getNextValue();
        low1 += a * band1;
        band1 += a * (source - low1 - .65f * band1);
        low2 += b * band2;
        band2 += b * (source - low2 - .70f * band2);
        const float formanted = source * .55f + band1 * .45f + band2 * .32f;
        float dry = source + formantMix.getNextValue() * (formanted - source);
        filtered += tonePole.getNextValue() * (dry - filtered);
        dry = filtered;
        const float distortion = driveAmount.getNextValue();
        if (distortion > 0.f) dry += distortion * (std::tanh((1.f + 8.f * distortion) * dry) - dry);
        const float send = echoAmount.getNextValue(), fb = delayFeedback.getNextValue();
        const float leftTime = delayTime.getNextValue();
        // Retain the original 233/317 ms stereo taps at the default time.
        const float rightTime = leftTime * 1.13f + static_cast<float>((.317 - .233 * 1.13) * rate);
        const float dl = tap(delayL, leftTime), dr = tap(delayR, rightTime);
        delayL[delayPos] = dry * send + dr * fb;
        delayR[delayPos] = dry * send + dl * fb;
        if (++delayPos == length) delayPos = 0;
        left[i] = dry + (right ? dl : .5f * (dl + dr)) * send * .72f;
        if (right) right[i] = dry + dr * send * .72f;
    }
    if (lastSpace > 0.f)
    {
        if (right) reverb.processStereo(left, right, count);
        else reverb.processMono(left, count);
    }
    auto protect = [](float x) {
        const float amplitude = std::abs(x);
        return amplitude <= .98f ? x : std::copysign(.98f + .02f * std::tanh((amplitude - .98f) * 50.f), x);
    };
    float peak = 0.f;
    for (int i = 0; i < count; ++i)
    {
        const float out = outputGain.getNextValue();
        left[i] = protect(left[i] * out);
        peak = std::max(peak, std::abs(left[i]));
        if (right)
        {
            right[i] = protect(right[i] * out);
            peak = std::max(peak, std::abs(right[i]));
        }
    }
    return peak;
}

void BirdsProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear();
    const int count = audio.getNumSamples();
    if (count == 0 || audio.getNumChannels() == 0 || delays.getNumSamples() == 0) return;
    readParameters(false);
    const int selected = juce::roundToInt(species->load(std::memory_order_relaxed));
    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    auto host = midi.cbegin();
    const auto end = midi.cend();
    const auto input = guiFifo.read(guiFifo.getNumReady());
    const int totalGui = input.blockSize1 + input.blockSize2;
    auto guiAt = [&](int i) -> const GuiEvent& {
        const int slot = i < input.blockSize1 ? input.startIndex1 + i : input.startIndex2 + i - input.blockSize1;
        return guiEvents[static_cast<size_t>(slot)];
    };
    const double first = totalGui > 0 ? guiAt(0).stamp : 0.;
    const double scale = totalGui > 1 ? (count - 1) / std::max(.001, guiAt(totalGui - 1).stamp - first) : 0.;
    int gui = 0, cursor = 0;
    if (guiOverflow.exchange(false))
    {
        // An extreme burst can overrun the fixed GUI queue. Release affected notes
        // rather than leaving a lost note-off sounding; host MIDI remains independent.
        gui = totalGui;
        for (auto& channel : guiHeld) channel.fill(0);
        for (auto& v : voices) if (v.bird && v.fromGui) release(v);
    }
    float peak = 0.f;
    for (;;)
    {
        const int nextHost = host == end ? count : juce::jlimit(cursor, count, (*host).samplePosition);
        const int nextGui = gui == totalGui ? count : juce::jlimit(cursor, count - 1, juce::roundToInt((guiAt(gui).stamp - first) * scale));
        const int next = std::min(nextHost, nextGui);
        if (next > cursor)
        {
            peak = std::max(peak, renderSpan(left + cursor, right ? right + cursor : nullptr, next - cursor));
            cursor = next;
        }
        if (cursor == count) break;
        if (nextHost == cursor)
        {
            const auto event = *host++;
            // Only short channel messages are needed; never allocate a large SysEx message.
            // MidiBuffer stores only entries with a positive length.
            if (event.numBytes <= 3 && event.data[0] < 0xf0)
                midiEvent(event.getMessage(), selected, false);
        }
        if (nextGui == cursor) midiEvent(guiAt(gui++).message, selected, true);
    }
    float gate = 0.f;
    for (const auto& v : voices) if (v.bird) gate = std::max(gate, v.releaseStep > 0.f ? v.level : 1.f);
    voiceGate.store(gate, std::memory_order_relaxed);
    meter.store(std::max(peak, meter.load(std::memory_order_relaxed) * static_cast<float>(std::exp(-count / (.12 * rate)))), std::memory_order_relaxed);
    midi.clear();
}

juce::AudioProcessorEditor* BirdsProcessor::createEditor() { return new BirdsEditor(*this); }

void BirdsProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    state.setProperty("uiLanguage", language(), nullptr);
    if (const auto* row = bank->at(juce::roundToInt(species->load())))
        state.setProperty("birdID", row->id, nullptr);
    copyXmlToBinary(*state.createXml(), dest);
}

void BirdsProcessor::setStateInformation(const void* data, int length)
{
    auto xml = getXmlFromBinary(data, length);
    if (!xml || !xml->hasTagName("DengueBirds")) return;
    auto state = juce::ValueTree::fromXml(*xml);
    const int storedLanguage = BirdsLanguages::get().indexFor(state.getProperty("uiLanguage").toString());
    if (storedLanguage >= 0)
        languageIndex.store(storedLanguage, std::memory_order_relaxed);
    const int index = bank->find(state.getProperty("birdID").toString());
    if (index >= 0)
        for (auto child : state)
            if (child.getProperty("id").toString() == "species") child.setProperty("value", index, nullptr);
    // Old sessions have no nodes for the additional controls. Restore their neutral
    // defaults even when a different, heavily processed patch was already active.
    for (size_t i = vowel; i < definitions.size(); ++i)
    {
        const auto& d = definitions[i];
        if (!state.getChildWithProperty("id", d.id).isValid())
        {
            juce::ValueTree child("PARAM");
            child.setProperty("id", d.id, nullptr);
            child.setProperty("value", d.initial, nullptr);
            state.appendChild(child, nullptr);
        }
    }
    parameters.replaceState(state);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BirdsProcessor(); }
