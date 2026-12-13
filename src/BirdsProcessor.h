#pragma once
#include "BirdBank.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <limits>
#include <vector>

namespace birds {
inline unsigned incrementHeldNotes(unsigned count)
{
    return count == std::numeric_limits<unsigned>::max() ? count : count + 1;
}
}

class BirdsProcessor final : public juce::AudioProcessor, private juce::MidiKeyboardState::Listener
{
    std::shared_ptr<const BirdBank> bank;

public:
    BirdsProcessor();
    explicit BirdsProcessor(const juce::File& preferenceFile);
    juce::String language() const;
    int languageSelection() const;
    void setLanguage(const juce::String& locale);
    ~BirdsProcessor() override;
    juce::AudioProcessorValueTreeState parameters;
    juce::MidiKeyboardState keyboard;

    juce::StringArray speciesNames() const { return bank->names(); }
    juce::String speciesScientific(int index) const;
    juce::String speciesCredit(int index) const;
    void previewNote(bool down);
    void syncKeyboardDisplay();
    float activity() const { return meter.load(std::memory_order_relaxed); }
    float voiceActivity() const { return voiceGate.load(std::memory_order_relaxed); }
    uint64_t noteGeneration() const { return noteCounter.load(std::memory_order_relaxed); }

    const juce::String getName() const override { return "Dengue Birds"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return true; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

private:
    enum Control : size_t { gain, tone, drive, echo, space, vowel, voice, glide, vibrato, time, feedback, attack, releaseTime, controlCount };
    struct Definition { const char* id; const char* name; float min, max, initial; };
    static const std::array<Definition, controlCount> definitions;
    struct Loop { int start, end, overlap; };
    struct Voice {
        const BirdRecording* bird = nullptr;
        Loop loop {};
        double position = 0., ratio = 1., targetRatio = 1., sourceRateRatio = 1.;
        float level = 0.f, velocity = 0.f, releaseStep = 0.f, lastOutput = 0.f;
        int channel = 1, note = 60;
        bool held = false, fromGui = false;
        uint64_t age = 0;
    };
    struct GuiEvent { juce::MidiMessage message; double stamp = 0.; };
    static constexpr int guiCapacity = 256;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout(const BirdBank&);
    static Loop analyzeLoop(const BirdRecording&);
    void midiEvent(const juce::MidiMessage&, int selected, bool fromGui);
    void startNote(const juce::MidiMessage&, int selected, bool fromGui);
    void release(Voice&);
    float nextSample(double vibratoRatio);
    void setControls(bool snap);
    void readParameters(bool snap);
    float renderSpan(float* left, float* right, int count);
    float control(Control c) const { return overrides[c] >= 0.f ? overrides[c] : values[c]; }
    void handleNoteOn(juce::MidiKeyboardState*, int, int, float) override;
    void handleNoteOff(juce::MidiKeyboardState*, int, int, float) override;
    void queueGui(juce::MidiMessage);

    const juce::File languagePreference;
    std::atomic<int> languageIndex {0};
    std::array<Voice, 12> voices {};
    using HeldNotes = std::array<std::array<unsigned, 128>, 16>;
    HeldNotes midiHeld {}, guiHeld {};
    std::array<bool, 16> sustained {};
    std::array<double, 16> bendRatio {};
    std::array<std::atomic<uint16_t>, 128> hostKeys {};
    bool reflectingHost = false;
    juce::AbstractFifo guiFifo {guiCapacity};
    std::array<GuiEvent, guiCapacity> guiEvents {};
    std::atomic<bool> guiOverflow {false};
    std::atomic<float>* species = nullptr;
    std::array<std::atomic<float>*, controlCount> raw {};
    std::array<float, controlCount> values {}, overrides {};
    std::vector<Loop> loops;
    juce::SmoothedValue<float> outputGain, tonePole, driveAmount, echoAmount, delayTime, delayFeedback;
    juce::SmoothedValue<float> formant1, formant2, formantMix, vibratoDepth;
    juce::Reverb reverb;
    juce::AudioBuffer<float> delays;
    int delayPos = 0;
    double rate = 44100., glideCoefficient = 1., phase = 0.;
    float filtered = 0.f, attackStep = 1.f, lastSpace = -1.f;
    float stealResidue = 0.f, stealDecay = 0.f;
    std::atomic<float> tailEchoOverride {-1.f};
    float low1 = 0.f, band1 = 0.f, low2 = 0.f, band2 = 0.f;
    uint64_t serial = 0;
    std::atomic<uint64_t> noteCounter {0};
    std::atomic<float> meter {0}, voiceGate {0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BirdsProcessor)
};
