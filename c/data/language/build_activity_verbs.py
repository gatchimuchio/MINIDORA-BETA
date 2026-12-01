"""Project reversible Japanese verb classes from the same pinned JMdict snapshot as the noun lexicon."""
import argparse
import gzip
import hashlib
import json
import xml.etree.ElementTree as ET
from pathlib import Path

from build_lexicon import variants

CLASSES = ("u", "ku", "gu", "su", "tsu", "nu", "bu", "mu", "ru")
ENDINGS = ("う", "く", "ぐ", "す", "つ", "ぬ", "ぶ", "む", "る", "る", "する", "来る", "く")
POS = {f"Godan verb with '{name}' ending": i for i, name in enumerate(CLASSES)}
POS.update({"Godan verb with 'ru' ending (irregular verb)": 8, "Ichidan verb": 9,
            "Ichidan verb - kureru special class": 9, "suru verb - included": 10,
            "suru verb - special class": 10, "Kuru verb - special class": 11,
            "Godan verb - Iku/Yuku special class": 12})


def project(source, output):
    manifest = json.loads(Path(__file__).with_name("manifest.json").read_text(encoding="utf-8"))
    if hashlib.sha256(source.read_bytes()).hexdigest() != manifest["compressed_sha256"]:
        raise ValueError("JMdict source differs from the pinned release")
    forms = {}
    with gzip.open(source, "rb") as stream:
        for event, entry in ET.iterparse(stream, events=("end",)):
            if entry.tag != "entry":
                continue
            inherited = []
            for sense in entry.findall("sense"):
                marked = [node.text for node in sense.findall("pos")]
                if marked:
                    inherited = marked
                groups = {POS[p] for p in inherited if p in POS}
                if not groups:
                    continue
                writings, readings = variants(entry, sense)
                for form, _ in writings + readings:
                    for group in groups:
                        if form.endswith(ENDINGS[group]) and len(form.encode()) <= 80:
                            forms[form] = forms.get(form, 0) | (1 << group)
            entry.clear()
    rows = ["/* EDRDG JMdict; see the adjacent license and manifest.json. */"]
    for key in sorted(forms):
        rows.append("    {" + json.dumps(key, ensure_ascii=False) + f",{forms[key]}u" + "},")
    output.write_bytes(("\n".join(rows)+"\n").encode())
    print(len(forms), "spellings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    project(args.source, args.output)
