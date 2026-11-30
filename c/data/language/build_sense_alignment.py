"""Corroborate frozen bilingual noun rows with reviewed Japanese WordNet links."""

import argparse
from collections import defaultdict
import csv
import gzip
from hashlib import sha256
import json
from pathlib import Path
import re

from build_lexicon import StringPool, checked_digest
from build_senses import (
    ABSTRACT, ANIMAL, ARTIFACT, BODY, EVENT, FOOD, LOCATION, ORGANIZATION, PERSON,
    PLANT, SENSE_EXACT, SUBSTANCE, collect, index, load_wordnet, verify_frozen_index,
)


SOURCE = "https://github.com/bond-lab/wnja/releases/download/v1.1/wnjpn-ok.tab.gz"
SOURCE_SHA = "770a3779425b8565d52db9900b49f2ded6526f71b3b996b8f78fb58b5cf52459"
LICENSE_SOURCE = "https://bond-lab.github.io/wnja/license.txt"
LICENSE_SHA = "6db402a0e02a4f28313d5e49af791ba1a1a80f70c175ac3310aeefd3c3e8c761"
SYNSET = re.compile(r"([0-9]{8})-([anrsv])")
ROLE_ROOTS = (
    (PERSON, "person", 7846),
    (ANIMAL, "animal", 15388),
    (ARTIFACT, "artifact", 21939),
    (LOCATION, "location", 27167),
    (SUBSTANCE, "substance", 19613),
    (SUBSTANCE, "substance", 20090),
    (ABSTRACT, "abstraction", 2137),
    (ORGANIZATION, "organization", 8008335),
    (FOOD, "food", 21265),
    (EVENT, "event", 29378),
    (BODY, "body part", 5220461),
    (PLANT, "plant", 17222),
)


def load_reviewed(path, noun_classes):
    links = defaultdict(set)
    with gzip.open(path, "rt", encoding="utf-8", newline="") as stream:
        for key, word, confidence in csv.reader(stream, delimiter="\t", quoting=csv.QUOTE_NONE):
            source_id = SYNSET.fullmatch(key)
            if not source_id or not word:
                raise ValueError(f"invalid Japanese WordNet record: {key!r}")
            if source_id[2] != "n" or confidence.strip() != "hand":
                continue
            sid = int(source_id[1])
            if sid not in noun_classes:
                raise ValueError(f"reviewed noun synset is absent from the pinned WordNet: {key}")
            links[word].add(sid)
    if not links:
        raise ValueError("Japanese WordNet contains no reviewed noun links")
    return links


def verify_dependencies(directory):
    manifests = []
    for suffix in ("", "-roles", "-morphology"):
        stem = directory / ("senses" + suffix)
        manifest = json.loads(stem.with_name(stem.name + "-manifest.json").read_bytes())
        resource = stem.with_suffix(".inc")
        if sha256(resource.read_bytes()).hexdigest() != manifest["index_sha256"]:
            raise ValueError(f"frozen noun dependency digest mismatch: {resource.name}")
        manifests.append(manifest)
    base, role, morphology = manifests
    if (role["base_projection"] != base["projection"] or
            role["base_index_sha256"] != base["index_sha256"] or
            morphology["base_role_projection"] != role["projection"] or
            morphology["base_role_index_sha256"] != role["index_sha256"]):
        raise ValueError("frozen noun dependency manifests disagree")
    return base, morphology


def taxonomy_types(words, parents):
    children = defaultdict(list)
    for child, bases in parents.items():
        for base in bases:
            children[base].append(child)
    supported = defaultdict(int)
    for noun_type, root, sid in ROLE_ROOTS:
        if sid not in words.get(root, ()):
            raise ValueError(f"WordNet taxonomy root is missing: {root!r}")
        todo = [sid]
        while todo:
            current = todo.pop()
            if supported[current] & noun_type:
                continue
            supported[current] |= noun_type
            todo.extend(children.get(current, ()))
    return supported


def make_proof(rows, pool, writings, links, supported_types):
    spelling = {offset: form for form, offset in pool.offsets.items()}
    evidence = [0] * ((len(rows) + 31) // 32)
    role_evidence = [0] * len(evidence)
    matched = weak = role_matched = 0
    for i, (_, ja, types, entry, sid, sense, flags) in enumerate(rows):
        if not sid:
            continue
        forms = (spelling[ja], *writings.get((entry, sense), ()))
        if not any(sid in links.get(form, ()) for form in forms):
            continue
        bit = 1 << (i % 32)
        evidence[i // 32] |= bit
        matched += 1
        weak += not (flags & SENSE_EXACT)
        if types and not types & ~supported_types.get(sid, 0):
            role_evidence[i // 32] |= bit
            role_matched += 1
    if not matched:
        raise ValueError("no bilingual rows have reviewed support")
    return evidence, role_evidence, matched, weak, role_matched


def emit_bits(stream, name, proof):
    stream.write(f"static const uint32_t {name}[] = {{\n")
    for i in range(0, len(proof), 8):
        stream.write("    " + ",".join(f"0x{val:08x}u" for val in proof[i:i+8]) + ",\n")
    stream.write("};\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reviewed", type=Path)
    parser.add_argument("--jmdict", type=Path, required=True)
    parser.add_argument("--wordnet", type=Path, required=True)
    parser.add_argument("--frozen", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    reviewed_sha = checked_digest(args.reviewed, SOURCE_SHA)
    license_sha = checked_digest(args.frozen / "WORDNET-JA-LICENSE.txt", LICENSE_SHA)
    base, morphology = verify_dependencies(args.frozen)
    checked_digest(args.jmdict, base["compressed_sha256"])
    checked_digest(args.wordnet, base["wordnet"]["compressed_sha256"])
    wordnet = load_wordnet(args.wordnet)
    links = load_reviewed(args.reviewed, wordnet[1])
    roles = taxonomy_types(wordnet[0], wordnet[2])
    writings = {}
    edition, en, ja, missing_en, missing_ja, counts, _ = collect(
        args.jmdict, *wordnet, sense_writings=writings)
    pool, rows, ranges = StringPool(), [], {}
    en_index = index(en, missing_en, pool, rows, ranges, counts, "en")
    ja_index = index(ja, missing_ja, pool, rows, ranges, counts, "ja")
    verify_frozen_index(args.frozen, base, base["projection"], pool, rows, en_index, ja_index)
    proof, role_proof, matched, weak, role_matched = make_proof(rows, pool, writings, links, roles)

    fingerprint = sha256((f"noun-p6\n{morphology['projection']}\n"
                          f"{morphology['index_sha256']}\n{reviewed_sha}\n{license_sha}\n").encode())
    for bits in (proof, role_proof):
        for word in bits:
            fingerprint.update(word.to_bytes(4, "little"))
    version = f"jmdict-b-ng/{edition}/{fingerprint.hexdigest()}/noun-p6"
    artifact = args.output / "senses-alignment.inc"
    with artifact.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write("/* Reviewed Japanese WordNet evidence. See WORDNET-JA-LICENSE.txt. */\n")
        stream.write(f'#define MD_SENSE_ALIGNMENT_EDITION "{version}"\n')
        emit_bits(stream, "md_sense_alignment", proof)
        emit_bits(stream, "md_sense_alignment_role_proof", role_proof)

    manifest = {
        "projection": version,
        "base_morphology_projection": morphology["projection"],
        "base_morphology_index_sha256": morphology["index_sha256"],
        "base_index_sha256": base["index_sha256"],
        "base_rows": len(rows),
        "source": SOURCE,
        "source_release": "Japanese WordNet 1.1",
        "source_sha256": reviewed_sha,
        "source_label": "hand",
        "license_source": LICENSE_SOURCE,
        "license_sha256": license_sha,
        "reviewed_noun_pairs": sum(len(ids) for ids in links.values()),
        "aligned_rows": matched,
        "aligned_without_exact_flag": weak,
        "aligned_with_taxonomy_role_proof": role_matched,
        "role_roots": [{"type_mask": noun_type, "label": root, "synset": f"{sid:08d}"}
                       for noun_type, root, sid in ROLE_ROOTS],
        "index_sha256": sha256(artifact.read_bytes()).hexdigest(),
        "index_bytes": artifact.stat().st_size,
    }
    (args.output / "senses-alignment-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
