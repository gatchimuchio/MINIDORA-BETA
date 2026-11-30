"""Reuse frozen WordNet noun keys to expose independently attested role types."""

import argparse
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re

from build_fine_roles import emit
from build_lexicon import checked_digest
from build_sense_alignment import ROLE_ROOTS, taxonomy_types
from build_senses import StringPool, collect, index, load_wordnet, verify_frozen_index


def frozen_inputs(directory):
    manifests = {}
    for stage in ("alignment", "fine-roles", "equivalence"):
        manifest = json.loads((directory / f"senses-{stage}-manifest.json").read_bytes())
        checked_digest(directory / f"senses-{stage}.inc", manifest["index_sha256"])
        manifests[stage] = manifest
    base = json.loads((directory / "senses-manifest.json").read_bytes())
    source = base["wordnet"]
    fine = manifests["fine-roles"]
    equivalence = manifests["equivalence"]
    alignment = manifests["alignment"]
    expected_roots = [{"type_mask": mask, "label": label, "synset": f"{key:08d}"}
                      for mask, label, key in ROLE_ROOTS]
    if (fine["base_alignment_index_sha256"] != alignment["index_sha256"] or
            alignment["role_roots"] != expected_roots or
            fine["wordnet_sha256"] != source["compressed_sha256"] or
            equivalence["wordnet_sha256"] != source["compressed_sha256"]):
        raise ValueError("frozen WordNet role evidence does not match")
    return base, manifests


def frozen_keys(path):
    text = path.read_text(encoding="ascii")
    table = re.search(r"static const uint32_t md_fine_synsets\[\] = \{\n(.*?)\n\};", text, re.S)
    if not table:
        raise ValueError("frozen noun keys were not found")
    return [int(value, 16) >> 2 for value in re.findall(r"0x([0-9a-f]{8})u", table.group(1))]


def role_runs(classes, supported):
    rows = []
    previous = -1
    for i, synset in enumerate(classes):
        mask = supported.get(synset, 0)
        if mask >= (1 << 12) or i >= (1 << 20):
            raise ValueError("noun role evidence exceeds its packed layout")
        if mask != previous:
            rows.append((i << 12) | mask)
            previous = mask
    return rows


def grouped_roles(directory, base, jmdict, wordnet, supported):
    groups = defaultdict(set)
    _, english, japanese, missing_en, missing_ja, counts, roles = collect(
        jmdict, *wordnet, grouped_concepts=groups)
    pool, rows, ranges = StringPool(), [], {}
    en_index = index(english, missing_en, pool, rows, ranges, counts, "en")
    ja_index = index(japanese, missing_ja, pool, rows, ranges, counts, "ja")
    verify_frozen_index(directory, base, base["projection"], pool, rows, en_index, ja_index)
    spellings = {offset: form for form, offset in pool.offsets.items()}
    if len(rows) >= 1 << 20:
        raise ValueError("grouped noun role index exceeds its packed layout")
    proof = []
    for i, (en, ja, coarse, entry, synset, sense, _) in enumerate(rows):
        if synset or coarse != roles.get((entry, sense)):
            continue
        members = groups.get((spellings[en], spellings[ja], coarse, entry, sense), ())
        masks = {supported.get(member, 0) for member in members}
        if len(masks) == 1 and 0 not in masks:
            proof.append((i << 12) | masks.pop())
    return len(rows), proof


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wordnet", type=Path)
    parser.add_argument("--jmdict", required=True, type=Path)
    parser.add_argument("--frozen", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    base, frozen = frozen_inputs(args.frozen)
    wordnet_sha = checked_digest(args.wordnet, base["wordnet"]["compressed_sha256"])
    jmdict_sha = checked_digest(args.jmdict, base["compressed_sha256"])
    wordnet = load_wordnet(args.wordnet)
    words, classes, parents, *_ = wordnet
    keys = frozen_keys(args.frozen / "senses-fine-roles.inc")
    if len(keys) != frozen["fine-roles"]["noun_synsets"] or keys != sorted(classes):
        raise ValueError("official noun offsets do not match the frozen key order")
    supported = taxonomy_types(words, parents)
    runs = role_runs(keys, supported)
    row_count, groups = grouped_roles(args.frozen, base, args.jmdict, wordnet, supported)
    metadata = {
        "base_equivalence_projection": frozen["equivalence"]["projection"],
        "base_equivalence_index_sha256": frozen["equivalence"]["index_sha256"],
        "base_role_index_sha256": frozen["alignment"]["index_sha256"],
        "base_noun_keys_sha256": frozen["fine-roles"]["index_sha256"],
        "base_sense_index_sha256": base["index_sha256"],
        "jmdict_sha256": jmdict_sha,
        "wordnet_sha256": wordnet_sha,
        "role_roots": frozen["alignment"]["role_roots"],
        "noun_synsets": len(keys),
        "synsets_with_role_evidence": sum(bool(supported.get(key)) for key in keys),
        "role_runs": len(runs),
        "base_sense_rows": row_count,
        "uniform_grouped_rows": len(groups),
        "compiled_index_bytes": 4 * (len(runs) + len(groups)),
    }
    identity = sha256(json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("ascii"))
    for run in runs:
        identity.update(run.to_bytes(4, "little"))
    for group in groups:
        identity.update(group.to_bytes(4, "little"))
    edition = frozen["equivalence"]["projection"].split("/", 2)[1]
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/noun-p10"
    output = args.output / "senses-taxonomy.inc"
    with output.open("w", encoding="ascii", newline="\n") as stream:
        stream.write("/* WordNet noun ancestry on the frozen p7 key order. See SENSES.md. */\n")
        stream.write(f'#define MD_SENSE_TAXONOMY_EDITION "{version}"\n')
        stream.write(f"#define MD_SENSE_TAXONOMY_KEYS {len(keys)}u\n")
        stream.write(f"#define MD_SENSE_TAXONOMY_ROWS {row_count}u\n")
        emit(stream, "md_taxonomy_runs", runs)
        emit(stream, "md_taxonomy_grouped", groups)
    data = output.read_bytes()
    manifest = {"projection": version, **metadata, "index_sha256": sha256(data).hexdigest(), "index_bytes": len(data)}
    (args.output / "senses-taxonomy-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    main()
