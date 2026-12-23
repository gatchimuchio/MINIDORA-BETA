# SPDX-License-Identifier: Apache-2.0
"""Reproduce the static C Unicode tables; not part of the product runtime."""
import argparse
from pathlib import Path
import unicodedata as u

def flags(n):
    c = chr(n)
    t = u.category(c)
    return ((1 if t[0] == "L" else 0) | (2 if t[0] == "M" else 0)
            | (4 if t == "Nd" else 0) | (8 if t[0] == "N" else 0)
            | (16 if c.isupper() else 0) | (32 if c.islower() else 0)
            | (64 if t == "Lt" else 0) | (128 if c.isspace() else 0))

def case(name, method):
    rows = []
    for n in range(0x110000):
        c = chr(n)
        v = getattr(c, method)()
        if v != c:
            cs = list(map(ord, v))
            assert len(cs) <= 3
            rows.append("{0x%x,{%s},%d}" % (n, ",".join("0x%x" % x for x in cs + [0] * (3 - len(cs))), len(cs)))
    return "static const UcMap uc_%s[]={\n%s\n};\n" % (name, "\n".join(",".join(rows[i:i+6]) + "," for i in range(0, len(rows), 6)))

def generate():
    assert u.unidata_version == "15.0.0", f"Expected Unicode 15.0.0, got {u.unidata_version}"
    ranges = []
    a, f = 0, flags(0)
    for n in range(1, 0x110001):
        g = flags(n) if n < 0x110000 else -1
        if g != f:
            if f:
                ranges.append((a, n - 1, f))
            a, f = n, g
    lines = ["{0x%x,0x%x,%d}" % r for r in ranges]
    return ("""/* Generated Unicode scalar properties and default case mappings.
 * Source: Python Unicode Character Database 15.0.0 (unicodedata).
 * Derived Unicode data; see c-beta/UNICODE-NOTICE.txt.
 * No runtime Python, learned model, locale, or external dependency. */
static const UcRange uc_properties[]={
""" + "\n".join(",".join(lines[i:i+8]) + "," for i in range(0, len(lines), 8))
        + "\n};\n" + case("upper", "upper") + case("lower", "lower") + case("fold", "casefold"))

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--check", action="store_true")
    p.add_argument("--out", type=Path, default=Path(__file__).resolve().parent.parent / "src" / "chat_unicode_data.h")
    args = p.parse_args()
    generated = generate()
    if args.check:
        if args.out.read_text(encoding="utf-8") != generated:
            raise SystemExit("Unicode data differs")
        print("Unicode data is reproducible")
    else:
        args.out.write_text(generated, encoding="utf-8", newline="\n")
