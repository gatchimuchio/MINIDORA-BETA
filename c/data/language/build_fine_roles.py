"""Project precise conveyance and boarding classes over the frozen noun rows."""

import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
from pathlib import Path

from build_lexicon import StringPool, checked_digest
from build_sense_alignment import LICENSE_SHA, SOURCE_SHA, load_reviewed, verify_dependencies
from build_senses import collect, index, load_wordnet, verify_frozen_index


CONVEYANCE = 1
BOARDABLE = 2
ALL_ROLES = CONVEYANCE | BOARDABLE
CONVEYANCE_ROOT = (3100490, "conveyance")
BOARD_ROOTS = ((4019101, "public transport"), (2959942, "railcar"),
               (4530566, "vessel"), (2686568, "aircraft"))
BOARD_EXCLUSIONS = ((3245889, "pilotless aircraft"),)


def taxonomy_children(parents):
    children = defaultdict(list)
    for sid, bases in parents.items():
        for parent in bases:
            children[parent].append(sid)
    return children


def descendants(words, children, roots):
    result = set()
    for sid, label in roots:
        if sid not in words.get(label, ()):
            raise ValueError(f"fine-role root is missing: {label!r} ({sid:08d})")
        pending = [sid]
        while pending:
            item = pending.pop()
            if item not in result:
                result.add(item)
                pending.extend(children.get(item, ()))
    return result


def verified_classes(words, parents):
    children = taxonomy_children(parents)
    conveyance = descendants(words, children, (CONVEYANCE_ROOT,))
    boardable = descendants(words, children, BOARD_ROOTS) - descendants(words, children, BOARD_EXCLUSIONS)
    if not boardable <= conveyance:
        raise ValueError("boarding class includes a non-conveyance synset")
    return conveyance, boardable


def reviewed_group_choices(rows, pool, groups, writings, reviewed):
    spellings = {offset: form for form, offset in pool.offsets.items()}
    for i, (en, ja, types, entry, sid, sense, _) in enumerate(rows):
        if sid:
            continue
        english, japanese = spellings[en], spellings[ja]
        alternatives = groups.get((english, japanese, types, entry, sense))
        if not alternatives:
            continue
        forms = (japanese, *writings.get((entry, sense), ()))
        corroborated = set().union(*(alternatives.intersection(reviewed.get(form, ())) for form in forms))
        if corroborated:
            yield i, alternatives, corroborated


def noun_group_proof(choices, classify):
    results = []
    for i, alternatives, _ in choices:
        shared, excluded = ALL_ROLES, ALL_ROLES
        for concept in alternatives:
            supports, excludes = classify(concept)
            shared &= supports
            excluded &= excludes
        if shared or excluded:
            results.append((i << 4) | (excluded << 2) | shared)
    return results


def emit(stream, name, values):
    stream.write(f"static const uint32_t {name}[] = {{\n")
    for i in range(0, len(values), 8):
        stream.write("    " + ",".join(f"0x{value:08x}u" for value in values[i:i+8]) + ",\n")
    stream.write("};\n")


def verify_fine_dependencies(frozen):
    base, morphology = verify_dependencies(frozen)
    alignment_path = frozen / "senses-alignment.inc"
    alignment = json.loads((frozen / "senses-alignment-manifest.json").read_bytes())
    if (alignment["base_morphology_projection"] != morphology["projection"] or
            alignment["base_morphology_index_sha256"] != morphology["index_sha256"] or
            alignment["base_index_sha256"] != base["index_sha256"] or
            sha256(alignment_path.read_bytes()).hexdigest() != alignment["index_sha256"]):
        raise ValueError("frozen alignment does not match its dependencies")
    return base, alignment


def replay_noun_rows(jmdict, wordnet, frozen, base):
    groups, writings = defaultdict(set), {}
    edition, en, ja, missing_en, missing_ja, counts, _ = collect(
        jmdict, *wordnet, sense_writings=writings, grouped_concepts=groups)
    pool, rows, ranges = StringPool(), [], {}
    en_index = index(en, missing_en, pool, rows, ranges, counts, "en")
    ja_index = index(ja, missing_ja, pool, rows, ranges, counts, "ja")
    verify_frozen_index(frozen, base, base["projection"], pool, rows, en_index, ja_index)
    return edition, pool, rows, groups, writings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reviewed", type=Path)
    parser.add_argument("--jmdict", required=True, type=Path)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--frozen", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    base, alignment = verify_fine_dependencies(args.frozen)

    checked_digest(args.jmdict, base["compressed_sha256"])
    wn_sha = checked_digest(args.wordnet, base["wordnet"]["compressed_sha256"])
    reviewed_sha = checked_digest(args.reviewed, SOURCE_SHA)
    license_sha = checked_digest(args.frozen / "WORDNET-JA-LICENSE.txt", LICENSE_SHA)
    if (reviewed_sha, license_sha) != (alignment["source_sha256"], alignment["license_sha256"]):
        raise ValueError("reviewed noun source or license differs from the frozen alignment")
    wordnet = load_wordnet(args.wordnet)
    words, classes, parents, *_ = wordnet
    conveyance, boardable = verified_classes(words, parents)
    roles = {sid: (CONVEYANCE if sid in conveyance else 0) |
                  (BOARDABLE if sid in boardable else 0) for sid in parents}
    reviewed = load_reviewed(args.reviewed, classes)

    edition, pool, rows, groups, writings = replay_noun_rows(args.jmdict, wordnet, args.frozen, base)
    if len(rows) != alignment["base_rows"] or max(roles) >= (1 << 30) or len(rows) >= (1 << 28):
        raise ValueError("fine role record layout exceeded its range")
    synsets = [(sid << 2) | mask for sid, mask in sorted(roles.items())]
    row_proof = noun_group_proof(reviewed_group_choices(rows, pool, groups, writings, reviewed),
                                 lambda sid: (roles[sid], ALL_ROLES & ~roles[sid]))
    if not row_proof:
        raise ValueError("no frozen noun groups had reviewed fine-role proof")

    fingerprint = sha256((f"noun-p7\n{alignment['projection']}\n{alignment['index_sha256']}\n"
                          f"{wn_sha}\n{reviewed_sha}\n{license_sha}\n").encode())
    for values in (synsets, row_proof):
        for value in values:
            fingerprint.update(value.to_bytes(4, "little"))
    version = f"jmdict-b-ng/{edition}/{fingerprint.hexdigest()}/noun-p7"
    artifact = args.output / "senses-fine-roles.inc"
    with artifact.open("w", encoding="ascii", newline="\n") as stream:
        stream.write("/* WordNet noun ancestry and reviewed bilingual rows. See SENSES.md. */\n")
        stream.write(f'#define MD_SENSE_FINE_EDITION "{version}"\n')
        emit(stream, "md_fine_synsets", synsets)
        emit(stream, "md_fine_groups", row_proof)

    by_evidence = Counter(value & 15 for value in row_proof)
    manifest = {
        "projection": version,
        "base_alignment_projection": alignment["projection"],
        "base_alignment_index_sha256": alignment["index_sha256"],
        "base_rows": len(rows),
        "wordnet_sha256": wn_sha,
        "reviewed_source_sha256": reviewed_sha,
        "reviewed_license_sha256": license_sha,
        "conveyance_root": CONVEYANCE_ROOT,
        "wordnet_board_verb": "02018049-v",
        "boardable_roots": BOARD_ROOTS,
        "boardable_exclusions": BOARD_EXCLUSIONS,
        "noun_synsets": len(synsets),
        "conveyance_synsets": len(conveyance),
        "boardable_synsets": len(boardable),
        "group_rows_with_fine_evidence": len(row_proof),
        "group_evidence_counts": dict(sorted(by_evidence.items())),
        "index_sha256": sha256(artifact.read_bytes()).hexdigest(),
        "index_bytes": artifact.stat().st_size,
    }
    (args.output / "senses-fine-roles-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
