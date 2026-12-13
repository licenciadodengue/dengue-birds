"""Pass the scientific names actually packaged to the native mesh regression."""
import json
import subprocess
import sys
from pathlib import Path

binary, assets = sys.argv[1:]
taxa = []
for manifest in sorted(Path(assets).glob("catalog-*/manifest.json")):
    taxonomy = json.loads(manifest.read_text(encoding="utf-8-sig"))
    taxa.extend(row["scientific"] for row in taxonomy)
if len(taxa) != len(set(taxa)):
    raise ValueError("Duplicate scientific names in packaged catalog")
subprocess.run([binary, "--catalog", *taxa], check=True)
