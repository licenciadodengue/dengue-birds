#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

struct BirdRecording
{
    juce::String id, name, scientific, credit;
    juce::AudioBuffer<float> pcm;
    double rate = 0;
};

class BirdBank
{
public:
    static std::shared_ptr<const BirdBank> acquire();
    static std::shared_ptr<const BirdBank> load(const juce::File& file);
    juce::StringArray names() const;
    int find(const juce::String& id) const;
    const BirdRecording* at(int index) const;

private:
    explicit BirdBank(const juce::File& file);
    std::vector<BirdRecording> birds;
};
