#pragma once

#include <juce_core/juce_core.h>
#include <vector>

struct BirdLanguage
{
    juce::String route, tag, nativeName;
    bool rtl = false;
};

class BirdsLanguages final
{
public:
    static const BirdsLanguages& get();
    BirdsLanguages(const juce::var& options, juce::var copy);
    int count() const noexcept;
    // Match a saved route or a system language tag. Returns -1 for unsupported languages.
    int indexFor(const juce::String& routeOrTag) const;
    int systemIndex() const;
    int preferredIndex(const juce::String& display, const juce::String& locale) const;
    const BirdLanguage& at(int index) const;
    juce::String text(int index, const juce::String& key) const;

private:
    std::vector<BirdLanguage> languages;
    juce::var strings;
};
