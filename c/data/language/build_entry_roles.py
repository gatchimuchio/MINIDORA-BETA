"""Project WordNet complement classes for entering and getting on a conveyance."""

import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path

from build_fine_roles import (
    ALL_ROLES, descendants, emit, noun_group_proof, replay_noun_rows, taxonomy_children,
    reviewed_group_choices, verify_fine_dependencies,
)
from build_lexicon import checked_digest, emit_rows
from build_sense_alignment import LICENSE_SHA, SOURCE_SHA, load_reviewed
from build_senses import load_wordnet


ENTERABLE_ROOTS = ((2958343, "automobile"), (4490091, "truck"), (3281145, "elevator"))
ENTERABLE_EXCLUSIONS = ((3255322, "dumbwaiter"), (3394149, "freight elevator"))
MOUNTABLE_ROOTS = (
    (2834778, "bicycle"), (3790512, "motorcycle"), (3791053, "motor scooter"),
    (4149374, "scooter"), (4225987, "skateboard"), (4363559, "surfboard"),
    (3295773, "escalator"), (2377703, "saddle horse"), (2437136, "camel"),
)

# Transport masks are shifted down one bit from the C masks, omitting CONVEYANCE.
BOARDING = 1
ENTRY_DOMAIN = 7


def conditional_roles(choices, classify, boardable):
    roles_by_row, concepts_by_choice = [], []
    for i, alternatives, corroborated in choices:
        if len(alternatives) < 2:
            continue
        evidence = []
        unconditional = ENTRY_DOMAIN
        for sid in alternatives:
            supported, excluded = classify(sid)
            boarding = BOARDING if sid in boardable else 0
            supported = (supported << 1) | boarding
            excluded = (excluded << 1) | (BOARDING ^ boarding)
            unconditional &= supported
            evidence.append((sid, supported, excluded))
        options = 0
        for allowed in range(1, ENTRY_DOMAIN + 1):
            survivors = [(sid, supported, excluded) for sid, supported, excluded in evidence
                         if excluded & allowed != allowed]
            if not survivors:
                continue
            common = allowed
            for _, supported, excluded in survivors:
                if (supported | excluded) & allowed != allowed:
                    common = 0
                    break
                common &= supported
            options |= (common & ~unconditional) << ((allowed - 1) * 3)
            if common and len(survivors) == 1 and survivors[0][0] in corroborated:
                concepts_by_choice.append(((i << 3) | allowed, survivors[0][0]))
        if options:
            roles_by_row.append((i, options))
    return roles_by_row, concepts_by_choice


def broader_concepts(positives, parents):
    reachable = set(positives)
    pending = list(positives)
    while pending:
        for parent in parents[pending.pop()]:
            if parent not in reachable:
                reachable.add(parent)
                pending.append(parent)
    return reachable - positives


def verify_parent(frozen, alignment):
    manifest = json.loads((frozen / "senses-fine-roles-manifest.json").read_bytes())
    resource = frozen / "senses-fine-roles.inc"
    if (manifest["base_alignment_projection"] != alignment["projection"] or
            manifest["base_alignment_index_sha256"] != alignment["index_sha256"] or
            sha256(resource.read_bytes()).hexdigest() != manifest["index_sha256"]):
        raise ValueError("frozen fine-role index does not match its dependencies")
    return manifest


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
    checked_digest(args.jmdict, base["compressed_sha256"])
    wn_sha = checked_digest(args.wordnet, base["wordnet"]["compressed_sha256"])
    reviewed_sha = checked_digest(args.reviewed, SOURCE_SHA)
    license_sha = checked_digest(args.frozen / "WORDNET-JA-LICENSE.txt", LICENSE_SHA)
    if (wn_sha, reviewed_sha, license_sha) != (fine["wordnet_sha256"], fine["reviewed_source_sha256"],
                                               fine["reviewed_license_sha256"]):
        raise ValueError("fine-role source pins differ from the fixed sources")
    wordnet = load_wordnet(args.wordnet)
    words, classes, parents, *_ = wordnet
    children = taxonomy_children(parents)
    enterable = descendants(words, children, ENTERABLE_ROOTS) - descendants(words, children, ENTERABLE_EXCLUSIONS)
    mountable = descendants(words, children, MOUNTABLE_ROOTS)
    boardable = descendants(words, children, fine["boardable_roots"]) - descendants(
        words, children, fine["boardable_exclusions"])
    if len(boardable) != fine["boardable_synsets"]:
        raise ValueError("boarding concepts differ from the frozen class count")
    if enterable & mountable:
        raise ValueError("a synset has incompatible entry-role class assignments")
    solutions = (enterable, mountable)
    broader = tuple(broader_concepts(positives, parents) for positives in solutions)

    def classify(sid):
        supported = excluded = 0
        for i, (positive, ambiguous) in enumerate(zip(solutions, broader)):
            if sid in positive:
                supported |= 1 << i
            elif sid not in ambiguous:
                excluded |= 1 << i
        return supported, excluded

    reviewed = load_reviewed(args.reviewed, classes)
    edition, pool, rows, groups, writings = replay_noun_rows(args.jmdict, wordnet, args.frozen, base)
    if (len(rows) != fine["base_rows"] or len(rows) >= (1 << 28) or
            len(parents) != fine["noun_synsets"] or max(parents) >= (1 << 28)):
        raise ValueError("entry-role record layout exceeds its frozen index")
    # Missing records on a known concept are excluded for both roles. The
    # runtime checks concept membership in p7 before applying that default.
    entries = []
    for sid in sorted(enterable | mountable | broader[0] | broader[1]):
        support, exclude = classify(sid)
        if exclude == ALL_ROLES:
            raise ValueError("entry-role index included an excluded default")
        entries.append((sid << 4) | (exclude << 2) | support)
    choices = list(reviewed_group_choices(rows, pool, groups, writings, reviewed))
    grouped = noun_group_proof(choices, classify)
    conditionals, concepts = conditional_roles(choices, classify, boardable)

    fingerprint = sha256((f"noun-p8\n{fine['projection']}\n{fine['index_sha256']}\n"
                          f"{wn_sha}\n{reviewed_sha}\n{license_sha}\n").encode())
    for values in (entries, grouped):
        for value in values:
            fingerprint.update(value.to_bytes(4, "little"))
    for label, table in ((b"roles", conditionals), (b"concepts", concepts)):
        fingerprint.update(label)
        for key, value in table:
            fingerprint.update(key.to_bytes(4, "little"))
            fingerprint.update(value.to_bytes(4, "little"))
    version = f"jmdict-b-ng/{edition}/{fingerprint.hexdigest()}/noun-p8"
    artifact = args.output / "senses-entry-roles.inc"
    with artifact.open("w", encoding="ascii", newline="\n") as stream:
        stream.write("/* WordNet entry complements and reviewed bilingual rows. See SENSES.md. */\n")
        stream.write(f'#define MD_SENSE_ENTRY_EDITION "{version}"\n')
        emit(stream, "md_entry_synsets", entries)
        emit(stream, "md_entry_groups", grouped)
        emit_rows(stream, "MdEntryRecord", "md_entry_conditions", conditionals)
        emit_rows(stream, "MdEntryRecord", "md_entry_concepts", concepts)
    manifest = {
        "projection": version,
        "base_fine_projection": fine["projection"],
        "base_fine_index_sha256": fine["index_sha256"],
        "base_rows": len(rows),
        "wordnet_sha256": wn_sha,
        "reviewed_source_sha256": reviewed_sha,
        "reviewed_license_sha256": license_sha,
        "enterable_roots": ENTERABLE_ROOTS,
        "enterable_exclusions": ENTERABLE_EXCLUSIONS,
        "mountable_roots": MOUNTABLE_ROOTS,
        "enterable_synsets": len(enterable),
        "mountable_synsets": len(mountable),
        "broader_enterable_synsets": len(broader[0]),
        "broader_mountable_synsets": len(broader[1]),
        "group_rows_with_entry_evidence": len(grouped),
        "group_evidence_counts": dict(sorted(Counter(value & 15 for value in grouped).items())),
        "group_rows_with_conditional_evidence": len(conditionals),
        "conditional_concept_pairs": len(concepts),
        "group_rows_with_conditional_concept": len({key >> 3 for key, _ in concepts}),
        "index_sha256": sha256(artifact.read_bytes()).hexdigest(),
        "index_bytes": artifact.stat().st_size,
    }
    (args.output / "senses-entry-roles-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
