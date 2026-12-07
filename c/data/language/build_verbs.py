"""Build the unambiguous verb projection used by the C17 language core."""

from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import argparse
import gzip
import json
import re
import tarfile
import xml.etree.ElementTree as ET

from build_lexicon import (
    SOURCE, WORDNET, XML_LANG, checked_digest, has_priority, variants,
    written_target,
)


VERB_POS = {
    "Ichidan verb": "V_ICHIDAN",
    "Ichidan verb - kureru special class": "V_ICHIDAN",
    "Godan verb - -aru special class": "V_RU",
    "Godan verb - Iku/Yuku special class": "V_IKU",
    "Godan verb with 'u' ending": "V_U",
    "Godan verb with 'u' ending (special class)": "V_U",
    "Godan verb with 'ku' ending": "V_KU",
    "Godan verb with 'gu' ending": "V_GU",
    "Godan verb with 'su' ending": "V_SU",
    "Godan verb with 'tsu' ending": "V_TSU",
    "Godan verb with 'nu' ending": "V_NU",
    "Godan verb with 'bu' ending": "V_BU",
    "Godan verb with 'mu' ending": "V_MU",
    "Godan verb with 'ru' ending": "V_RU",
    "Godan verb with 'ru' ending (irregular verb)": "V_RU",
    "Suru verb - included": "V_SURU",
    "Suru verb - special class": "V_SURU",
    "Kuru verb - special class": "V_KURU",
}
POS_CONJUGATION = {"V_U": "う", "V_KU": "く", "V_GU": "ぐ", "V_SU": "す",
                   "V_TSU": "つ", "V_NU": "ぬ", "V_BU": "ぶ", "V_MU": "む",
                   "V_RU": "る", "V_ICHIDAN": "る", "V_SURU": "する",
                   "V_KURU": "来る", "V_IKU": "く"}
ENGLISH_WORD = re.compile(r"[A-Za-z]+\Z")
GRAMMAR_WORDS = {"be", "am", "is", "are", "was", "were", "do", "does", "did",
                 "have", "has", "had"}


def regular_past(word):
    if word.endswith("e"):
        return word + "d"
    if len(word) > 2 and word.endswith("y") and word[-2] not in "aeiou":
        return word[:-1] + "ied"
    if word.endswith("c"):
        return None
    if len(word) > 2 and word[-1] not in "aeiouwxy" and word[-2] in "aeiou" and word[-3] not in "aeiou":
        return None
    return word + "ed"


def curated_forms(language_source, frame_source):
    source = language_source.read_text(encoding="utf-8")
    frames = frame_source.read_text(encoding="utf-8")
    english, japanese = set(), set()
    for match in re.finditer(r'LEGACY_VERB\("([^"\\]+)"\s*,\s*"[^"\\]*"\s*,\s*"([^"\\]+)"', source):
        english.add(match.group(1).lower())
        japanese.add(match.group(2))
    block = re.search(r"static const Verb contextual_verbs\[\]\s*=\s*\{(.*?)\n\};", frames, re.S)
    if not block:
        raise ValueError("contextual verb frame table was not found")
    for line in block.group(1).splitlines():
        match = re.match(r'\s*\{"([^"\\]+)"\s*,\s*"[^"\\]*"\s*,\s*"([^"\\]+)"', line)
        if not match:
            continue
        flags = line.split("}", 1)[0]
        if "VB_JAPANESE_ONLY" not in flags:
            english.add(match.group(1).lower())
        if "VB_ENGLISH_ONLY" not in flags:
            japanese.add(match.group(2))
    for match in re.finditer(r"static const Verb \w+\s*=\s*\{\.en=\"([^\"]+)\".*?\.ja=\"([^\"]+)\"", source):
        english.add(match.group(1).lower())
        japanese.add(match.group(2))
    return english, japanese


def wordnet_verbs(wordnet_source):
    verbs = set()
    with tarfile.open(wordnet_source, "r:gz") as archive:
        member = archive.getmember("dict/index.verb")
        if not member.isfile() or member.size > 15_000_000:
            raise ValueError("unexpected WordNet verb index")
        with archive.extractfile(member) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                verbs.add(line.decode("ascii").split()[0].replace("_", " "))
    if not verbs:
        raise ValueError("WordNet verb index is empty")
    return verbs


def irregular_bases(wordnet_source):
    bases = set()
    with tarfile.open(wordnet_source, "r:gz") as archive:
        member = archive.getmember("WordNet-3.0/dict/verb.exc")
        if not member.isfile() or member.size > 250_000:
            raise ValueError("unexpected WordNet verb exception file")
        with archive.extractfile(member) as stream:
            for line in stream:
                parts = line.decode("ascii").split()
                if len(parts) > 1:
                    bases.update(parts[1:])
    return bases


def collect(source, english_verbs, irregular, curated_en, curated_ja):
    pairs = defaultdict(int)
    counters = defaultdict(int)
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
            for sense in entry.findall("sense"):
                inherited_pos = {node.text for node in sense.findall("pos")} or inherited_pos
                conjugations = {VERB_POS[pos] for pos in inherited_pos if pos in VERB_POS}
                if len(conjugations) != 1:
                    continue
                conjugation = next(iter(conjugations))
                if not (0 < int(entry.findtext("ent_seq")) < (1 << 24)):
                    raise ValueError("JMdict entry ID exceeds projection representation")
                writings, readings = variants(entry, sense)
                if not any(has_priority(node) for _, node in writings + readings):
                    continue
                japanese = written_target(writings, "ke_inf") if writings else None
                if not japanese:
                    japanese = written_target(readings, "re_inf")
                if not japanese or not japanese.endswith(POS_CONJUGATION[conjugation]):
                    continue
                glosses = {node.text for node in sense.findall("gloss")
                           if node.get(XML_LANG, "eng") == "eng" and not node.get("g_type")}
                for gloss in glosses:
                    if gloss and gloss.startswith("to "):
                        gloss = gloss[3:]
                    if not gloss or not ENGLISH_WORD.fullmatch(gloss):
                        continue
                    english = gloss.lower()
                    if english in GRAMMAR_WORDS or english not in english_verbs:
                        continue
                    role = 1 if "transitive verb" in inherited_pos else 0
                    pairs[(english, japanese, conjugation)] |= role
                    counters["sense_pairs"] += 1
            entry.clear()

    by_english, by_japanese = defaultdict(set), defaultdict(set)
    for english, japanese, conjugation in pairs:
        by_english[english].add((japanese, conjugation))
        by_japanese[japanese].add((english, conjugation))
    english_unique = {word: next(iter(candidates)) for word, candidates in by_english.items()
                      if len(candidates) == 1}
    japanese_unique = {word: next(iter(candidates)) for word, candidates in by_japanese.items()
                       if len(candidates) == 1}

    rows = {}
    for english, (japanese, conjugation) in english_unique.items():
        if english in curated_en:
            continue
        past = regular_past(english)
        if not past or english in irregular:
            continue
        flags = "VB_ENGLISH_ONLY" if japanese not in japanese_unique or japanese in curated_ja else "0"
        roles = "ARG_DIRECT" if pairs[(english, japanese, conjugation)] else "0"
        rows[(english, japanese, conjugation, flags)] = (past, roles)
    for japanese, (english, conjugation) in japanese_unique.items():
        if japanese in curated_ja or english in curated_en:
            continue
        past = regular_past(english)
        if not past or english in irregular:
            continue
        flags = "VB_JAPANESE_ONLY" if english not in english_unique or english in curated_en else "0"
        roles = "ARG_DIRECT" if pairs[(english, japanese, conjugation)] else "0"
        rows[(english, japanese, conjugation, flags)] = (past, roles)
    return edition, pairs, by_english, by_japanese, rows, counters


def emit(path, version, rows):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from pinned JMdict NG and WordNet 3.0; see README.md. */\n")
        for (english, japanese, conjugation, flags), (past, roles) in sorted(rows.items()):
            out.write(f'    {{"{english}","{past}","{japanese}",{conjugation},{roles},NULL,0,0,0,0,NULL,false,{flags}}},\n')
        out.write(f'/* {version} */\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--wordnet-sha256", required=True)
    parser.add_argument("--wordnet-morphology", required=True, type=Path)
    parser.add_argument("--wordnet-morphology-sha256", required=True)
    parser.add_argument("--language-source", type=Path, default=Path(__file__).parents[2] / "src/core/language.c")
    parser.add_argument("--frame-source", type=Path, default=Path(__file__).parents[2] / "src/core/verb_frames.inc")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()
    source_sha = checked_digest(args.source, args.sha256)
    wordnet_sha = checked_digest(args.wordnet, args.wordnet_sha256)
    morphology_sha = checked_digest(args.wordnet_morphology, args.wordnet_morphology_sha256)
    curated_en, curated_ja = curated_forms(args.language_source, args.frame_source)
    english_verbs = wordnet_verbs(args.wordnet)
    irregular = irregular_bases(args.wordnet_morphology)
    edition, pairs, by_english, by_japanese, rows, counters = collect(
        args.source, english_verbs, irregular, curated_en, curated_ja)
    identity = sha256(f"jmdict-verb-p1\n{source_sha}\n{wordnet_sha}\n{morphology_sha}\n".encode())
    identity.update(json.dumps(sorted((key, value) for key, value in pairs.items()),
                               ensure_ascii=False, separators=(",", ":")).encode())
    identity.update("\n".join(sorted(curated_en)).encode())
    identity.update("\n".join(sorted(curated_ja)).encode())
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/verb-p1"
    data = args.output / "verbs.inc"
    emit(data, version, rows)
    repo = Path(__file__).parents[2].resolve()
    manifest = {
        "projection": version, "source": SOURCE, "xml_version": "1.10",
        "compressed_sha256": source_sha,
        "wordnet": {"source": WORDNET, "version": "3.0", "compressed_sha256": wordnet_sha},
        "wordnet_morphology": {"source": "https://wordnetcode.princeton.edu/3.0/WordNet-3.0.tar.gz",
                               "version": "3.0", "compressed_sha256": morphology_sha,
                               "member": "WordNet-3.0/dict/verb.exc"},
        "curated_sources": [args.language_source.resolve().relative_to(repo).as_posix(),
                             args.frame_source.resolve().relative_to(repo).as_posix()],
        "counts": {"bilingual_pairs": len(pairs), "english_keys": len(by_english),
                   "japanese_keys": len(by_japanese), "rows": len(rows),
                   "english_curated": len(curated_en), "japanese_curated": len(curated_ja),
                   **dict(sorted(counters.items()))},
        "index_sha256": sha256(data.read_bytes()).hexdigest(), "index_bytes": data.stat().st_size,
    }
    (args.output / "verbs-manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                                       encoding="utf-8", newline="\n")
    print(json.dumps(manifest, ensure_ascii=False))


if __name__ == "__main__":
    main()
