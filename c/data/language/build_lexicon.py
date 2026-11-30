"""Project a pinned JMdict NG basic snapshot to C read-only indexes."""

from collections import Counter
from hashlib import sha256
from pathlib import Path
import argparse
import gzip
import json
import re
import tarfile
import xml.etree.ElementTree as ET

BLOCK = 8192
KEY_BYTES = 96
COMMON_NOUN = "noun (common) (futsuumeishi)"
NOUN_POS = {COMMON_NOUN, "proper noun", "adverbial noun (fukushitekimeishi)",
            "nouns which may take the genitive case particle 'no'",
            "noun or participle which takes the aux. verb suru"}
KANA_USAGE = "word usually written using kana alone"
ENGLISH = re.compile(r"[A-Za-z]+(?:[ -][A-Za-z]+){0,3}\Z")
PRIORITY = {"news1", "ichi1", "spec1", "gai1", "news2", "ichi2", "spec2", "gai2"}
XML_LANG = "{http://www.w3.org/XML/1998/namespace}lang"
SOURCE = "https://www.edrdg.org/pub/Nihongo/JMdict_b_NG.gz"
WORDNET = "https://wordnetcode.princeton.edu/3.0/WNdb-3.0.tar.gz"


def english_key(text):
    return text.lower() if text and len(text) <= KEY_BYTES and ENGLISH.fullmatch(text) else None


def japanese_key(text):
    if not text or len(text.encode()) > KEY_BYTES or not text.isprintable():
        return None
    return text if any("\u3000" <= c <= "\u9fff" or "\U00020000" <= c <= "\U000323af"
                       for c in text) else None


def form_priority(node):
    return {mark.text for mark in node.findall("ke_pri") + node.findall("re_pri")}


def has_priority(node):
    return bool(form_priority(node) & PRIORITY)


def variants(entry, sense):
    k_restrictions = {element.text for element in sense.findall("stagk")}
    r_restrictions = {element.text for element in sense.findall("stagr")}
    writings = []
    for node in entry.findall("k_ele"):
        form = japanese_key(node.findtext("keb"))
        if form and (not k_restrictions or form in k_restrictions):
            writings.append((form, node))
    valid_writings = {form for form, _ in writings}
    readings = []
    usable_writings = set()
    for node in entry.findall("r_ele"):
        form = japanese_key(node.findtext("reb"))
        if not form or (r_restrictions and form not in r_restrictions):
            continue
        applies = {item.text for item in node.findall("re_restr")}
        applies = (applies & valid_writings) if applies else valid_writings
        kana_only = node.find("re_nokanji") is not None
        if k_restrictions and (kana_only or not applies):
            continue
        if r_restrictions and not kana_only:
            usable_writings.update(applies)
        readings.append((form, node))
    if r_restrictions:
        writings = [(form, node) for form, node in writings if form in usable_writings]
    return writings, readings


def written_target(variants, flag):
    candidates = {form for form, node in variants if node.find(flag) is None}
    favored = {form for form, node in variants if form in candidates and has_priority(node)}
    strong = {form for form, node in variants if form in favored and
              any(mark.endswith("1") for mark in form_priority(node) & PRIORITY)}
    for group in (strong, favored, candidates):
        if group:
            return next(iter(group)) if len(group) == 1 else None
    return None


def observe(seen, key, sense):
    if key in seen and seen[key] != sense:
        seen[key] = 0
    else:
        seen[key] = sense


def collect(source):
    english, japanese = {}, {}
    covered_en, covered_ja = set(), set()
    words = {}
    counts = Counter()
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
            number = int(entry.findtext("ent_seq"))
            inherited_pos = set()
            counts["entries"] += 1
            for order, sense in enumerate(entry.findall("sense"), 1):
                inherited_pos = {node.text for node in sense.findall("pos")} or inherited_pos
                if not inherited_pos & NOUN_POS:
                    continue
                if not (0 < number < (1 << 24) and order < 256):
                    raise ValueError("JMdict sense ID exceeds projection representation")
                sense_id = (number << 8) | order
                counts["noun_senses_examined"] += 1
                writings, readings = variants(entry, sense)
                glosses = [g for g in sense.findall("gloss") if g.get(XML_LANG, "eng") == "eng"]
                sources_en = {key for gloss in glosses if (key := english_key(gloss.text))}
                sources_ja = {form for form, _ in writings + readings}
                for key in sources_en:
                    observe(english, key, sense_id)
                for key in sources_ja:
                    observe(japanese, key, sense_id)
                if not any(has_priority(node) for _, node in writings + readings):
                    continue
                covered_en.update(sources_en)
                covered_ja.update(sources_ja)
                use = {node.text for node in sense.findall("misc")}
                if COMMON_NOUN not in inherited_pos or "proper noun" in inherited_pos or \
                   use - {KANA_USAGE} or \
                   sense.find("dial") is not None or sense.find("field") is not None:
                    continue
                plain_glosses = {g.text for g in glosses if not g.get("g_type")}
                if len(plain_glosses) != 1:
                    continue
                gloss = next(iter(plain_glosses))
                en = english_key(gloss)
                ja = written_target(readings, "re_inf") if KANA_USAGE in use or not writings \
                    else written_target(writings, "ke_inf")
                if en and gloss == en and ja:
                    words[sense_id] = (en, ja)
            root.clear()
    return edition, english, japanese, covered_en, covered_ja, words, counts


def wordnet_nouns(source):
    nouns = {}
    unique_offsets = {}
    with tarfile.open(source, "r:gz") as archive:
        entry = archive.getmember("dict/index.noun")
        if not entry.isfile() or entry.size > 6_000_000:
            raise ValueError("unexpected WordNet noun index")
        with archive.extractfile(entry) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                lemma, pos, senses, *fields = line.decode("ascii").split()
                if pos != "n":
                    raise ValueError("unexpected POS in WordNet noun index")
                nouns[lemma.replace("_", " ")] = int(senses)
                if senses == "1":
                    unique_offsets.setdefault(fields[-1], []).append(lemma)
        data = archive.getmember("dict/data.noun")
        if not data.isfile() or data.size > 20_000_000:
            raise ValueError("unexpected WordNet noun data")
        with archive.extractfile(data) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                terms = line.decode("ascii").partition(" | ")[0].split()
                linked = unique_offsets.pop(terms[0], ())
                if linked:
                    end = 4 + int(terms[3], 16) * 2
                    original = set(terms[4:end:2])
                    for word in linked:
                        if word not in original:
                            nouns.pop(word.replace("_", " "))
    if unique_offsets:
        raise ValueError("WordNet noun index references a missing synset")
    if not nouns:
        raise ValueError("WordNet noun index is empty")
    return nouns


class StringPool:
    def __init__(self):
        self.blocks = [[]]
        self.offsets = {}
        self.used = 0

    def offset(self, label):
        if label not in self.offsets:
            n = len(label.encode()) + 1
            if self.used + n > BLOCK:
                self.blocks.append([])
                self.used = 0
            self.offsets[label] = (len(self.blocks) - 1) * BLOCK + self.used
            self.blocks[-1].append(label)
            self.used += n
        return self.offsets[label]


def project(english, japanese, covered_en, covered_ja, words, counts, noun_index):
    pool = StringPool()
    senses = []
    ids = {}
    for sense_id, (en, ja) in sorted(words.items()):
        if english[en] == japanese[ja] == sense_id and noun_index.get(en) == 1:
            senses.append((pool.offset(en), pool.offset(ja), sense_id))
            ids[sense_id] = len(senses)
    counts["bidirectional_senses"] = len(senses)

    def index(direction, seen, covered):
        rows = []
        for key in sorted(covered, key=lambda label: label.encode()):
            sense = 0 if direction == "en" and noun_index.get(key, 0) > 1 else seen[key]
            admits = sense in ids and (direction == "ja" or key == words[sense][0])
            state = "ambiguous" if not sense else "unique" if admits else "not_projected"
            counts[direction + "_" + state] += 1
            rows.append((pool.offset(key), ids[sense] if admits else 0xffffffff if sense else 0))
        return rows

    return pool, senses, index("en", english, covered_en), index("ja", japanese, covered_ja)


def checked_digest(path, expected):
    if path.stat().st_size > 25_000_000:
        raise ValueError(f"compressed dictionary exceeds the projection input limit: {path.name}")
    digest = sha256(path.read_bytes()).hexdigest()
    if digest != expected.lower():
        raise ValueError(f"compressed dictionary does not match the expected SHA-256: {path.name}")
    return digest


def emit_rows(out, type_id, name, records):
    out.write(f"static const {type_id} {name}[] = {{\n")
    for start in range(0, len(records), 8):
        out.write("    " + ",".join("{" + ",".join(f"{n}u" for n in rec) + "}"
                                    for rec in records[start:start + 8]) + ",\n")
    out.write("};\n")


def emit(path, version, pool, senses, english, japanese):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated JMdict data, CC BY-SA 4.0. See README.md. */\n")
        out.write(f"#define MD_LEXICON_EDITION \"{version}\"\n")
        out.write(f"#define MD_LEXICON_BLOCK {BLOCK}u\n#define MD_LEXICON_MAX_KEY {KEY_BYTES}u\n")
        out.write("static const char *const md_lexicon_strings[] = {\n")
        for block in pool.blocks:
            for start in range(0, len(block), 8):
                literals = [json.dumps(t, ensure_ascii=False)[:-1].replace("?", "\\?") + '\\000"'
                            for t in block[start:start + 8]]
                out.write("    " + " ".join(literals) + "\n")
            out.write("    ,\n")
        out.write("};\n")
        emit_rows(out, "MdLexiconSense", "md_lexicon_senses", senses)
        emit_rows(out, "MdLexiconIndex", "md_lexicon_en", english)
        emit_rows(out, "MdLexiconIndex", "md_lexicon_ja", japanese)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--wordnet-sha256", required=True)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()
    digest = checked_digest(args.source, args.sha256)
    wn_digest = checked_digest(args.wordnet, args.wordnet_sha256)
    nouns = wordnet_nouns(args.wordnet)
    edition, english, japanese, covered_en, covered_ja, words, counts = collect(args.source)
    pool, senses, en_index, ja_index = project(english, japanese, covered_en, covered_ja,
                                               words, counts, nouns)
    if not all((senses, en_index, ja_index)):
        raise ValueError("projection is empty")
    identity = sha256(f"noun-p1\n{digest}\n{wn_digest}\n".encode())
    identity.update(json.dumps([pool.blocks, senses, en_index, ja_index],
                               separators=(",", ":"), ensure_ascii=False).encode())
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/noun-p1"
    data = args.output / "lexicon.inc"
    emit(data, version, pool, senses, en_index, ja_index)
    manifest = {"projection": version, "source": SOURCE, "xml_version": "1.10",
                "compressed_sha256": digest, "english_noun_validation": {
                    "source": WORDNET, "version": "3.0", "compressed_sha256": wn_digest,
                    "index_entries": len(nouns)
                }, "index_sha256": sha256(data.read_bytes()).hexdigest(),
                "index_bytes": data.stat().st_size, "coverage": dict(sorted(counts.items()))}
    (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n",
                                               encoding="utf-8", newline="\n")
    print(json.dumps(manifest))


if __name__ == "__main__":
    main()
