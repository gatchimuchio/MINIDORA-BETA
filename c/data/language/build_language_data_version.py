"""Generate the runtime identity for the compiled language data set."""

from hashlib import sha256
from pathlib import Path
import argparse
import json


def generate(data_dir: Path, output: Path) -> str:
    manifests = sorted(data_dir.glob("*manifest.json"), key=lambda path: path.name)
    if not manifests:
        raise ValueError("no language data manifests found")

    projections = sorted(data_dir.glob("*.inc"), key=lambda path: path.name)
    if not projections:
        raise ValueError("no compiled language data projections found")

    digest = sha256()
    for path in [*manifests, *projections]:
        content = path.read_bytes()
        if path in manifests:
            manifest = json.loads(content.decode("utf-8"))
            if not isinstance(manifest, dict) or not manifest.get("projection"):
                raise ValueError(f"manifest has no projection identity: {path.name}")
        digest.update(path.name.encode("utf-8"))
        digest.update(b"\0")
        digest.update(content)
        digest.update(b"\0")

    version = f"sha256:{digest.hexdigest()}"
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write("#ifndef MD_LANGUAGE_DATA_VERSION_H\n")
        stream.write("#define MD_LANGUAGE_DATA_VERSION_H\n\n")
        stream.write("/* Generated from language manifests and compiled projections. */\n")
        stream.write(f'#define MD_LANGUAGE_DATA_VERSION "{version}"\n\n')
        stream.write("#endif\n")
    return version


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-dir", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    output = args.output or args.data_dir / "language-data-version.h"
    print(generate(args.data_dir, output))


if __name__ == "__main__":
    main()
