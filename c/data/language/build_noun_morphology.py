"""Project noun inflection relations from the matching official WordNet 3.0 release."""

import argparse
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
import tarfile

from build_lexicon import BLOCK, KEY_BYTES, StringPool, checked_digest, emit_rows
from build_senses import literal


SOURCE = "https://wordnetcode.princeton.edu/3.0/WordNet-3.0.tar.gz"
RELEASE = "WordNet-3.0/"
NOUN_EXCEPTIONS = RELEASE + "dict/noun.exc"
DATABASE_MEMBERS = {
    f"dict/{role}.{part}"
    for role in ("data", "index")
    for part in ("adj", "adv", "noun", "verb")
} | {"dict/index.sense"}
FORM = re.compile(r"[a-z.'_-]+")


def read_member(archive, name, limit):
    member = archive.getmember(name)
    if not member.isfile() or member.size > limit:
        raise ValueError(f"unexpected archive member: {name}")
    with archive.extractfile(member) as stream:
        return stream.read()


def match_database(full_archive, frozen_archive):
    with tarfile.open(full_archive, "r:gz") as full, tarfile.open(frozen_archive, "r:gz") as frozen:
        if set(frozen.getnames()) != DATABASE_MEMBERS or len(frozen.getmembers()) != len(DATABASE_MEMBERS):
            raise ValueError("unexpected member layout for the pinned WordNet database")
        digests = {}
        for name in sorted(DATABASE_MEMBERS):
            actual = sha256(read_member(full, RELEASE + name, 20_000_000)).hexdigest()
            expected = sha256(read_member(frozen, name, 20_000_000)).hexdigest()
            if actual != expected:
                raise ValueError(f"official full release and pinned database disagree: {name}")
            digests[name] = actual
        return read_member(full, NOUN_EXCEPTIONS, 100_000), digests


def inflection_maps(raw):
    analysis, generation = defaultdict(set), defaultdict(set)
    for line in raw.decode("ascii").splitlines():
        words = line.split()
        if len(words) < 2 or any(not FORM.fullmatch(word) or len(word) > KEY_BYTES for word in words):
            raise ValueError(f"malformed WordNet noun inflection row: {line!r}")
        surface, *bases = (word.replace("_", " ") for word in words)
        for base in bases:
            analysis[surface].add(base)
            generation[base].add(surface)
    if not analysis:
        raise ValueError("empty WordNet noun inflections")
    return analysis, generation


def build_index(groups, pool):
    rows = []
    for key, alternatives in sorted(groups.items()):
        count = len(alternatives)
        unique_form = pool.offset(next(iter(alternatives))) if count == 1 else 0
        rows.append((pool.offset(key), unique_form, count))
    return rows


def emit(out, pool, analysis, generation, edition):
    out.write("/* Generated WordNet noun inflections. See SENSES.md. */\n")
    out.write(f'#define MD_SENSE_MORPHOLOGY_EDITION "{edition}"\n')
    out.write(f"#define MD_NOUN_FORM_BLOCK {BLOCK}u\n")
    for i, block in enumerate(pool.blocks):
        out.write(f"static const char md_noun_form_text_{i}[] =\n")
        for start in range(0, len(block), 8):
            out.write("    " + " ".join(literal(form) for form in block[start:start + 8]) + "\n")
        out.write(";\n")
    out.write("static const char *const md_noun_form_text[] = {\n")
    for start in range(0, len(pool.blocks), 8):
        out.write("    " + ",".join(f"md_noun_form_text_{i}"
                  for i in range(start, min(start + 8, len(pool.blocks)))) + ",\n")
    out.write("};\n")
    emit_rows(out, "MdNounFormIndex", "md_noun_form_analysis", analysis)
    emit_rows(out, "MdNounFormIndex", "md_noun_form_generation", generation)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("full_release", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--wordnet-db", type=Path, required=True)
    parser.add_argument("--frozen", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    full_sha = checked_digest(args.full_release, args.sha256)
    p3 = json.loads((args.frozen / "senses-manifest.json").read_text(encoding="utf-8"))
    p4 = json.loads((args.frozen / "senses-roles-manifest.json").read_text(encoding="utf-8"))
    if (p4["base_projection"] != p3["projection"] or
            p4["base_index_sha256"] != p3["index_sha256"]):
        raise ValueError("noun sense and role evidence manifests disagree")
    for file, manifest in (("senses.inc", p3), ("senses-roles.inc", p4)):
        if sha256((args.frozen / file).read_bytes()).hexdigest() != manifest["index_sha256"]:
            raise ValueError(f"frozen projection digest mismatch: {file}")
    frozen_sha = checked_digest(args.wordnet_db, p3["wordnet"]["compressed_sha256"])
    raw, database_matches = match_database(args.full_release, args.wordnet_db)
    raw_sha = sha256(raw).hexdigest()
    analysis, generation = inflection_maps(raw)
    proof = f"noun-p5\n{p4['projection']}\n{p4['index_sha256']}\n{full_sha}\n{raw_sha}\n"
    prefix = p4["projection"].rsplit("/", 2)[0]
    edition = f"{prefix}/{sha256(proof.encode()).hexdigest()}/noun-p5"

    pool = StringPool()
    analyzed, generated = build_index(analysis, pool), build_index(generation, pool)
    target = args.output / "senses-morphology.inc"
    with target.open("w", encoding="utf-8", newline="\n") as out:
        emit(out, pool, analyzed, generated, edition)
    manifest = {
        "projection": edition,
        "base_role_projection": p4["projection"],
        "base_role_index_sha256": p4["index_sha256"],
        "source": SOURCE,
        "full_release_sha256": full_sha,
        "matched_database_sha256": frozen_sha,
        "matched_database_members": database_matches,
        "source_member": NOUN_EXCEPTIONS,
        "source_member_sha256": raw_sha,
        "source_member_bytes": len(raw),
        "relations": sum(row[-1] for row in analyzed),
        "surface_forms": len(analyzed),
        "ambiguous_surface_forms": sum(row[-1] > 1 for row in analyzed),
        "base_forms": len(generated),
        "ambiguous_base_forms": sum(row[-1] > 1 for row in generated),
        "index_sha256": sha256(target.read_bytes()).hexdigest(),
        "index_bytes": target.stat().st_size,
    }
    (args.output / "senses-morphology-manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
