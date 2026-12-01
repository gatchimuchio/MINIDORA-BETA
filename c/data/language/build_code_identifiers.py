"""Build the code-identifier tables from the pinned Unicode 15.0.0 UCD archive."""

import argparse
from functools import lru_cache
import hashlib
from pathlib import Path
from zipfile import ZipFile


SOURCE = "https://www.unicode.org/Public/zipped/15.0.0/UCD.zip"
SHA256 = "5fbde400f3e687d25cc9b0a8d30d7619e76cb2f4c3e85ba9df8ec1312cb6718c"
CODEPOINTS = 0x110000


def properties(contents):
    for line in contents.splitlines():
        body = line.partition("#")[0].strip()
        if not body:
            continue
        interval, *fields = (field.strip() for field in body.split(";"))
        first, separator, last = interval.partition("..")
        yield int(first, 16), int(last if separator else first, 16), fields


def intervals(values):
    begin = 0
    active = 0
    for codepoint, value in enumerate(values):
        if value != active:
            if active:
                yield begin, codepoint - 1, active
            active, begin = value, codepoint
    if active:
        yield begin, len(values) - 1, active


def unicode_data(contents):
    classes = bytearray(CODEPOINTS)
    mappings = {}
    canonical = {}
    first = None
    for line in contents.splitlines():
        codepoint, name, _, combining, _, decomposition, *_ = line.split(";")
        codepoint = int(codepoint, 16)
        combining = int(combining)
        if name.endswith(", First>"):
            first = codepoint
            continue
        if name.endswith(", Last>"):
            if first is None:
                raise ValueError("Missing UnicodeData range start")
            classes[first:codepoint + 1] = bytes([combining]) * (codepoint - first + 1)
            first = None
            continue
        classes[codepoint] = combining
        parts = decomposition.split()
        if parts:
            compatibility = parts[0].startswith("<")
            mapping = tuple(int(value, 16) for value in parts[int(compatibility):])
            mappings[codepoint] = mapping
            if not compatibility:
                canonical[codepoint] = mapping
    if first is not None:
        raise ValueError("Missing UnicodeData range end")
    return classes, mappings, canonical


def derive(archive):
    identifiers = bytearray(CODEPOINTS)
    excluded = set()
    with ZipFile(archive) as ucd:
        classes, mappings, canonical = unicode_data(ucd.read("UnicodeData.txt").decode("utf-8"))
        for first, last, fields in properties(ucd.read("DerivedCoreProperties.txt").decode("utf-8")):
            bit = {"XID_Start": 2, "XID_Continue": 1}.get(fields[0])
            if bit:
                for codepoint in range(first, last + 1):
                    identifiers[codepoint] |= bit
        for first, last, fields in properties(ucd.read("DerivedNormalizationProps.txt").decode("utf-8")):
            if fields[0] == "Full_Composition_Exclusion":
                excluded.update(range(first, last + 1))
            if fields == ["NFKC_QC", "N"]:
                identifiers[first:last + 1] = bytes(last - first + 1)

    identifiers[ord("_")] = 3
    # Preserve the older reader's Python 3.12 repertoire boundary.
    for codepoint in (0x200C, 0x200D, 0x30FB, 0xFF65):
        identifiers[codepoint] = 0
    identifiers[:128] = bytes(128)  # C handles ASCII in the normal token path.

    needed = {}

    @lru_cache(maxsize=None)
    def expansion(codepoint):
        mapping = mappings.get(codepoint)
        if mapping:
            if len(mapping) > 2:
                raise ValueError(f"Unrepresentable decomposition {codepoint:X}: {mapping}")
            needed[codepoint] = mapping
            return sum(expansion(member) for member in mapping)
        if 0xAC00 <= codepoint <= 0xD7A3:
            return 2 if (codepoint - 0xAC00) % 28 == 0 else 3
        return 1

    max_expansion = max(expansion(codepoint) for codepoint, flags in enumerate(identifiers) if flags)
    compositions = sorted((mapping[0], mapping[1], codepoint)
                          for codepoint, mapping in canonical.items()
                          if len(mapping) == 2 and codepoint not in excluded)
    decompositions = ((codepoint, mapping[0], mapping[1] if len(mapping) > 1 else 0)
                      for codepoint, mapping in sorted(needed.items()))
    return max_expansion, intervals(identifiers), intervals(classes), decompositions, compositions


def emit(destination, tables):
    expansion, identifiers, classes, decompositions, compositions = tables
    header = [
        "/* Generated from Unicode Character Database 15.0.0. */",
        f"/* Source: {SOURCE} */",
        f"/* SHA-256: {SHA256} */",
        "/* Copyright Unicode, Inc. See UNICODE-15-LICENSE.txt. */",
        f"enum {{ CODE_UCD_IDENTIFIER_EXPANSION = {expansion} }};",
        "",
    ]
    declarations = [
        ("{ uint32_t first, last; uint8_t flags; }", "code_xid", identifiers),
        ("{ uint32_t first, last; uint8_t order; }", "code_ccc", classes),
        ("{ uint32_t code, first, second; }", "code_decomposition", decompositions),
        ("{ uint32_t first, second, code; }", "code_composition", compositions),
    ]
    for fields, name, rows in declarations:
        header.append(f"static const struct {fields} {name}[] = {{")
        for row in rows:
            header.append("    {" + ",".join(f"0x{val:x}" for val in row) + "},")
        header.extend(("};", ""))
    destination.write_bytes("\n".join(header).encode("ascii"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ucd_zip", type=Path)
    parser.add_argument("-o", "--output", type=Path,
                        default=Path(__file__).with_name("code-identifiers.inc"))
    args = parser.parse_args()
    if hashlib.sha256(args.ucd_zip.read_bytes()).hexdigest() != SHA256:
        raise SystemExit("Unicode 15.0.0 archive digest differs from the pin.")
    emit(args.output, derive(args.ucd_zip))


if __name__ == "__main__":
    main()
