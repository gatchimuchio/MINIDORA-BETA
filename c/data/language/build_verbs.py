"""Build the context-filtered verb projections used by the C17 language core."""

from collections import defaultdict
from hashlib import sha256
from itertools import product
from pathlib import Path
import argparse
import csv
import gzip
import json
import re
import tarfile
import xml.etree.ElementTree as ET

from build_lexicon import (
    SOURCE, XML_LANG, checked_digest, has_priority, variants,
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
ENGLISH_PREDICATE = re.compile(r"[A-Za-z]+(?: [A-Za-z]+)*\Z")
ENGLISH_VERB_FORM_CAPACITY = 128
GRAMMAR_WORDS = {"be", "am", "is", "are", "was", "were", "do", "does", "did",
                 "have", "has", "had"}
WORDNET_SOURCE = "https://wordnetcode.princeton.edu/3.0/WordNet-3.0.tar.gz"

ROLE_TYPES = {
    "somebody": ("MD_SEM_PERSON | MD_SEM_ANIMAL", (1 << 0) | (1 << 1)),
    "something": ("MD_SEM_ANIMAL | MD_SEM_ARTIFACT | MD_SEM_LOCATION | MD_SEM_SUBSTANCE | "
                   "MD_SEM_ABSTRACT | MD_SEM_ORGANIZATION | MD_SEM_FOOD | MD_SEM_EVENT | "
                   "MD_SEM_BODY | MD_SEM_PLANT",
                   (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 7) |
                   (1 << 8) | (1 << 9) | (1 << 10) | (1 << 11)),
}


def regular_past(word):
    head, separator, tail = word.partition(" ")
    if head.endswith("e"):
        past = head + "d"
    elif len(head) > 2 and head.endswith("y") and head[-2] not in "aeiou":
        past = head[:-1] + "ied"
    elif head.endswith("c"):
        return None
    elif len(head) > 2 and head[-1] not in "aeiouwxy" and head[-2] in "aeiou" and head[-3] not in "aeiou":
        return None
    else:
        past = head + "ed"
    return check_english_verb_form(past + (separator + tail if separator else ""))


def regular_third_person(word):
    head, separator, tail = word.partition(" ")
    if head.endswith("y") and len(head) > 1 and head[-2] not in "aeiou":
        present = head[:-1] + "ies"
    elif head.endswith("z") and not head.endswith("zz"):
        present = head + "zes"
    elif head.endswith(("s", "x", "z", "o", "ch", "sh")):
        present = head + "es"
    else:
        present = head + "s"
    return present + (separator + tail if separator else "")


def check_english_verb_form(word):
    if len(word) + 4 >= ENGLISH_VERB_FORM_CAPACITY:
        raise ValueError("English verb form exceeds the fixed C parser buffer")
    return word


def unambiguous_irregular_past(word, forms):
    # WordNet records surface-to-lemma links without tense labels. Remove the
    # productive present/progressive forms and the common -en participle form;
    # use an irregular surface only when one past-like candidate remains.
    head, separator, tail = word.partition(" ")
    third_person = regular_third_person(head)
    candidates = set()
    for form in set(forms.get(word, ())) | set(forms.get(head, ())):
        form_head, form_separator, form_tail = form.partition(" ")
        if form_separator and (not separator or form_tail != tail):
            continue
        if form_head == head or form_head == third_person or form_head.endswith(("ing", "en")):
            continue
        candidates.add(form_head)
    if len(candidates) == 1:
        return check_english_verb_form(next(iter(candidates)) +
                                       (separator + tail if separator else ""))
    return None


def past_form(word, irregular, inflections):
    head = word.partition(" ")[0]
    if word in irregular or head in irregular:
        return unambiguous_irregular_past(word, inflections)
    return regular_past(word)


def curated_forms(language_source, frame_source):
    source = language_source.read_text(encoding="utf-8")
    frames = frame_source.read_text(encoding="utf-8")
    english, japanese, contextual_japanese_pairs, curated_phrases = set(), set(), set(), set()
    pairs, translations = set(), set()
    for match in re.finditer(
            r'LEGACY_VERB\("([^"\\]+)"\s*,\s*"([^"\\]*)"\s*,\s*"([^"\\]+)"\s*,\s*(V_[A-Z_]+)',
            source):
        english.add(match.group(1).lower())
        japanese.add(match.group(3))
        translations.add((match.group(1).lower(),match.group(3),match.group(4)))
        if match.group(2):
            pairs.add((match.group(1).lower(), match.group(2).lower()))
    block = re.search(r"static const Verb contextual_verbs\[\]\s*=\s*\{(.*?)\n\};", frames, re.S)
    if not block:
        raise ValueError("contextual verb frame table was not found")
    parts_block = re.search(r"static const PredicateParts predicate_parts\[\]\s*=\s*\{(.*?)\n\};", source, re.S)
    if not parts_block:
        raise ValueError("predicate part table was not found")
    predicate_parts = {}
    for line in parts_block.group(1).splitlines():
        match = re.match(r"\s*\[(PARTS_[A-Z_]+)\]\s*=\s*\{\{([^}]*)\},\{([^}]*)\}", line)
        if match:
            before = re.findall(r'"([^"\\]+)"', match.group(2))
            after = re.findall(r'"([^"\\]+)"', match.group(3))
            predicate_parts[match.group(1)] = before + after
    for line in block.group(1).splitlines():
        match = re.match(
            r'\s*\{"([^"\\]+)"\s*,\s*"([^"\\]*)"\s*,\s*"([^"\\]+)"\s*,\s*(V_[A-Z_]+)',
            line)
        if not match:
            continue
        translations.add((match.group(1).lower(),match.group(3),match.group(4)))
        parts_match = re.search(r"VERB_PARTS\((PARTS_[A-Z_]+)\)", line)
        if parts_match and parts_match.group(1) in predicate_parts:
            phrase = " ".join([match.group(1).lower(), *predicate_parts[parts_match.group(1)]])
            if " " in phrase:
                curated_phrases.add(phrase)
        flags = line.split("}", 1)[0]
        if "VB_JAPANESE_ONLY" not in flags:
            english.add(match.group(1).lower())
        if "VB_ENGLISH_ONLY" not in flags:
            japanese.add(match.group(3))
            contextual_japanese_pairs.add((match.group(1).lower(), match.group(3)))
        if match.group(2):
            pairs.add((match.group(1).lower(), match.group(2).lower()))
    for match in re.finditer(r"static const Verb \w+\s*=\s*\{([^}]+)\}", source, re.S):
        body = match.group(1)
        english_match = re.search(r'\.en\s*=\s*"([^"\\]+)"', body)
        past_match = re.search(r'\.past\s*=\s*"([^"\\]+)"', body)
        japanese_match = re.search(r'\.ja\s*=\s*"([^"\\]+)"', body)
        conjugation_match = re.search(r'\.conjugation\s*=\s*(V_[A-Z_]+)', body)
        if english_match:
            english.add(english_match.group(1).lower())
            if past_match and past_match.group(1):
                pairs.add((english_match.group(1).lower(), past_match.group(1).lower()))
            if japanese_match:
                japanese.add(japanese_match.group(1))
                if conjugation_match:
                    translations.add((english_match.group(1).lower(),japanese_match.group(1),
                                      conjugation_match.group(1)))
    return english, japanese, pairs, contextual_japanese_pairs, curated_phrases, translations


def english_verb_form_index(source, expected_sha, supported_pairs):
    source_sha = checked_digest(source, expected_sha)
    forms = defaultdict(lambda: {
        "third_person": set(), "past_simple": set(),
        "progressive": set(), "participle": set(),
    })
    supported_heads = defaultdict(list)
    for base, past in supported_pairs:
        base_head, _, base_tail = base.partition(" ")
        past_head, _, past_tail = past.partition(" ")
        if base_tail == past_tail:
            supported_heads[(base_head, past_head)].append((base, past, base_tail))

    def variants(value):
        return {part.strip().lower() for part in value.split("/")
                if ENGLISH_WORD.fullmatch(part.strip().lower())}

    with source.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        required = {"verb", "third_person", "past_simple", "past_participle", "ing_form"}
        if not required.issubset(reader.fieldnames or ()):
            raise ValueError("English verb forms source has an unexpected header")
        for row in reader:
            base = row["verb"].strip().lower()
            if not ENGLISH_WORD.fullmatch(base):
                continue
            third_persons = variants(row["third_person"] or "")
            progressives = variants(row["ing_form"] or "")
            past_forms = variants(row["past_simple"] or "")
            participles = variants(row["past_participle"] or "")
            if not third_persons or not progressives or not past_forms or not participles:
                continue
            for past in past_forms:
                for full_base, full_past, tail in supported_heads.get((base, past), ()):
                    suffix = " " + tail if tail else ""
                    target = forms[(full_base, full_past)]
                    for field, values in (
                        ("third_person", third_persons), ("past_simple", past_forms),
                        ("progressive", progressives), ("participle", participles),
                    ):
                        target[field].update(check_english_verb_form(value + suffix) for value in values)
    return source_sha, forms


def emit_verb_inflections(path, forms):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from the pinned EnglishCue verb-form dataset; see README.md. */\n")
        for (base, past), values in sorted(forms.items()):
            fields = [sorted(values[name]) or [None] for name in
                      ("third_person", "past_simple", "progressive", "participle")]
            for third_person, past_simple, progressive, participle in product(*fields):
                form = lambda value: "NULL" if value is None else f'"{value}"'
                out.write(f'    {{"{base}","{past}",{form(third_person)},'
                          f'{form(past_simple)},{form(progressive)},{form(participle)}}},\n')


def wordnet_verbs(wordnet_source):
    verbs, synsets, irregular, inflections = set(), {}, set(), defaultdict(set)
    with tarfile.open(wordnet_source, "r:gz") as archive:
        index = archive.getmember("WordNet-3.0/dict/index.verb")
        exceptions = archive.getmember("WordNet-3.0/dict/verb.exc")
        frames_file = archive.getmember("WordNet-3.0/dict/frames.vrb")
        data = archive.getmember("WordNet-3.0/dict/data.verb")
        if (not index.isfile() or index.size > 15_000_000 or
                not exceptions.isfile() or exceptions.size > 250_000 or
                not frames_file.isfile() or frames_file.size > 250_000 or
                not data.isfile() or data.size > 15_000_000):
            raise ValueError("unexpected WordNet verb files")
        with archive.extractfile(index) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                fields = line.decode("ascii").split()
                if len(fields) < 6 or fields[1] != "v":
                    raise ValueError("malformed WordNet verb index")
                count, pointers = int(fields[2]), int(fields[3])
                first = 4 + pointers + 2
                offsets = fields[first:first + count]
                if len(offsets) != count:
                    raise ValueError("truncated WordNet verb index")
                lemma = fields[0].replace("_", " ")
                verbs.add(lemma)
                synsets[lemma] = offsets
        with archive.extractfile(exceptions) as stream:
            for line in stream:
                parts = line.decode("ascii").split()
                if len(parts) > 1:
                    form = parts[0].replace("_", " ")
                    for lemma in parts[1:]:
                        lemma = lemma.replace("_", " ")
                        irregular.add(lemma)
                        inflections[lemma].add(form)
        frame_text = {}
        with archive.extractfile(frames_file) as stream:
            for line in stream:
                match = re.match(rb"\s*(\d+)\s+(.*)", line)
                if match:
                    frame_text[int(match.group(1))] = match.group(2).decode("ascii").strip()
        synset_words = {}
        with archive.extractfile(data) as stream:
            for line in stream:
                if line.startswith(b" "):
                    continue
                fields = line.split(b"|", 1)[0].split()
                offset = fields[0].decode("ascii")
                word_count = int(fields[3], 16)
                position = 4
                words = []
                for _ in range(word_count):
                    words.append(fields[position].decode("ascii").replace("_", " "))
                    position += 2
                pointer_count = int(fields[position])
                position += 1 + 4 * pointer_count
                frame_count = int(fields[position])
                position += 1
                word_frames = [set() for _ in words]
                for _ in range(frame_count):
                    if position + 2 >= len(fields) or fields[position] != b"+":
                        raise ValueError("malformed WordNet verb frame data")
                    frame_id = int(fields[position + 1])
                    word_number = int(fields[position + 2], 16)
                    if frame_id not in frame_text or word_number > len(words):
                        raise ValueError("WordNet verb frame reference is invalid")
                    targets = range(len(words)) if word_number == 0 else (word_number - 1,)
                    for target in targets:
                        word_frames[target].add(frame_id)
                    position += 3
                synset_words[offset] = (words, word_frames)
    if not verbs or not frame_text:
        raise ValueError("WordNet verb resources are empty")
    profiles, sense_profiles, synset_lemmas = {}, {}, {}
    for offset, (words, _) in synset_words.items():
        synset_lemmas[offset] = {word.lower() for word in words}
    for lemma, offsets in synsets.items():
        senses, by_offset = [], {}
        for offset in offsets:
            words, word_frames = synset_words[offset]
            frames = set()
            for index, word in enumerate(words):
                if word == lemma:
                    frames.update(word_frames[index])
            senses.append({frame_text[frame] for frame in frames})
            by_offset[offset] = senses[-1]
        profiles[lemma] = senses
        sense_profiles[lemma] = by_offset
    return verbs, irregular, inflections, profiles, sense_profiles, synset_lemmas


def verb_argument_profile(senses):
    if not senses or any(not frames for frames in senses):
        return False, False, False, "0", "0"

    def parts(frame):
        match = re.search(r"----s\s*(.*)$", frame, re.IGNORECASE)
        if not match:
            return None, ""
        subject = frame[:match.start()].strip().lower()
        return subject if subject in ROLE_TYPES else None, match.group(1).strip().lower()

    def type_profile(slot):
        classes = set()
        for frames in senses:
            for frame in frames:
                subject, complement_text = parts(frame)
                if slot == "subject":
                    if subject is None:
                        return "0"
                    classes.add(subject)
                    continue
                double_object = re.match(r"^somebody\s+something(?:\s|$)", complement_text)
                direct_object = re.match(r"^(somebody|something)(?:\s|$)", complement_text)
                if double_object:
                    classes.add("something")
                elif direct_object:
                    classes.add(direct_object.group(1))
        if len(classes) != 1:
            return "0"
        return ROLE_TYPES[next(iter(classes))][0]

    linked_roles = set()
    has_double_object = False
    for frames in senses:
        for frame in frames:
            complement_text = parts(frame)[1]
            double = re.match(r"^somebody\s+something(?:\s|$)", complement_text)
            to_person = re.search(r"\bto\s+somebody(?:\s|$)", complement_text)
            if double:
                linked_roles.add("recipient")
                has_double_object = True
            elif to_person:
                before_recipient = complement_text[:to_person.start()].strip()
                linked_roles.add("recipient" if before_recipient else "interlocutor")

    recipient = linked_roles == {"recipient"}
    interlocutor = linked_roles == {"interlocutor"}
    double_object = recipient and has_double_object
    return recipient, interlocutor, double_object, type_profile("subject"), type_profile("object")


def contextual_verb_argument_profile(senses):
    if not senses or any(not frames for frames in senses):
        return False, False, False, "0", "0"

    _, _, _, subject_types, object_types = verb_argument_profile(senses)
    linked_by_sense = []
    double_by_sense = []
    for frames in senses:
        linked_roles = set()
        has_double_object = False
        for frame in frames:
            match = re.search(r"----s\s*(.*)$", frame, re.IGNORECASE)
            complement = match.group(1).strip().lower() if match else ""
            double = re.match(r"^somebody\s+something(?:\s|$)", complement)
            to_person = re.search(r"\bto\s+somebody(?:\s|$)", complement)
            if double:
                linked_roles.add("recipient")
                has_double_object = True
            elif to_person:
                before_recipient = complement[:to_person.start()].strip()
                linked_roles.add("recipient" if before_recipient else "interlocutor")
        linked_by_sense.append(linked_roles)
        double_by_sense.append(has_double_object)

    recipient = all(roles == {"recipient"} for roles in linked_by_sense)
    interlocutor = all(roles == {"interlocutor"} for roles in linked_by_sense)
    double_object = recipient and all(double_by_sense)
    return recipient, interlocutor, double_object, subject_types, object_types


def mapped_contextual_verb_profile(english, key, sense_glosses, sense_profiles, synset_lemmas):
    contexts = sense_glosses.get(key, ())
    if not contexts:
        return None
    known = sense_profiles.get(english, {})
    offsets = set()
    for glosses in contexts:
        siblings = glosses-{english}
        if siblings:
            matches = {offset for offset in known
                       if siblings & synset_lemmas.get(offset,set())}
        elif len(known) == 1:
            matches = set(known)
        else:
            matches = set()
        if not matches:
            return None
        offsets.update(matches)
    frames = [known[offset] for offset in sorted(offsets)]
    if not frames or any(not frame_set for frame_set in frames):
        return None
    return contextual_verb_argument_profile(frames)


def apply_argument_profiles(rows, profiles, candidate_profiles=None):
    projected = {}
    for (english, japanese, conjugation, flags), (past, roles) in rows.items():
        selected = candidate_profiles.get((english,japanese,conjugation)) if candidate_profiles else None
        recipient, interlocutor, double_object, subject_types, object_types = (
            selected if selected is not None else verb_argument_profile(profiles.get(english, [])))
        role_set = [] if roles == "0" else roles.split(" | ")
        if recipient:
            for role in ("ARG_DIRECT", "ARG_RECIPIENT"):
                if role not in role_set:
                    role_set.append(role)
            link = '"to"'
            link_types = "MD_SEM_PERSON | MD_SEM_ORGANIZATION"
        else:
            link, link_types = "NULL", "0"
            double_object = False
        if interlocutor:
            role_set.append("ARG_INTERLOCUTOR")
        roles = " | ".join(role_set) if role_set else "0"
        projected[(english, japanese, conjugation, flags)] = (
            past, roles, link, subject_types, object_types, link_types, double_object)
    return projected


def contextual_japanese_candidates(pairs, by_japanese, profiles, irregular, inflections,
                                   existing_pairs):
    grouped = defaultdict(list)
    for key, transitive in pairs.items():
        grouped[key[1]].append((key, transitive))

    rows = {}
    groups = 0
    for japanese, candidates in sorted(grouped.items()):
        if len(by_japanese[japanese]) < 2 or any(
                (key[0], japanese) in existing_pairs for key, _ in candidates):
            continue
        projected = []
        for key, transitive in candidates:
            english, _, conjugation = key
            profile = verb_argument_profile(profiles.get(english, []))
            if not any(profile[:2]) and profile[3:] == ("0", "0"):
                break
            past = past_form(english,irregular,inflections)
            if not past:
                break
            projected.append((key, transitive, profile, past))
        if len(projected) != len(candidates) or len({item[2] for item in projected}) < 2:
            continue
        groups += 1
        for key, transitive, _, past in projected:
            english, japanese, conjugation = key
            flags = "VB_JAPANESE_ONLY"
            roles = "ARG_DIRECT" if transitive else "0"
            rows[(english, japanese, conjugation, flags)] = (past, roles)
    return apply_argument_profiles(rows, profiles), groups


def contextual_english_candidates(pairs, by_english, sense_glosses, sense_profiles,
                                  synset_lemmas, irregular, inflections, curated_english,
                                  curated_pairs):
    rows = {}
    candidate_profiles = {}
    groups = 0
    for english, candidates in sorted(by_english.items()):
        if len(candidates) < 2 or english in curated_english or any(
                (english,japanese) in curated_pairs for japanese,_ in candidates):
            continue
        projected = []
        for japanese, conjugation in sorted(candidates):
            key = (english,japanese,conjugation)
            contexts = sense_glosses.get(key,())
            offsets = set()
            complete = bool(contexts)
            known = sense_profiles.get(english,{})
            for glosses in contexts:
                siblings = glosses-{english}
                if siblings:
                    matches = {offset for offset in known
                               if siblings & synset_lemmas.get(offset,set())}
                elif len(known) == 1:
                    matches = set(known)
                else:
                    matches = set()
                if not matches:
                    complete = False
                    break
                offsets.update(matches)
            frames = [known[offset] for offset in sorted(offsets)] if complete else []
            if any(not frame_set for frame_set in frames):
                frames = []
            profile = verb_argument_profile(frames)
            if not frames or not (any(profile[:3]) or profile[3:] != ('0','0')):
                break
            past = past_form(english,irregular,inflections)
            if not past:
                break
            projected.append((key,pairs[key],profile,past))
        if len(projected) != len(candidates) or len({item[2] for item in projected}) < 2:
            continue
        groups += 1
        for key,transitive,profile,past in projected:
            english,japanese,conjugation = key
            roles = 'ARG_DIRECT' if transitive else '0'
            rows[(english,japanese,conjugation,'VB_ENGLISH_ONLY')] = (past,roles)
            candidate_profiles[key] = profile
    return apply_argument_profiles(rows,{},candidate_profiles),groups


def curated_role_profiles(curated_verbs, profiles):
    projected = []
    for english in sorted(curated_verbs):
        recipient, interlocutor, double_object, subject, object_ = verb_argument_profile(
            profiles.get(english, []))
        roles = []
        if recipient:
            roles.append("ARG_RECIPIENT")
        if interlocutor:
            roles.append("ARG_INTERLOCUTOR")
        roles = " | ".join(roles) if roles else "0"
        link = '"to"' if recipient else "NULL"
        link_types = "MD_SEM_PERSON | MD_SEM_ORGANIZATION" if recipient else "0"
        if roles != "0" or subject != "0" or object_ != "0":
            projected.append((english, link, roles, subject, object_, link_types, double_object))
    return projected


def collect(source, english_verbs, irregular, inflections, curated_en, curated_ja,
            curated_phrases):
    pairs = defaultdict(int)
    sense_glosses = defaultdict(set)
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
                verb_glosses = set()
                for gloss in glosses:
                    gloss = " ".join((gloss or "").split())
                    if gloss and gloss.startswith("to "):
                        gloss = gloss[3:]
                    if not gloss or not ENGLISH_PREDICATE.fullmatch(gloss):
                        continue
                    english = gloss.lower()
                    check_english_verb_form(english)
                    if (english.partition(" ")[0] in GRAMMAR_WORDS or english in curated_phrases or
                            english not in english_verbs):
                        continue
                    verb_glosses.add(english)
                gloss_context = frozenset(verb_glosses)
                for english in verb_glosses:
                    key = (english,japanese,conjugation)
                    sense_glosses[key].add(gloss_context)
                    role = 1 if "transitive verb" in inherited_pos else 0
                    pairs[key] |= role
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
        past = past_form(english,irregular,inflections)
        if not past:
            continue
        flags = "VB_ENGLISH_ONLY" if japanese not in japanese_unique or japanese in curated_ja else "0"
        roles = "ARG_DIRECT" if pairs[(english, japanese, conjugation)] else "0"
        rows[(english, japanese, conjugation, flags)] = (past, roles)
    for japanese, (english, conjugation) in japanese_unique.items():
        if japanese in curated_ja or english in curated_en:
            continue
        past = past_form(english,irregular,inflections)
        if not past:
            continue
        flags = "VB_JAPANESE_ONLY" if english not in english_unique or english in curated_en else "0"
        roles = "ARG_DIRECT" if pairs[(english, japanese, conjugation)] else "0"
        rows[(english, japanese, conjugation, flags)] = (past, roles)
    return edition, pairs, by_english, by_japanese, rows, counters, sense_glosses


def emit(path, version, rows):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from pinned JMdict NG and WordNet 3.0; see README.md. */\n")
        for (english, japanese, conjugation, flags), values in sorted(rows.items()):
            past, roles, link, subject_types, object_types, link_types, double_object = values
            out.write(f'    {{"{english}","{past}","{japanese}",{conjugation},{roles},{link},0,{subject_types},{object_types},{link_types},NULL,{str(double_object).lower()},{flags},true}},\n')
        out.write(f'/* {version} */\n')


def emit_role_profiles(path, version, rows):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from pinned WordNet 3.0; see README.md. */\n")
        for english, link, roles, subject, object_, link_types, double_object in rows:
            out.write(f'    {{"{english}",{link},{roles},{subject},{object_},{link_types},{str(double_object).lower()}}},\n')
        out.write(f'/* {version} */\n')


def emit_contextual_role_profiles(path, version, rows):
    with path.open("w", encoding="utf-8", newline="\n") as out:
        out.write("/* Generated from pinned JMdict NG and WordNet 3.0; see README.md. */\n")
        for english, japanese, conjugation, link, roles, subject, object_, link_types, double_object in rows:
            japanese_value = "NULL" if japanese is None else f'"{japanese}"'
            out.write(f'    {{"{english}",{japanese_value},{conjugation},{link},{roles},{subject},{object_},{link_types},{str(double_object).lower()}}},\n')
        out.write(f'/* {version} */\n')


def contextual_role_profiles(supported_pairs, candidate_profiles, profiles):
    rows = []
    fallback_profiles = {}
    english_keys = {english for english, _, _ in supported_pairs}
    for english in sorted(english_keys):
        profile = contextual_verb_argument_profile(profiles.get(english, []))
        fallback_profiles[english] = profile
        recipient, interlocutor, double_object, subject, object_ = profile
        if recipient or interlocutor or subject != "0" or object_ != "0":
            roles = []
            if recipient:
                roles.append("ARG_RECIPIENT")
            if interlocutor:
                roles.append("ARG_INTERLOCUTOR")
            rows.append((english,None,"0",'"to"' if recipient else "NULL",
                         " | ".join(roles) if roles else "0",subject,object_,
                         "MD_SEM_PERSON | MD_SEM_ORGANIZATION" if recipient else "0",
                         double_object))
    for english, japanese, conjugation in sorted(supported_pairs):
        profile = candidate_profiles.get((english,japanese,conjugation))
        if profile is None or profile == fallback_profiles.get(english):
            continue
        recipient, interlocutor, double_object, subject, object_ = profile
        roles = []
        if recipient:
            roles.append("ARG_RECIPIENT")
        if interlocutor:
            roles.append("ARG_INTERLOCUTOR")
        rows.append((english,japanese,conjugation,'"to"' if recipient else "NULL",
                     " | ".join(roles) if roles else "0",subject,object_,
                     "MD_SEM_PERSON | MD_SEM_ORGANIZATION" if recipient else "0",
                     double_object))
    rows.sort(key=lambda row:(row[0],row[1] is not None,row[1] or "",row[2]))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--wordnet", required=True, type=Path)
    parser.add_argument("--wordnet-sha256", required=True)
    parser.add_argument("--english-forms", required=True, type=Path)
    parser.add_argument("--english-forms-sha256", required=True)
    parser.add_argument("--language-source", type=Path, default=Path(__file__).parents[2] / "src/core/language.c")
    parser.add_argument("--frame-source", type=Path, default=Path(__file__).parents[2] / "src/core/verb_frames.inc")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()
    source_sha = checked_digest(args.source, args.sha256)
    wordnet_sha = checked_digest(args.wordnet, args.wordnet_sha256)
    curated_en, curated_ja, curated_pairs, contextual_japanese_pairs, curated_phrases, curated_translations = curated_forms(
        args.language_source, args.frame_source)
    english_verbs, irregular, inflections, profiles, sense_profiles, synset_lemmas = wordnet_verbs(args.wordnet)
    edition, pairs, by_english, by_japanese, rows, counters, sense_glosses = collect(
        args.source, english_verbs, irregular, inflections, curated_en, curated_ja, curated_phrases)
    rows = apply_argument_profiles(rows, profiles)
    japanese_candidates, japanese_candidate_groups = contextual_japanese_candidates(
        pairs, by_japanese, profiles, irregular, inflections, contextual_japanese_pairs)
    english_candidates, english_candidate_groups = contextual_english_candidates(
        pairs, by_english, sense_glosses, sense_profiles, synset_lemmas,
        irregular, inflections, curated_en, contextual_japanese_pairs)
    role_profiles = curated_role_profiles(curated_en, profiles)
    supported_pairs = curated_pairs | {(key[0], values[0]) for key, values in rows.items()}
    supported_pairs |= {(key[0], values[0]) for key, values in japanese_candidates.items()}
    supported_pairs |= {(key[0], values[0]) for key, values in english_candidates.items()}
    english_forms_sha, inflections = english_verb_form_index(
        args.english_forms, args.english_forms_sha256, supported_pairs)
    inflection_data = args.output / "verb-inflections.inc"
    emit_verb_inflections(inflection_data, inflections)
    identity = sha256(f"jmdict-verb-p11\n{source_sha}\n{wordnet_sha}\n{english_forms_sha}\n".encode())
    identity.update(json.dumps(sorted((key, value) for key, value in pairs.items()),
                               ensure_ascii=False, separators=(",", ":")).encode())
    identity.update(json.dumps(sorted((key,verb_argument_profile(value)) for key,value in profiles.items()),
                               separators=(",", ":")).encode())
    identity.update("\n".join(sorted(curated_en)).encode())
    identity.update("\n".join(sorted(curated_ja)).encode())
    identity.update("\n".join(sorted(curated_phrases)).encode())
    identity.update(json.dumps(role_profiles, separators=(",", ":")).encode())
    identity.update(json.dumps(sorted((key, value) for key, value in japanese_candidates.items()),
                               separators=(",", ":")).encode())
    identity.update(json.dumps(sorted((key, value) for key, value in english_candidates.items()),
                               separators=(",", ":")).encode())
    version = f"jmdict-b-ng/{edition}/{identity.hexdigest()}/verb-p11"
    data = args.output / "verbs.inc"
    emit(data, version, rows)
    role_data = args.output / "verb-role-profiles.inc"
    emit_role_profiles(role_data, version, role_profiles)
    contextual_data = args.output / "verb-ja-candidates.inc"
    emit(contextual_data, version, japanese_candidates)
    english_contextual_data = args.output / "verb-en-candidates.inc"
    emit(english_contextual_data, version, english_candidates)
    candidate_profiles = {}
    for key in sense_glosses:
        profile = mapped_contextual_verb_profile(
            key[0],key,sense_glosses,sense_profiles,synset_lemmas)
        if profile is not None:
            candidate_profiles[key] = profile
    supported_role_pairs = {
        (key[0],key[1],key[2]) for key in rows
    } | {
        (key[0],key[1],key[2]) for key in japanese_candidates
    } | {
        (key[0],key[1],key[2]) for key in english_candidates
    } | curated_translations
    contextual_profiles = contextual_role_profiles(supported_role_pairs,candidate_profiles,profiles)
    contextual_identity = sha256(
        f"jmdict-contextual-verb-role-p1\n{source_sha}\n{wordnet_sha}\n".encode())
    contextual_identity.update(json.dumps(contextual_profiles,ensure_ascii=False,
                                            separators=(",", ":")).encode())
    contextual_version = f"jmdict-b-ng/{edition}/{contextual_identity.hexdigest()}/verb-role-p1"
    contextual_role_data = args.output / "verb-contextual-role-profiles.inc"
    emit_contextual_role_profiles(contextual_role_data,contextual_version,contextual_profiles)
    repo = Path(__file__).parents[2].resolve()
    manifest = {
        "projection": version, "source": SOURCE, "xml_version": "1.10",
        "compressed_sha256": source_sha,
        "wordnet": {"source": WORDNET_SOURCE, "version": "3.0", "compressed_sha256": wordnet_sha,
                    "members": ["dict/index.verb", "dict/data.verb", "dict/frames.vrb", "dict/verb.exc"]},
        "english_verb_forms": {
            "source": "https://englishcue.app/datasets/english-verb-forms",
            "snapshot": "2026-12-08", "license": "CC BY 4.0",
            "attribution": "EnglishCue (2026). English verb forms dataset.",
            "sha256": english_forms_sha,
            "path": args.english_forms.resolve().relative_to(repo).as_posix(),
            "index_path": inflection_data.name,
            "index_sha256": sha256(inflection_data.read_bytes()).hexdigest(),
            "index_bytes": inflection_data.stat().st_size,
            "supported_pairs": len(supported_pairs),
            "matched_pairs": len(inflections),
            "index_rows": sum(
                len(values["third_person"]) * len(values["past_simple"]) *
                len(values["progressive"]) * len(values["participle"])
                for values in inflections.values()),
            "third_person_forms": sum(len(values["third_person"]) for values in inflections.values()),
            "past_simple_forms": sum(len(values["past_simple"]) for values in inflections.values()),
            "progressive_forms": sum(len(values["progressive"]) for values in inflections.values()),
            "participle_forms": sum(len(values["participle"]) for values in inflections.values()),
        },
        "curated_sources": [args.language_source.resolve().relative_to(repo).as_posix(),
                             args.frame_source.resolve().relative_to(repo).as_posix()],
        "counts": {"bilingual_pairs": len(pairs), "english_keys": len(by_english),
                   "japanese_keys": len(by_japanese), "rows": len(rows),
                   "recipient_frame_rows": sum(1 for value in rows.values() if value[2] != "NULL"),
                   "interlocutor_frame_rows": sum(1 for value in rows.values() if "ARG_INTERLOCUTOR" in value[1]),
                   "subject_role_rows": sum(1 for value in rows.values() if value[3] != "0"),
                   "object_role_rows": sum(1 for value in rows.values() if value[4] != "0"),
                   "double_object_rows": sum(1 for value in rows.values() if value[6]),
                   "irregular_past_rows": sum(1 for key in rows if key[0] in irregular),
                   "curated_role_profile_rows": len(role_profiles),
                    "contextual_japanese_candidate_rows": len(japanese_candidates),
                    "contextual_japanese_candidate_groups": japanese_candidate_groups,
                    "contextual_english_candidate_rows": len(english_candidates),
                    "contextual_english_candidate_groups": english_candidate_groups,
                   "curated_recipient_role_rows": sum(1 for _, _, roles, *_ in role_profiles if "ARG_RECIPIENT" in roles),
                   "curated_interlocutor_role_rows": sum(1 for _, _, roles, *_ in role_profiles if "ARG_INTERLOCUTOR" in roles),
                   "curated_subject_role_rows": sum(1 for _, _, _, subject, *_ in role_profiles if subject != "0"),
                   "curated_object_role_rows": sum(1 for _, _, _, _, object_, *_ in role_profiles if object_ != "0"),
                   "curated_double_object_rows": sum(1 for *_, double_object in role_profiles if double_object),
                   "english_curated": len(curated_en), "japanese_curated": len(curated_ja),
                   **dict(sorted(counters.items()))},
        "index_sha256": sha256(data.read_bytes()).hexdigest(), "index_bytes": data.stat().st_size,
        "argument_profile_index": {
            "path": role_data.name, "sha256": sha256(role_data.read_bytes()).hexdigest(),
            "bytes": role_data.stat().st_size,
        },
        "contextual_argument_profile_index": {
            "projection": contextual_version,
            "path": contextual_role_data.name,
            "sha256": sha256(contextual_role_data.read_bytes()).hexdigest(),
            "bytes": contextual_role_data.stat().st_size,
            "profiles": len(contextual_profiles),
            "candidate_profiles": sum(1 for row in contextual_profiles if row[1] is not None),
        },
        "contextual_japanese_candidates": {
            "path": contextual_data.name, "sha256": sha256(contextual_data.read_bytes()).hexdigest(),
            "bytes": contextual_data.stat().st_size,
        },
        "contextual_english_candidates": {
            "path": english_contextual_data.name,
            "sha256": sha256(english_contextual_data.read_bytes()).hexdigest(),
            "bytes": english_contextual_data.stat().st_size,
        },
    }
    (args.output / "verbs-manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                                       encoding="utf-8", newline="\n")
    print(json.dumps(manifest, ensure_ascii=False))


if __name__ == "__main__":
    main()
