"""Refresh the shipped offline dictionary from its licensed project inputs."""
from pathlib import Path
from hashlib import sha256
import json

HERE = Path(__file__).resolve().parent
PROJECTS = HERE.parents[2]
SOURCES = {
    "power": "dengue-power/assets/copy.json",
    "voice": "dengue-voz/assets/ui-copy.json",
    "lab": "dengue-lab/assets/copy.json",
}
CONTROLS = {
    "power": {"language": "language", "vowel": "vowel", "voice": "voice",
              "glide": "glide", "vibrato": "vibrato", "attack": "attack", "release": "release",
              "echo": "delay", "time": "time", "feedback": "feedback", "gain": "volume"},
    "voice": {"drive": "galacticDrive", "space": "galacticReverb", "sectionEffects": "effect",
              "sectionOutput": "output"},
    "lab": {"preview": "preview", "note": "note"},
}
EXTRA = {"species", "emptyBank", "previewHelp", "keyboard", "pad", "padHelp", "sectionVoice",
         "sectionEnvelope", "faderHelp", "tone"}
# Prefer a distinct attested translation from a sister instrument to an unchanged English source.
ALTERNATES = {"language": ("lab", "language"), "gain": ("lab", "volume"),
              "time": ("voice", "galacticDelayTime"), "echo": ("voice", "galacticDelay")}


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write(path, data):
    text = json.dumps(data, ensure_ascii=False, indent=2) + chr(10)
    path.write_bytes(text.encode("utf-8"))


def assemble():
    routes = [item["route"] for item in read(HERE / "language-options.json")]
    original_options = PROJECTS / "dengue-power/assets/language-options.json"
    assert (HERE / "language-options.json").read_bytes() == original_options.read_bytes()
    assert len(routes) == len(set(routes)) == 176
    sources = {name: read(PROJECTS / path) for name, path in SOURCES.items()}
    extras = read(HERE / "birds-extra.json")
    edits = read(HERE / "birds-corrections.json")
    context = read(HERE / "birds-context.json")["translations"]
    assert set(extras) == set(routes) and set(edits) <= set(routes)
    keys = {key for mapping in CONTROLS.values() for key in mapping} | EXTRA
    catalog, alternate_fields = {}, {}
    for route in routes:
        text = {key: sources[name][route][source_key]
                for name, mapping in CONTROLS.items() for key, source_key in mapping.items()}
        for key, (name, source_key) in ALTERNATES.items():
            candidate = sources[name][route][source_key]
            if route != "en" and text[key].casefold() == sources[name]["en"][source_key].casefold() and candidate.casefold() != text[key].casefold():
                text[key] = candidate
                alternate_fields.setdefault(route, []).append(key)
        assert set(extras[route]) <= keys, route
        text.update({k: v for k, v in extras[route].items() if k not in {"drive", "space"}})
        text.update(context.get(route, {}))
        text.update(edits.get(route, {}))
        assert set(text) == keys, (route, keys - set(text))
        for key, value in text.items():
            assert isinstance(value, str) and value.strip() and "\uFFFD" not in value, (route, key)
        catalog[route] = text
    for route, row in catalog.items():
        assert row != catalog["en"] or route == "en"
        assert row != catalog["es"] or route in {"es", "es-ES"}
    write(HERE / "birds-copy.json", catalog)
    write(HERE / "copy-provenance.json", {
        "sources": {k: {"file": v, "sha256": sha256((PROJECTS / v).read_bytes()).hexdigest()} for k, v in SOURCES.items()},
        "languageInventory": {"file": "dengue-power/assets/language-options.json",
                              "sha256": sha256(original_options.read_bytes()).hexdigest()},
        "dictionaryFields": CONTROLS,
        "alternateSourceFields": ALTERNATES,
        "appliedAlternatesByRoute": alternate_fields,
        "additionalStrings": "birds-extra.json; production details in extra-notes.json",
        "contextualSources": "birds-context.json records isolated music terminology with an explicit audio context, requested language code and translation method.",
        "KlingonTerminology": ["https://www.kli.org/about-klingon/new-klingon-words/all/", "https://lists.kli.org/archives/list/tlhingan-hol%40lists.kli.org/thread/5LT4FBZYGRWDMCJKP2NCNRV644LD5B6J/", "https://lists.kli.org/archives/list/tlhingan-hol%40lists.kli.org/thread/OMBOAXPZW25EY6MBJB4UFXG3XG2WVFUN/"],
        "editorialChanges": "birds-corrections.json; Birds-specific audio terminology, Argentine and European Spanish copy, and corrections of inherited literal translations.",
        "quality": "The 176 tables are stored locally and usable offline. Shared controls inherit the project catalogs, which include machine translations, international musical terms and untranslated technical loanwords. No independent native-speaker review is claimed.",
    })


if __name__ == "__main__":
    assemble()
