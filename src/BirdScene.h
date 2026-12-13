#pragma once

#include "BirdMotion.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace birds3d { struct Profile; class Mesh; }

class BirdScene final : public juce::Component
{
public:
    BirdScene();
    ~BirdScene() override;
    void setSpecies(const juce::String& scientific, const juce::String& common);
    // Called by the editor timer on the message thread.
    void setActivity(float voiceLevel, std::uint64_t noteGeneration) noexcept;
    void paint(juce::Graphics&) override;

private:
    const birds3d::Profile* profile{};
    birds3d::VoiceMotion motion;
    double lastTick = 0.;
    juce::Image scenery;
    juce::Image modelImage;
    std::vector<float> depthBuffer;
    std::unique_ptr<birds3d::Mesh> mesh;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BirdScene)
};
