"""Project the evidence needed to compare complete bilingual noun sense sets."""

import argparse
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import tarfile

from build_entry_roles import verify_parent
from build_fine_roles import emit, verify_fine_dependencies
from build_lexicon import StringPool, checked_digest, emit_rows, english_key
from build_sense_alignment import LICENSE_SHA, SOURCE_SHA, load_reviewed
from build_senses import (
    OTHER, SENSE_EXACT, archive_member, class_union, collect, index, load_wordnet,
    verify_frozen_index,
)


def official_english_sets(path):
    # index.noun retains same-spelling concepts, including names which are
    # distinct from their lower-case glosses in data.noun.
    entries = {}
    with tarfile.open(path, "r:gz") as archive:
        with archive_member(archive, "index.noun", 12_000_000) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                fields = line.decode("ascii").split()
                spelling = english_key(fields[0].replace("_", " "))
                if spelling:
                    offsets = set(map(int, fields[6 + int(fields[3]):]))
                    if spelling in entries or len(offsets) != int(fields[2]):
                        raise ValueError("invalid WordNet noun-lemma membership")
                    entries[spelling] = offsets
    return entries


def row_evidence(rows, spellings, groups, writings, reviewed, role_types, classes):
    grounded = [0] * ((len(rows) + 31) // 32)
    known, grouped, members = [], [], []
    for i, (en, ja, types, entry, sid, sense, flags) in enumerate(rows):
        complete = ()
        if (entry, sense) in role_types:
            grounded[i // 32] |= 1 << (i % 32)
            japanese = spellings[ja]
            choices = {sid} if sid else groups.get((spellings[en], japanese, types, entry, sense), ())
            forms = (japanese, *writings.get((entry, sense), ()))
            if choices and (flags & SENSE_EXACT or all(
                    any(concept in reviewed.get(form, ()) for form in forms) for concept in choices)):
                complete = tuple(sorted(choices))
                if not sid:
                    if len(complete) >= (1 << 8) or len(members) >= (1 << 24):
                        raise ValueError("grouped noun evidence exceeds its index bounds")
                    grouped.append((i, (len(members) << 8) | len(complete)))
                    members.extend((concept << 4) | (classes[concept].bit_length() - 1)
                                   for concept in complete)
        known.append(complete)
    return grounded, known, grouped, members


def english_gaps(headings, known, grounded, rows, spellings, official, classes):
    gaps = []
    for i, (heading, start, count, incomplete) in enumerate(headings):
        if incomplete or not count:
            continue
        supported = set()
        unknown = 0
        for position in range(start, start + count):
            if known[position]:
                supported.update(known[position])
            elif grounded[position // 32] & (1 << (position % 32)):
                unknown |= rows[position][2]
            else:
                unknown |= OTHER
        if not supported or unknown & OTHER:
            continue
        all_concepts = official.get(spellings[heading], set())
        gap = OTHER if not supported <= all_concepts else class_union(classes, all_concepts - supported)
        gap &= ~unknown
        if gap:
            gaps.append((i << 12) | gap)
    return gaps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reviewed", type=Path)
    parser.add_argument("--jmdict", required=True, type=Path)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--frozen", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    base, alignment = verify_fine_dependencies(args.frozen)
    fine = verify_parent(args.frozen, alignment)
    entry = json.loads((args.frozen / "senses-entry-roles-manifest.json").read_bytes())
    checked_digest(args.frozen / "senses-entry-roles.inc", entry["index_sha256"])
    checked_digest(args.jmdict, base["compressed_sha256"])
    wn_sha = checked_digest(args.wordnet, base["wordnet"]["compressed_sha256"])
    reviewed_sha = checked_digest(args.reviewed, SOURCE_SHA)
    license_sha = checked_digest(args.frozen / "WORDNET-JA-LICENSE.txt", LICENSE_SHA)
    if (entry["base_fine_projection"], entry["base_fine_index_sha256"]) != (fine["projection"], fine["index_sha256"]) or (
            wn_sha, reviewed_sha, license_sha) != (entry["wordnet_sha256"], entry["reviewed_source_sha256"],
                                                  entry["reviewed_license_sha256"]):
        raise ValueError("entry-role dependencies do not match the fixed noun evidence")

    wordnet = load_wordnet(args.wordnet)
    classes = wordnet[1]
    reviewed = load_reviewed(args.reviewed, classes)
    groups, writings = defaultdict(set), {}
    edition, en, ja, missing_en, missing_ja, counts, roles = collect(
        args.jmdict, *wordnet, sense_writings=writings, grouped_concepts=groups)
    pool, rows, ranges = StringPool(), [], {}
    en_index = index(en, missing_en, pool, rows, ranges, counts, "en")
    ja_index = index(ja, missing_ja, pool, rows, ranges, counts, "ja")
    verify_frozen_index(args.frozen, base, base["projection"], pool, rows, en_index, ja_index)
    if len(en_index) >= (1 << 16) or max(classes) >= (1 << 28):
        raise ValueError("fixed WordNet index exceeds its equivalence layout")

    spellings = {offset: form for form, offset in pool.offsets.items()}
    grounded, known, grouped, members = row_evidence(rows, spellings, groups, writings, reviewed,
                                                    roles, classes)
    official = official_english_sets(args.wordnet)
    omissions = english_gaps(en_index, known, grounded, rows, spellings, official, classes)
    max_concepts = max(len(set().union(*known[start:start + count]))
                       for _, start, count, missing in en_index + ja_index if count and not missing)
    if not grouped or not omissions or not max_concepts:
        raise ValueError("equivalence evidence is incomplete")

    identity = sha256((f"noun-p9\n{entry['projection']}\n{entry['index_sha256']}\n"
                       f"{max_concepts}\n").encode())
    for values in (grounded, members, omissions):
        identity.update(len(values).to_bytes(4, "little"))
        for value in values:
            identity.update(value.to_bytes(4, "little"))
    for key, value in grouped:
        identity.update(key.to_bytes(4, "little"))
        identity.update(value.to_bytes(4, "little"))
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/noun-p9"
    artifact = args.output / "senses-equivalence.inc"
    with artifact.open("w", encoding="ascii", newline="\n") as stream:
        stream.write("/* Complete noun equivalence evidence. See SENSES.md. */\n")
        stream.write(f'#define MD_SENSE_EQUIVALENCE_EDITION "{version}"\n')
        stream.write(f"#define MD_SENSE_SET_MAX_CONCEPTS {max_concepts}u\n")
        emit(stream, "md_sense_equivalence_grounded", grounded)
        emit_rows(stream, "MdEntryRecord", "md_sense_equivalence_groups", grouped)
        emit(stream, "md_sense_equivalence_members", members)
        emit(stream, "md_sense_english_gaps", omissions)
    manifest = {
        "projection": version,
        "base_entry_projection": entry["projection"],
        "base_entry_index_sha256": entry["index_sha256"],
        "base_rows": len(rows),
        "wordnet_sha256": wn_sha,
        "reviewed_source_sha256": reviewed_sha,
        "reviewed_license_sha256": license_sha,
        "grounded_rows": sum(value.bit_count() for value in grounded),
        "grouped_rows_with_all_members_reviewed": len(grouped),
        "grouped_concept_links": len(members),
        "english_keys_with_additional_gaps": len(omissions),
        "max_concepts_per_key": max_concepts,
        "index_sha256": sha256(artifact.read_bytes()).hexdigest(),
        "index_bytes": artifact.stat().st_size,
    }
    (args.output / "senses-equivalence-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
