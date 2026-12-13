"""Check the display-name matrix against the independent sampler and language inventories."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load(file):
    return json.loads(file.read_text(encoding="utf-8-sig"))


def main():
    options = load(ROOT / "assets/i18n/language-options.json")
    locale_codes = [option["route"] for option in options]
    assert len(set(locale_codes)) == len(locale_codes) == 176
    updates = json.loads((ROOT / "assets/i18n/update-copy.json").read_text(encoding='utf-8'))
    assert list(updates) == locale_codes, 'Update catalog differs from approved locales'
    for route, labels in updates.items():
        assert list(labels) == ['automatic', 'download', 'close'], route
        assert all(isinstance(text, str) and text.strip() for text in labels.values()), route
    catalogue = {
        record["scientific"]: record
        for manifest in (ROOT / "assets").glob("catalog-*/manifest.json")
        for record in load(manifest)
    }
    data = load(ROOT / "assets/i18n/bird-names.json")
    by_species = {entry["scientific"]: entry for entry in data["taxa"]}
    assert len(by_species) == len(data["taxa"]) == 65
    assert set(by_species) == set(catalogue)
    assert len({entry["entity"] for entry in by_species.values()}) == 65
    assert data["credits"]["ioc"]["license"] == "CC BY 4.0"
    for scientific, entry in by_species.items():
        assert entry["labels"]["es"] == catalogue[scientific]["name"]
        assert entry["entity"].startswith("Q") and entry["revision"] > 0
        assert set(entry["labels"]) == set(entry["source"])
        assert set(entry["labels"]) <= set(locale_codes)
        assert all(value and value.strip() == value for value in entry["labels"].values())
    for locale in locale_codes:
        displayed = [row["labels"].get(locale, scientific).casefold()
                     for scientific, row in by_species.items()]
        assert len(set(displayed)) == 65, f"Ambiguous species in {locale}"
    def name(scientific, locale):
        return by_species[scientific]["labels"].get(locale, scientific)
    assert name("Rhea americana", "es") == "Ñandú"
    assert name("Spheniscus magellanicus", "en") == "Magellanic Penguin"
    assert name("Rhea americana", "en") == "Greater Rhea"
    assert name("Rhea americana", "gn") == "Ñandu guasu"
    assert name("Pterodroma sandwichensis", "haw") == "ʻuaʻu"
    assert name("Rhea americana", "ach") == "Rhea americana"
    assert name("Rhea americana", "la") == "Rhea americana"
    assert name("Theristicus melanopis", "ceb") == "Theristicus melanopis"
    assert name("Spheniscus magellanicus", "zh") != name("Spheniscus magellanicus", "zh-Hant")
    for code in ("ar", "en", "es", "ja", "fr", "de", "gn"):
        assert name("Rhea americana", code) != name("Spheniscus magellanicus", code)
    localized = sum(len(row["labels"]) for row in by_species.values())
    print(f"{len(by_species)} species, {len(locale_codes)} locales, "
          f"{localized} documented names, {65 * 176 - localized} scientific fallbacks")


if __name__ == "__main__":
    main()
