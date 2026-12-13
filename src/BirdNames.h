#pragma once

#include <juce_core/juce_core.h>
#include "BirdsData.h"
#include <map>

class BirdNames
{
public:
    explicit BirdNames(const juce::var& document)
    {
        const auto taxa = document.getProperty("taxa", {});
        if (const auto* entries = taxa.getArray())
            for (const auto& taxon : *entries)
            {
                const auto labels = taxon.getProperty("labels", {});
                if (const auto* object = labels.getDynamicObject())
                {
                    auto& byLocale = namesByTaxon[taxon.getProperty("scientific", {}).toString()];
                    for (const auto& translated : object->getProperties())
                        byLocale.set(translated.name.toString(), translated.value.toString());
                }
            }
    }

    juce::String localized(const juce::String& scientific, const juce::String& locale) const
    {
        const auto taxon = namesByTaxon.find(scientific);
        if (taxon == namesByTaxon.end())
            return scientific;

        auto route = locale.trim().replaceCharacter('_', '-');
        if (route.equalsIgnoreCase("es-AR")) route = "es";
        else if (route.equalsIgnoreCase("pt-BR")) route = "pt";
        else if (route.equalsIgnoreCase("zh-Hans")) route = "zh";
        else if (route.equalsIgnoreCase("pa-Guru")) route = "pa";
        return taxon->second.getValue(route, scientific);
    }

private:
    std::map<juce::String, juce::StringPairArray> namesByTaxon;
};

inline juce::String localizedSpeciesName(const juce::String& scientific, const juce::String& locale)
{
    static const BirdNames names(juce::JSON::parse(juce::String::fromUTF8(
        BirdsData::birdnames_json, BirdsData::birdnames_jsonSize)));
    return names.localized(scientific, locale);
}

