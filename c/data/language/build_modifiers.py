"""Build the compact, bidirectional modifier index from a pinned JMdict snapshot."""

from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import argparse
import gzip
import json
import re
import xml.etree.ElementTree as ET

from build_lexicon import (
    SOURCE, XML_LANG, checked_digest, english_key, has_priority, variants,
    written_target,
)


ADJECTIVE_I = "adjective (keiyoushi)"
ADJECTIVE_NA = "adjectival nouns or quasi-adjectives (keiyodoshi)"
ADJECTIVE_I_YOI = "adjective (keiyoushi) - yoi/ii class"
ADVERB = "adverb (fukushi)"
ADVERB_TO = "adverb taking the 'to' particle"
ENGLISH_WORD = re.compile(r"[A-Za-z]+\Z")


def curated_forms(language_source, table):
    source = language_source.read_text(encoding="utf-8")
    block = re.search(rf"static const Modifier {table}\[\]\s*=\s*\{{(.*?)\n\}};", source, re.S)
    if not block:
        raise ValueError(f"curated modifier table not found: {table}")
    return {(english.lower(), japanese) for english, japanese in
            re.findall(r'\{"([^"\\]+)"\s*,\s*"([^"\\]*)"', block.group(1))}


def collect(source):
    by_english = defaultdict(set)
    by_japanese = defaultdict(set)
    counts = defaultdict(int)
    with gzip.open(source, "rb") as stream:
        records = ET.iterparse(stream, events=("start", "end"))
        _, root = next(records)
        if root.tag != "JMdict" or root.get("version") != "1.10":
            raise ValueError("expected JMdict NG XML version 1.10")
        edition = root.get("created", "")
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", edition):
            raise ValueError("missing JMdict creation date")
        for event, entry in records:
            if event != "end" or entry.tag != "entry":
                continue
            inherited_pos = set()
            counts["entries"] += 1
            for sense in entry.findall("sense"):
                inherited_pos = {node.text for node in sense.findall("pos")} or inherited_pos
                if ADJECTIVE_I in inherited_pos or ADJECTIVE_I_YOI in inherited_pos:
                    group, feature = "adjective", "adjective-i"
                elif ADJECTIVE_NA in inherited_pos:
                    group, feature = "adjective", "adjective-na"
                elif ADVERB in inherited_pos:
                    group, feature = "adverb", "adverb"
                elif ADVERB_TO in inherited_pos:
                    group, feature = "adverb", "adverb-to"
                else:
                    continue
                counts[f"{feature}_senses_examined"] += 1
                writings, readings = variants(entry, sense)
                if not any(has_priority(node) for _, node in writings + readings):
                    continue
                japanese = written_target(readings, "re_inf") if not writings else written_target(writings, "ke_inf")
                if not japanese:
                    counts[f"{feature}_without_unique_japanese_form"] += 1
                    continue
                if feature == "adjective-na":
                    japanese = (japanese[:-1] if japanese.endswith("な") else japanese) + "な"
                elif feature == "adverb-to" and not japanese.endswith("と"):
                    japanese += "と"
                if not japanese:
                    continue
                glosses = {node.text for node in sense.findall("gloss")
                           if node.get(XML_LANG, "eng") == "eng" and not node.get("g_type") and node.text}
                english = {key for gloss in glosses if (key := english_key(gloss)) and ENGLISH_WORD.fullmatch(key)}
                for key in english:
                    target = (japanese, feature)
                    by_english[(group, key)].add(target)
                    by_japanese[(group, japanese)].add((key, feature))
                if english:
                    counts[f"{feature}_priority_senses"] += 1
            root.clear()
    return edition, by_english, by_japanese, counts


def project(by_english, by_japanese, counts, curated_adjectives, curated_adverbs):
    groups = {"adjective": [], "adverb": []}
    for (group, english), targets in by_english.items():
        if len(targets) != 1:
            counts[f"{group}_ambiguous_english"] += 1
            continue
        japanese, feature = next(iter(targets))
        if len(by_japanese[(group, japanese)]) != 1:
            counts[f"{group}_ambiguous_japanese"] += 1
            continue
        if group == "adjective" and any(en == english or ja == japanese for en, ja in curated_adjectives):
            counts["adjective_curated_overlap"] += 1
            continue
        if group == "adverb" and any(en == english or ja == japanese for en, ja in curated_adverbs):
            counts["adverb_curated_overlap"] += 1
            continue
        groups[group].append((english, japanese, feature))
    for group in groups:
        groups[group] = sorted(set(groups[group]))
        counts[f"{group}_rows"] = len(groups[group])
    if not all(groups.values()):
        raise ValueError("modifier projection is empty")
    return groups


def c_string(value):
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def emit_index(out, name, entries, field, rows_name):
    ordered = sorted(range(len(entries)), key=lambda index: (entries[index][field], entries[index][0]))
    out.write(f"static const Modifier *const {name}[] = {{\n")
    for start in range(0, len(ordered), 8):
        out.write("    " + ",".join(f"&{rows_name}[{i}]" for i in ordered[start:start + 8]) + ",\n")
    out.write("};\n")


def emit(path, groups, edition, digest):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from the pinned JMdict Basic New Generation snapshot. */\n")
        out.write(f"/* Edition {edition}; compressed SHA-256 {digest}; see README.md. */\n")
        for group, rows_name in (("adjective", "md_generated_adjectives"), ("adverb", "md_generated_adverbs")):
            rows = groups[group]
            out.write(f"static const Modifier {rows_name}[] = {{\n")
            for english, japanese, feature in rows:
                out.write(f"    {{{c_string(english)},{c_string(japanese)}}},\n")
            out.write("};\n")
            emit_index(out, rows_name + "_en", rows, 0, rows_name)
            emit_index(out, rows_name + "_ja", rows, 1, rows_name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()
    digest = checked_digest(args.source, args.sha256)
    edition, by_english, by_japanese, counts = collect(args.source)
    source_file = Path(__file__).resolve().parents[2] / "src" / "core" / "language.c"
    groups = project(by_english, by_japanese, counts,
                     curated_forms(source_file, "adjectives"), curated_forms(source_file, "manners"))
    data = args.output / "modifiers.inc"
    emit(data, groups, edition, digest)
    version = f"jmdict-b-ng/{edition}/{sha256(data.read_bytes()).hexdigest()}/modifier-p1"
    manifest = {"projection": version, "source": SOURCE, "xml_version": "1.10",
                "edition": edition, "compressed_sha256": digest,
                "index_sha256": sha256(data.read_bytes()).hexdigest(),
                "index_bytes": data.stat().st_size,
                "curated_sources": ["src/core/language.c"],
                "coverage": dict(sorted(counts.items()))}
    (args.output / "modifiers-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",
                                                        encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
