"""Build a read-only bilingual noun sense index from two pinned local archives."""

import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import gzip
import json
from pathlib import Path
import re
import tarfile
import xml.etree.ElementTree as ET

from build_lexicon import (
    BLOCK, COMMON_NOUN, KANA_USAGE, KEY_BYTES, SOURCE, WORDNET, XML_LANG,
    PRIORITY, StringPool, checked_digest, emit_rows, english_key, form_priority, variants,
)


PERSON, ANIMAL, ARTIFACT, LOCATION, SUBSTANCE, ABSTRACT, OTHER, ORGANIZATION, FOOD, EVENT, BODY, PLANT = (
    1 << bit for bit in range(12)
)
CLASS_BY_FILE = {
    3: OTHER, 4: EVENT, 5: ANIMAL, 6: ARTIFACT, 7: ABSTRACT, 8: BODY, 9: ABSTRACT,
    10: ABSTRACT, 11: EVENT, 12: ABSTRACT, 13: FOOD, 14: OTHER, 15: LOCATION,
    16: ABSTRACT, 17: OTHER, 18: PERSON, 19: ABSTRACT, 20: PLANT, 21: ABSTRACT,
    22: EVENT, 23: ABSTRACT, 24: ABSTRACT, 25: ABSTRACT, 26: ABSTRACT, 27: SUBSTANCE,
    28: ABSTRACT,
}
ADJECTIVAL_NOUN = "adjectival nouns or quasi-adjectives (keiyodoshi)"
NARROW_USAGE = {
    "archaism", "archaic", "dated term", "obsolete term", "obscure term",
    "vulgar expression or word", "derogatory", "jocular, humorous term",
}
MAX_PROJECTION_BYTES = 40_000_000
TAXON_RANK = r"(?:order|suborder|superfamily|family|subfamily|genus|subgenus|class|subclass|phylum|subphylum)"
SENSE_EXACT = 1
CANONICAL_LABEL_REFERENCE = "#define MD_SREF(block,offset) (md_sense_text_##block+(offset))\n"
OFFSET_LABEL_REFERENCE = "#define MD_SREF(block,offset) ((block)*MD_SENSE_BLOCK+(offset))\n"


def archive_member(archive, name, limit):
    member = archive.getmember("dict/" + name)
    if not member.isfile() or member.size > limit:
        raise ValueError(f"unexpected WordNet member: {name}")
    return archive.extractfile(member)


def load_wordnet(path):
    words = defaultdict(set)
    classes, parents, memberships, spellings = {}, {}, {}, {}
    named_taxa = defaultdict(set)
    other_pos = set()
    with tarfile.open(path, "r:gz") as source:
        with archive_member(source, "data.noun", 20_000_000) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                fields = line.decode("ascii").partition(" | ")[0].split()
                sid, file, pos = int(fields[0]), int(fields[1]), fields[2]
                if pos != "n" or file not in CLASS_BY_FILE or sid == 0:
                    raise ValueError("unexpected WordNet noun record")
                end = 4 + 2 * int(fields[3], 16)
                labels = {lemma.replace("_", " ") for lemma in fields[4:end:2]}
                spellings[sid] = labels
                for lemma in labels:
                    if lemma == english_key(lemma):
                        words[lemma].add(sid)
                    if re.fullmatch(TAXON_RANK + r" [A-Z][A-Za-z-]+", lemma):
                        named_taxa[lemma].add(sid)
                classes[sid] = CLASS_BY_FILE[file]
                p_end = end + 1 + 4 * int(fields[end])
                parents[sid] = tuple(int(fields[i + 1]) for i in range(end + 1, p_end, 4)
                                     if fields[i] in ("@", "@i") and fields[i + 2] == "n")
                memberships[sid] = tuple(int(fields[i + 1]) for i in range(end + 1, p_end, 4)
                                         if fields[i] == "#m" and fields[i + 2] == "n")
        for pos in ("adj", "adv", "verb"):
            with archive_member(source, "index." + pos, 15_000_000) as stream:
                for line in stream:
                    if line.startswith(b" "):
                        continue
                    label = line.decode("ascii").split()[0].replace("_", " ")
                    if label == english_key(label):
                        other_pos.add(label)

    # The lexical file alone treats buildings as artefacts and natural geographical
    # features as physical objects. Only taxonomy descendants of place-like
    # concepts can occupy a spatial destination without lexical guessing.
    roots = {
        ORGANIZATION: {"organization", "organisation", "social group"},
        LOCATION: {"building", "edifice", "facility", "geological formation", "body of water"},
    }
    refinements = {flag: {sid for sid, labels in spellings.items() if labels & aliases}
                   for flag, aliases in roots.items()}
    if any(not values for values in refinements.values()):
        raise ValueError("WordNet taxonomy anchors absent")
    for sid, coarse in classes.items():
        if coarse not in (OTHER, ARTIFACT):
            continue
        wanted = ORGANIZATION if coarse == OTHER else LOCATION
        queue, visited = [sid], set()
        while queue:
            current = queue.pop()
            if current in visited:
                continue
            visited.add(current)
            if current in refinements[wanted]:
                classes[sid] = wanted
                break
            if coarse == OTHER and current in refinements[LOCATION]:
                classes[sid] = LOCATION
                break
            queue.extend(parents.get(current, ()))
    return dict(words), classes, parents, memberships, named_taxa, other_pos


def choose_japanese(writings, readings, kana):
    forms = readings if kana or not writings else writings
    warning = "re_inf" if forms is readings else "ke_inf"
    legal = [(form, node) for form, node in forms if node.find(warning) is None]
    if not legal:
        return None

    def priority(record):
        marks = form_priority(record[1]) & PRIORITY
        return sum(2 if flag.endswith("1") else 1 for flag in marks)

    selected = max(legal, key=priority)
    return selected[0], priority(selected)


def gloss_keys(gloss):
    text = gloss.text
    key = english_key(text)
    if key and key == text:
        return ((key, None, None),)

    # A leading parenthesized modifier is optional in a JMdict gloss.
    # Preserve both source forms and validate each separately against WordNet.
    match = re.fullmatch(r"\(([^()]+)\) ([^()]+)", text or "")
    if match:
        qualifier, noun = match.groups()
        forms = (qualifier + " " + noun, noun)
        return tuple((form, None, None) for form in forms if english_key(form) == form)

    # A trailing noun in parentheses is accepted only when the WordNet
    # graph confirms it as a category of the head word.
    match = re.fullmatch(r"([^()]+) \(([^()]+)\)", text or "")
    if match:
        key, category = match.groups()
        if english_key(key) == key and english_key(category) == category:
            return ((key, category, None),)
        taxon = re.fullmatch(r"(?:(?:any|a|an) )?([a-z]+(?: [a-z]+){0,3}) of the ("
                             + TAXON_RANK + r" [A-Z][A-Za-z-]+)(?:, (?:esp\.|e\.g\.) .+)?",
                             category)
        if taxon and english_key(key) == key:
            return ((key, taxon[1], taxon[2]),)
    return ()


def class_union(classes, offsets):
    found = 0
    for offset in offsets:
        found |= classes[offset]
    return found


def match_readings(glosses, words, classes, ancestors, member_of, named_taxa):
    source = defaultdict(set)
    for key, category, taxon in glosses:
        offsets = words.get(key)
        if not offsets:
            continue
        if category:
            hints = words.get(category, ())
            if not hints:
                continue
            offsets = {offset for offset in offsets if ancestors(offset) & hints}
            if not offsets:
                continue
        if taxon:
            ranks = named_taxa.get(taxon)
            if not ranks:
                continue
            offsets = {offset for offset in offsets if member_of(offset) & ranks}
            if not offsets:
                continue
        source[key].update(offsets)
    if not source:
        return {}, False
    common_synsets = set.intersection(*source.values())
    common_classes = class_union(classes, next(iter(source.values())))
    for offsets in source.values():
        common_classes &= class_union(classes, offsets)

    found = {}
    role_grounded = True
    for key, offsets in source.items():
        linked = set()
        if not common_synsets and len(source) > 1 and len(offsets) > 1:
            others = (values for label, values in source.items() if label != key)
            comparable = [{offset for offset in offsets if any(offset in ancestors(other) or
                           other in ancestors(offset) for other in values)} for values in others]
            linked = set.intersection(*comparable)
        if common_synsets or linked:
            selected = common_synsets or linked
        elif common_classes:
            selected = {offset for offset in offsets if classes[offset] & common_classes}
            # A shared coarse class is useful for proposing an alignment.
            # It is insufficient proof if it discarded another possible class.
            if selected != offsets:
                role_grounded = False
        else:
            selected = offsets
        exact = len(selected) == 1 and (bool(common_synsets or linked) or len(offsets) == 1)
        found[key] = selected, exact
    return found, role_grounded


def collect(path, words, classes, parents, memberships, named_taxa, other_pos,
            sense_writings=None, grouped_concepts=None):
    en, ja = defaultdict(list), defaultdict(list)
    withheld_en, missing_ja = defaultdict(set), defaultdict(int)
    counts = Counter()
    role_types = {}
    cached_ancestors, cached_memberships = {}, {}

    def reachable(sid, cache, follow_memberships):
        if sid not in cache:
            reached, queue = set(), [sid]
            while queue:
                current = queue.pop()
                if current not in reached:
                    reached.add(current)
                    queue.extend(parents.get(current, ()))
                    if follow_memberships:
                        queue.extend(memberships.get(current, ()))
            cache[sid] = reached
        return cache[sid]

    def ancestors(sid):
        return reachable(sid, cached_ancestors, False)

    def member_of(sid):
        return reachable(sid, cached_memberships, True)
    with gzip.open(path, "rb") as stream:
        events = ET.iterparse(stream, events=("start", "end"))
        _, root = next(events)
        edition = root.get("created", "")
        if root.tag != "JMdict" or root.get("version") != "1.10" or not re.fullmatch(r"\d{4}-\d{2}-\d{2}", edition):
            raise ValueError("expected dated JMdict NG XML version 1.10")

        for event, entry in events:
            if event != "end" or entry.tag != "entry":
                continue
            number = int(entry.findtext("ent_seq"))
            pos = set()
            counts["entries"] += 1
            for order, sense in enumerate(entry.findall("sense"), 1):
                pos = {node.text for node in sense.findall("pos")} or pos
                if not pos & {COMMON_NOUN, "proper noun"}:
                    continue
                counts["noun_senses_examined"] += 1
                if not (0 < number < (1 << 32) and 0 < order < (1 << 16)):
                    raise ValueError("JMdict identifier exceeds projection representation")

                writings, readings = variants(entry, sense)
                ja_forms = {form for form, _ in writings + readings}
                tags = {tag.text for tag in sense.findall("misc")}
                glosses = list(dict.fromkeys(key for gloss in sense.findall("gloss")
                    if gloss.get(XML_LANG, "eng") == "eng" and not gloss.get("g_type")
                    for key in gloss_keys(gloss)))
                matched, role_grounded = match_readings(
                    glosses, words, classes, ancestors, member_of, named_taxa)
                eligible = COMMON_NOUN in pos and "proper noun" not in pos and not tags & NARROW_USAGE and \
                    sense.find("dial") is None and (
                        ADJECTIVAL_NOUN not in pos or any(key not in other_pos for key in matched))
                target = choose_japanese(writings, readings, KANA_USAGE in tags) if eligible else None
                first = next(iter(matched), None)
                if target and first:
                    ja_target, priority = target
                    if sense_writings is not None and writings:
                        sense_writings[number, order] = tuple(form for form, _ in writings)
                    counts["bilingual_jmdict_senses"] += 1
                    for key, (offsets, exact) in matched.items():
                        by_class = defaultdict(set)
                        for sid in offsets:
                            by_class[classes[sid]].add(sid)
                        for mask, alternatives in sorted(by_class.items()):
                            synset = next(iter(alternatives)) if len(alternatives) == 1 else 0
                            flags = SENSE_EXACT if exact else 0
                            en[key].append((key, ja_target, mask, number, synset, order, flags, priority))
                            if grouped_concepts is not None and role_grounded and not synset:
                                grouped_concepts[key, ja_target, mask, number, order].update(alternatives)
                    all_offsets = set().union(*(offsets for offsets, _ in matched.values()))
                    mask = class_union(classes, all_offsets)
                    if role_grounded and not mask & OTHER:
                        role_types[number, order] = mask
                    synset = next(iter(all_offsets)) if len(all_offsets) == 1 else 0
                    flags = SENSE_EXACT if synset and all(exact for _, exact in matched.values()) else 0
                    if grouped_concepts is not None and role_grounded and not synset:
                        grouped_concepts[first, ja_target, mask, number, order].update(all_offsets)
                    for form in ja_forms:
                        ja[form].append((first, ja_target, mask, number, synset, order, flags, priority))
                else:
                    mask = 0
                    for key, (offsets, exact) in matched.items():
                        types = class_union(classes, offsets)
                        synset = next(iter(offsets)) if exact else 0
                        withheld_en[key].add((types, synset))
                        mask |= types
                    # Lexical English homographs which cannot be linked to a noun
                    # stay available on the Japanese side as unclassified readings.
                    for form in ja_forms:
                        missing_ja[form] |= mask or OTHER
            root.clear()
    missing_en = {}
    for key in en.keys() | withheld_en.keys():
        projected = en.get(key, ())
        exact = {row[4] for row in projected if row[4] and row[6] & SENSE_EXACT}
        withheld = 0
        for types, synset in withheld_en.get(key, ()):
            if not synset or synset not in exact:
                withheld |= types
        represented = withheld
        for row in projected:
            represented |= row[2]
        unresolved = withheld | (class_union(classes, words[key]) & ~represented)
        if unresolved:
            missing_en[key] = unresolved
    return edition, en, ja, missing_en, missing_ja, counts, role_types


def index(groups, incomplete, pool, rows, ranges, counts, label):
    out = []
    for key in sorted(groups.keys() | incomplete.keys(), key=lambda form: form.encode("utf-8")):
        candidates = tuple(sorted(set(groups.get(key, ())),
                                  key=lambda row: (-bool(row[6] & SENSE_EXACT), -row[7], row[3], row[5],
                                                   row[0], row[1], row[2], row[4])))
        if candidates not in ranges:
            ranges[candidates] = len(rows)
            for en, ja, types, entry, sid, sense, flags, _ in candidates:
                rows.append((pool.offset(en), pool.offset(ja), types, entry, sid, sense, flags))
        out.append((pool.offset(key), ranges[candidates], len(candidates), incomplete.get(key, 0)))
        counts[label + "_keys"] += 1
        counts[label + "_candidate_rows"] += len(candidates)
        counts[label + "_ambiguous"] += len(candidates) > 1
        counts[label + "_incomplete"] += bool(incomplete.get(key, 0))
        counts[label + "_max_candidates"] = max(counts[label + "_max_candidates"], len(candidates))
    return out


def literal(value):
    return json.dumps(value, ensure_ascii=False)[:-1].replace("?", "\\?") + '\\000"'


def emit(out, version, pool, readings, en, ja, *, label_reference=OFFSET_LABEL_REFERENCE):
    out.write("/* Generated JMdict and WordNet data. See SENSES.md. */\n")
    out.write(f'#define MD_SENSE_EDITION "{version}"\n#define MD_SENSE_BLOCK {BLOCK}u\n')
    out.write(f"#define MD_SENSE_MAX_KEY {KEY_BYTES}u\n")
    for i, block in enumerate(pool.blocks):
        out.write(f"static const char md_sense_text_{i}[] =\n")
        for n in range(0, len(block), 8):
            out.write("    " + " ".join(literal(text) for text in block[n:n + 8]) + "\n")
        out.write(";\n")
    out.write("static const char *const md_sense_text[] = {\n")
    for n in range(0, len(pool.blocks), 8):
        out.write("    " + ",".join(f"md_sense_text_{i}" for i in range(n, min(n + 8, len(pool.blocks)))) + ",\n")
    out.write("};\n")
    out.write(label_reference)
    out.write("static const MdSense md_sense_rows[] = {\n")
    for en_offset, ja_offset, types, entry, sid, sense, flags in readings:
        e = f"MD_SREF({en_offset // BLOCK},{en_offset % BLOCK})"
        j = f"MD_SREF({ja_offset // BLOCK},{ja_offset % BLOCK})"
        out.write(f"    {{{e},{j},{types}u,{entry}u,{sid}u,{sense}u,{flags}u}},\n")
    out.write("};\n#undef MD_SREF\n")
    emit_rows(out, "MdSenseIndex", "md_sense_en", en)
    emit_rows(out, "MdSenseIndex", "md_sense_ja", ja)


class DigestWriter:
    def __init__(self):
        self.digest = sha256()
        self.bytes = 0

    def write(self, text):
        data = text.encode("utf-8")
        self.digest.update(data)
        self.bytes += len(data)


def canonical_index(data):
    # Preserve the noun-p3 identity used to bind row-indexed evidence.
    reference = OFFSET_LABEL_REFERENCE.encode("ascii")
    if data.count(reference) != 1:
        raise ValueError("expected one offset label declaration in the noun index")
    return data.replace(reference, CANONICAL_LABEL_REFERENCE.encode("ascii"), 1)


def verify_index_file(path, manifest):
    data = path.read_bytes()
    if "storage" in manifest:
        storage = manifest["storage"]
        if len(data) != storage["bytes"] or sha256(data).hexdigest() != storage["sha256"]:
            raise ValueError(f"frozen projection storage mismatch: {path.name}")
        data = canonical_index(data)
    if len(data) != manifest["index_bytes"] or sha256(data).hexdigest() != manifest["index_sha256"]:
        raise ValueError(f"frozen projection digest mismatch: {path.name}")


def verify_frozen_index(frozen_dir, frozen, base_version, pool, rows, en, ja):
    # Sidecars address the frozen row sequence. Verify the complete replay.
    base = DigestWriter()
    emit(base, base_version, pool, rows, en, ja, label_reference=CANONICAL_LABEL_REFERENCE)
    frozen_sha = base.digest.hexdigest()
    if (frozen["projection"] != base_version or frozen["index_bytes"] != base.bytes or
            frozen["index_sha256"] != frozen_sha):
        raise ValueError("regenerated row layout does not match the frozen noun index")
    verify_index_file(frozen_dir / "senses.inc", frozen)
    return frozen_sha


def emit_role_evidence(output, frozen_dir, edition, base_version, pool, rows, en, ja, role_types):
    frozen = json.loads((frozen_dir / "senses-manifest.json").read_text(encoding="utf-8"))
    frozen_sha = verify_frozen_index(frozen_dir, frozen, base_version, pool, rows, en, ja)
    evidence = [0] * ((len(rows) + 31) // 32)
    count = 0
    for i, (_, _, types, entry, _, sense, flags) in enumerate(rows):
        # An English row can be a type-specific slice of a mixed gloss.
        # Only a row carrying the full supported set can prove a role.
        if not flags & SENSE_EXACT and types == role_types.get((entry, sense)):
            evidence[i // 32] |= 1 << (i % 32)
            count += 1
    identity = sha256(f"noun-p4\n{base_version}\n{frozen_sha}\n".encode())
    for word in evidence:
        identity.update(word.to_bytes(4, "little"))
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/noun-p4"
    path = output / "senses-roles.inc"
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated noun role evidence. See SENSES.md. */\n")
        out.write(f'#define MD_SENSE_ROLE_EDITION "{version}"\n')
        out.write("static const uint32_t md_sense_role_proof[] = {\n")
        for i in range(0, len(evidence), 8):
            out.write("    " + ",".join(f"0x{word:08x}u" for word in evidence[i:i+8]) + ",\n")
        out.write("};\n")
    manifest = {
        "projection": version, "base_projection": base_version,
        "base_index_sha256": frozen_sha, "base_rows": len(rows),
        "new_role_evidence_rows": count,
        "index_sha256": sha256(path.read_bytes()).hexdigest(), "index_bytes": path.stat().st_size,
    }
    (output / "senses-roles-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",
                                                         encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--wordnet-sha256", required=True)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--role-evidence", type=Path, metavar="FROZEN_INDEX_DIR",
                        help="emit role proof over the existing p3 index without replacing that index")
    args = parser.parse_args()
    digest = checked_digest(args.source, args.sha256)
    wn_digest = checked_digest(args.wordnet, args.wordnet_sha256)
    words, classes, parents, memberships, named_taxa, other_pos = load_wordnet(args.wordnet)
    edition, en, ja, missing_en, missing_ja, counts, role_types = collect(
        args.source, words, classes, parents, memberships, named_taxa, other_pos)
    pool, rows, ranges = StringPool(), [], {}
    en_index = index(en, missing_en, pool, rows, ranges, counts, "en")
    ja_index = index(ja, missing_ja, pool, rows, ranges, counts, "ja")
    counts["compiled_candidate_rows"] = len(rows)
    if not rows or not en_index or not ja_index:
        raise ValueError("bilingual sense index is empty")
    identity = sha256(f"noun-p3\n{digest}\n{wn_digest}\n".encode())
    identity.update(json.dumps([pool.blocks, rows, en_index, ja_index],
                               separators=(",", ":"), ensure_ascii=False).encode())
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/noun-p3"
    if args.role_evidence:
        emit_role_evidence(args.output, args.role_evidence, edition, version, pool, rows,
                           en_index, ja_index, role_types)
        return
    path = args.output / "senses.inc"
    with path.open("w", encoding="utf-8", newline="\n") as out:
        emit(out, version, pool, rows, en_index, ja_index)
    data = path.read_bytes()
    if len(data) > MAX_PROJECTION_BYTES:
        raise ValueError("generated noun data exceeded its build limit")
    canonical = canonical_index(data)
    manifest = {
        "projection": version,
        "source": SOURCE, "xml_version": "1.10", "compressed_sha256": digest,
        "wordnet": {"source": WORDNET, "version": "3.0", "compressed_sha256": wn_digest,
                    "noun_synsets": len(classes), "common_noun_labels": len(words)},
        "index_sha256": sha256(canonical).hexdigest(), "index_bytes": len(canonical),
        "storage": {"sha256": sha256(data).hexdigest(), "bytes": len(data)},
        "coverage": dict(sorted(counts.items())),
    }
    (args.output / "senses-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",
                                                      encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
