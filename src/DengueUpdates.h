#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dengueUpdates {

struct Location {
    juce::File module, preferences;
    static Location installed(const char* product);
};

class Panel final : public juce::Component, private juce::Timer {
public:
    Panel(const char* product, const char* version, const char* website, const char* copy, int copySize,
          const Location&, std::function<double()> clock = juce::Time::getMillisecondCounterHiRes);
    std::function<void(const juce::URL&)> onDownload;
    bool supported() const { return helper.existsAsFile(); }
    void localize(const juce::String& locale, bool rightToLeft, float scale = 1.0f);
    int heightFor(int width) const;
    void resized() override;
    void paintOverChildren(juce::Graphics&) override;

private:
    void timerCallback() override;
    void start();
    void refresh();
    const juce::String product, version;
    const juce::URL website;
    const juce::File running, directory, consent, helper;
    const juce::var catalog;
    const std::function<double()> clock;
    juce::File result;
    juce::ChildProcess child;
    juce::ToggleButton automatic;
    juce::TextButton download;
    juce::Label status;
    juce::var words;
    juce::String lastResult, state, offeredVersion;
    bool rightToLeft = false;
    float scale = 1.0f;
    double nextCheck = 0.0;
};

} // namespace dengueUpdates
