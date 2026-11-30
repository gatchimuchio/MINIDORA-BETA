"""Regenerate the byte indexes for base.jsonl. Python is a build utility only."""

import argparse
from collections import Counter
from datetime import date
from hashlib import sha256
from math import gcd
from pathlib import Path
import json
import re
import struct


KEY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,62}\Z")
DECIMAL = re.compile(r"(?:0|-?[1-9][0-9]*)\Z")
ENTRY = struct.Struct("<64s64s64sQIQ")
MAX_ROWS = 8192
MAX_CANDIDATES = 16
MAX_BYTES = 64 * 1024 * 1024
FNV_MASK = (1 << 64) - 1
SHARED = {"種別": "共有"}


def require(truth, detail):
    if not truth:
        raise ValueError(detail)


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key {key!r}")
        result[key] = value
    return result


def fnv64(data):
    value = 14695981039346656037
    for ch in data:
        value = ((value ^ ch) * 1099511628211) & FNV_MASK
    return value


def key(value):
    require(isinstance(value, str) and KEY.fullmatch(value), f"invalid key {value!r}")
    return value.encode("ascii")


def text(value):
    return isinstance(value, str) and bool(value) and "\0" not in value


def decimal(value):
    require(isinstance(value, str) and DECIMAL.fullmatch(value), "invalid decimal")
    return int(value)


def typed(value, number=False):
    kind = value["種別"]
    if kind == "整数":
        require(set(value) == {"種別", "値"}, "extra integer fields")
        decimal(value["値"])
    elif number and kind == "有理数":
        require(set(value) == {"種別", "分子", "分母"}, "extra rational fields")
        num, den = decimal(value["分子"]), decimal(value["分母"])
        require(den > 1 and gcd(num, den) == 1, "rational not normalized")
    elif not number and kind == "定義":
        require(set(value) == {"種別", "値"} and text(value["値"]), "invalid definition")
    elif not number and kind == "概念":
        require(set(value) == {"種別", "識別"}, "extra concept fields")
        key(value["識別"])
    elif not number and kind == "数量":
        require(set(value) == {"種別", "値", "単位ID"}, "invalid quantity fields")
        key(value["単位ID"])
        typed(value["値"], number=True)
    else:
        raise ValueError(f"unexpected semantic value kind {kind!r}")


def iso_day(value):
    require(re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}", value), "invalid date")
    return date.fromisoformat(value)


def indexes(data):
    require(0 < len(data) <= MAX_BYTES and data.endswith(b"\n"), "invalid data length")
    evidence, all_entries, condition_refs, conditions = [], [], set(), set()
    seen, frequency = set(), Counter()
    offset, generation = 0, None
    for count, row in enumerate(data.split(b"\n")[:-1], 1):
        try:
            require(0 < len(row) <= 8192 and b"\r" not in row and b"\0" not in row,
                    "one UTF-8 object and LF required")
            record = json.loads(row.decode("utf-8"), object_pairs_hook=unique_object)
            require(type(record["版"]) is int and record["版"] == 1 and record["範囲"] == SHARED,
                    "unsupported record version or scope")
            body, record_id = record["本体"], key(record["識別"])
            require(record_id not in seen, f"duplicate id {record_id!r}")
            seen.add(record_id)
            key(body["知識世代"])
            generation = generation or body["知識世代"]
            require(body["知識世代"] == generation, "mixed knowledge generations")
            source = body["出所"]
            require(text(source["名称"]) and text(source["箇所"]) and
                    source["URL"].startswith("https://") and len(source["URL"]) > 8,
                    "missing citation")
            kind = record["種別"]
            if kind == "根拠":
                require(body["情報源区分"] == "共有基盤" and body["認識種別"] in {"資料記載", "導出"},
                        "invalid source classification")
                concept, relation = key(body["概念ID"]), key(body["関係ID"])
                require(concept != b"knowledge.condition", "condition key reserved")
                frequency[(concept, relation)] += 1
                require(frequency[(concept, relation)] <= MAX_CANDIDATES, "too many candidates")
                key(body["適用域"])
                require(text(body["適用注記"]) and isinstance(body["適用条件"], list),
                        "missing applicability metadata")
                refs = [key(item) for item in body["適用条件"]]
                require(len(refs) == len(set(refs)), "duplicate condition id")
                condition_refs.update(refs)
                typed(body["値"])
                start = iso_day(body["有効開始"]) if "有効開始" in body else None
                end = iso_day(body["有効終了"]) if "有効終了" in body else None
                require(start is None or end is None or start < end, "invalid date range")
            elif kind == "条件":
                require(isinstance(body["式"], dict), "missing condition expression")
                concept, relation = b"knowledge.condition", b"condition"
                conditions.add(record_id)
            else:
                raise ValueError(f"unknown record kind {kind!r}")
            entry = ENTRY.pack(concept, relation, record_id, offset, len(row), fnv64(row))
            entry += struct.pack("<Q", fnv64(entry))
            if kind == "根拠":
                evidence.append(((concept, relation, record_id), entry))
            all_entries.append((record_id, entry))
            offset += len(row) + 1
        except (TypeError, KeyError, ValueError) as error:
            raise ValueError(f"base.jsonl row {count}: {error}") from error
    require(0 < len(evidence) <= len(all_entries) <= MAX_ROWS, "invalid record count")
    require(condition_refs <= conditions, "unresolved shared condition id")
    index = b"".join(entry for _, entry in sorted(evidence))
    index += b"".join(entry for _, entry in sorted(all_entries))
    manifest = {
        "形式": "minidora-knowledge-v1",
        "版": 1,
        "知識世代": generation,
        "本文": "base.jsonl",
        "索引": "base.idx",
        "記録数": len(all_entries),
        "根拠数": len(evidence),
        "本文バイト": len(data),
        "本文SHA256": sha256(data).hexdigest(),
        "索引SHA256": sha256(index).hexdigest(),
    }
    return index, json.dumps(manifest, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify without writing")
    args = parser.parse_args()
    directory = Path(__file__).resolve().parent
    index, manifest = indexes((directory / "base.jsonl").read_bytes())
    for name, data in (("base.idx", index), ("manifest.json", manifest)):
        path = directory / name
        if args.check:
            require(path.read_bytes() == data, f"{name} differs; regenerate from base.jsonl")
        else:
            path.write_bytes(data)


if __name__ == "__main__":
    main()
