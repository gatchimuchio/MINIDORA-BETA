#!/usr/bin/env python3
"""Build the C morphology candidate table from a licensed Hunspell dictionary.

The source dictionary and license are not benchmark data. No external AI
and no dictionary runtime are required. See ../LEXICAL-NOTICE.txt.
"""
import argparse
import hashlib
import pathlib
import re

parser = argparse.ArgumentParser()
parser.add_argument("dictionary", type=pathlib.Path)
parser.add_argument("output", type=pathlib.Path)
args = parser.parse_args()
raw = args.dictionary.read_bytes()
print("source SHA256:", hashlib.sha256(raw).hexdigest())
stems = {}
words = set()
for line in raw.decode("utf-8").splitlines()[1:]:
    stem, sep, flags = line.partition("/")
    if re.fullmatch("[a-z]+", stem):
        words.add(stem)
    if sep and re.fullmatch("[a-z]+", stem) and ("G" in flags or "D" in flags):
        stems[stem] = stems.get(stem, 0) | sum(1 << i for i, c in enumerate("DGSM") if c in flags)
entries = [f'{{"{stem}",{flags}}},' for stem, flags in sorted(stems.items())]
header = """/* Derived inflection candidate data from the local SCOWL/Hunspell en_US
 * dictionary. G/D/S suffix licenses are morphology evidence, NOT a
 * part-of-speech or fact oracle. See LEXICAL-NOTICE.txt. */
static const LexStem lex_stems[]={
"""
# Explicit doubled spelling is not guessed from consonant-vowel-consonant:
# both source spellings must occur in the independent dictionary.
doubled = sorted(s for s in words if re.search(r"[^aeiou][aeiou][bcdfghjklmnpqrstvz]$", s) and s+s[-1]+"ed" in words and s+s[-1]+"ing" in words)
extra = ["\""+s+"\"," for s in doubled]
args.output.write_text(header + "\n".join("".join(entries[i:i+8]) for i in range(0, len(entries), 8)) + "\n};\n/* Independently listed doubled past and progressive spellings. */\nstatic const char *const lex_doubled[]={\n"+"\n".join("".join(extra[i:i+10]) for i in range(0,len(extra),10))+"\n};\n", encoding="utf-8")
print(len(doubled), "explicit doubled stems")
print(len(entries), "candidate stems")
