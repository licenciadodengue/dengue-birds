#include "BirdsLanguages.h"
#include "BirdsData.h"

namespace
{
juce::var readJson(const char* bytes, const int size)
{
    return juce::JSON::parse(juce::String::fromUTF8(bytes, size));
}
}

const BirdsLanguages& BirdsLanguages::get()
{
    static const BirdsLanguages catalog(
        readJson(BirdsData::languageoptions_json, BirdsData::languageoptions_jsonSize),
        readJson(BirdsData::birdscopy_json, BirdsData::birdscopy_jsonSize));
    jassert(catalog.count() == 176);
    return catalog;
}

BirdsLanguages::BirdsLanguages(const juce::var& options, juce::var copy)
    : strings(std::move(copy))
{
    if (auto* rows = options.getArray())
    {
        languages.reserve(static_cast<size_t>(rows->size()));
        for (const auto& row : *rows)
            languages.push_back({ row["route"].toString(), row["tag"].toString(),
                                  row["native"].toString(), row["dir"].toString() == "rtl" });
    }
}

int BirdsLanguages::count() const noexcept
{
    return static_cast<int>(languages.size());
}

const BirdLanguage& BirdsLanguages::at(int index) const
{
    static const BirdLanguage empty;
    if (languages.empty()) return empty;
    return languages[juce::isPositiveAndBelow(index, count()) ? static_cast<size_t>(index) : 0u];
}

int BirdsLanguages::indexFor(const juce::String& routeOrTag) const
{
    auto tag = routeOrTag.trim().replaceCharacter('_', '-')
                  .upToFirstOccurrenceOf(".", false, false)
                  .upToFirstOccurrenceOf("@", false, false);
    const auto exact = [this](const juce::String& value)
    {
        for (int i = 0; i < count(); ++i)
        {
            const auto& row = at(i);
            if (value.equalsIgnoreCase(row.route) || value.equalsIgnoreCase(row.tag)) return i;
        }
        return -1;
    };
    // Prefer explicit scripts over an inferred regional writing system.
    for (auto candidate = tag; candidate.isNotEmpty();)
    {
        if (const int i = exact(candidate); i >= 0) return i;
        if (!candidate.containsChar('-')) break;
        const auto parent = candidate.upToLastOccurrenceOf("-", false, false);
        if (parent.equalsIgnoreCase("zh"))
        {
            const auto region = candidate.fromLastOccurrenceOf("-", false, false);
            if (region.equalsIgnoreCase("TW") || region.equalsIgnoreCase("HK") || region.equalsIgnoreCase("MO"))
                return exact("zh-Hant");
        }
        candidate = parent;
    }
    const auto base = tag.upToFirstOccurrenceOf("-", false, false).toLowerCase();
    // OS aliases and primary-language codes for script-specific catalog entries.
    static constexpr const char* aliases[][2] = {
        {"nb", "no"}, {"iw", "he"}, {"in", "id"}, {"yi", "ydd"}, {"tl", "fil"},
        {"qu", "quz"}, {"yue", "yue-Hant"}, {"cmn", "cmn-Hans"},
        {"sr", "sr-Latn"}, {"tlh", "tlh-Latn"}
    };
    for (const auto& alias : aliases)
        if (base == alias[0]) return exact(alias[1]);
    return -1;
}

int BirdsLanguages::systemIndex() const
{
    return preferredIndex(juce::SystemStats::getDisplayLanguage(),
                          juce::SystemStats::getUserLanguage() + "-" + juce::SystemStats::getUserRegion());
}

int BirdsLanguages::preferredIndex(const juce::String& display, const juce::String& locale) const
{
    if (const int i = indexFor(display); i >= 0) return i;
    if (const int i = indexFor(locale); i >= 0) return i;
    return 0; // The first official route is es-AR.
}

juce::String BirdsLanguages::text(int index, const juce::String& key) const
{
    const auto& row = at(index);
    if (row.route.isEmpty() || key.isEmpty()) return {};
    return strings[juce::Identifier(row.route)][juce::Identifier(key)].toString();
}
