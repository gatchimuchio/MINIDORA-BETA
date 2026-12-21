#!/usr/bin/env python3
"""Independent, offline comparison with published IFEval GPT-4 responses.

Supply the original Google Research instruction_following_eval directory.
Full scoring imports the pinned upstream checker modules unchanged and
scores all 541 C responses. The historical dependency-independent subset
is available only via --mode subset for longitudinal comparison. GPT-4
comparison requires exact prompt identity; one mismatched prompt is never
silently paired. No dataset or answers are read by the C product.
"""
import argparse
import ast
import collections
import hashlib
import json
import importlib.metadata
import platform
import pathlib
import random
import subprocess
import sys
import types

EXCLUDED = {
    "language:response_language",
    "length_constraints:number_sentences",
    "length_constraints:number_words",
    "change_case:english_capital",
    "change_case:english_lowercase",
    "change_case:capital_word_frequency",
}
UPSTREAM_BLOBS = {
    "data/input_data.jsonl": "cbe52f6eecf3986fdac745b4acba4da1408eb146",
    "data/input_response_data_gpt4_20231107_145030.jsonl": "37d46df28198b4eab133bda869d97f51dd727238",
    "instructions_util.py": "d50702400738df4378fe286c0090a416f9a172fa",
    "instructions.py": "0007359bd37c7b9c1d9557f8937cb6586d2788a7",
    "instructions_registry.py": "6b42adcc4c8cc827810ab3efa8a06f02bb48c397",
    "evaluation_lib.py": "c87422822f9e1565ca7574ac0b3cee5389c9f44e",
}
# Only unavailable imports and language-name globals are removed.
OMIT_IMPORTS = {"absl", "langdetect", "immutabledict", "nltk", "instruction_following_eval"}
OMIT_GLOBALS = {"LANGUAGE_CODES", "_LANGUAGES"}


def load_module(root, name, **deps):
    file = root / (name + ".py")
    tree = ast.parse(file.read_text(encoding="utf-8"), filename=str(file))
    kept = []
    for node in tree.body:
        if isinstance(node, ast.Import):
            if any(alias.name in OMIT_IMPORTS for alias in node.names):
                continue
        if isinstance(node, ast.ImportFrom) and node.module in OMIT_IMPORTS:
            continue
        if isinstance(node, ast.Assign) and any(
            isinstance(t, ast.Name) and t.id in OMIT_GLOBALS for t in node.targets
        ):
            continue
        kept.append(node)
    tree.body = kept
    module = types.ModuleType(name)
    sys.modules[name] = module
    module.__dict__.update(deps)
    exec(compile(tree, str(file), "exec"), module.__dict__)
    return module


def hashes(root, names):
    result = {}
    for name in names:
        data = (root / name).read_bytes()
        result[name] = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
    return result


def summarize(outputs):
    by_type = collections.defaultdict(lambda: [0, 0])
    for o in outputs:
        for name, success in zip(o.instruction_id_list, o.follow_instruction_list):
            by_type[name][0] += int(success)
            by_type[name][1] += 1
    return {
        "prompt_pass": sum(o.follow_all_instructions for o in outputs),
        "prompt_total": len(outputs),
        "instruction_pass": sum(sum(o.follow_instruction_list) for o in outputs),
        "instruction_total": sum(len(o.follow_instruction_list) for o in outputs),
        "by_type_pass_total": dict(sorted(by_type.items())),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("official_dir", type=pathlib.Path)
    parser.add_argument("cli", type=pathlib.Path)
    parser.add_argument("output_dir", type=pathlib.Path)
    parser.add_argument("--mode", choices=("full", "subset"), default="full")
    args = parser.parse_args()
    root = args.official_dir.resolve()
    cli = args.cli.resolve()
    out = args.output_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    actual_blobs = hashes(root, UPSTREAM_BLOBS)
    if actual_blobs != UPSTREAM_BLOBS:
        raise SystemExit(f"Unexpected upstream Git blobs: {actual_blobs}")
    dependency_versions = {}
    if args.mode == "full":
        # Import the original source; never patch or substitute checker bodies.
        if root.name != "instruction_following_eval":
            raise SystemExit("Expected upstream instruction_following_eval directory")
        sys.path.insert(0, str(root.parent))
        import langdetect
        import nltk
        from instruction_following_eval import evaluation_lib as grader
        if pathlib.Path(grader.__file__).resolve().parent != root:
            raise SystemExit("Wrong upstream grader imported")
        langdetect.DetectorFactory.seed = 0
        nltk.data.find("tokenizers/punkt")
        nltk.data.find("tokenizers/punkt_tab/english/")
        for distribution in ("absl-py", "langdetect", "nltk", "immutabledict"):
            dependency_versions[distribution] = importlib.metadata.version(distribution)
    else:
        util = load_module(root, "instructions_util")
        instr = load_module(root, "instructions", instructions_util=util)
        registry = load_module(root, "instructions_registry", instructions=instr)
        grader = load_module(root, "evaluation_lib", instructions_registry=registry)
    inputs = grader.read_prompt_list(root / "data/input_data.jsonl")
    gpt_file = root / "data/input_response_data_gpt4_20231107_145030.jsonl"
    gpt = grader.read_prompt_to_response_dict(gpt_file)
    if len(inputs) != 541 or len(gpt) != 541 or len({i.prompt for i in inputs}) != 541:
        raise SystemExit("Unexpected input/reference cardinality")
    unmatched = [i.key for i in inputs if i.prompt not in gpt]
    if unmatched != [2785]:
        raise SystemExit(f"Unexpected prompt mismatch keys: {unmatched}")
    excluded = EXCLUDED if args.mode == "subset" else set()
    subset = [i for i in inputs if i.prompt in gpt and not excluded.intersection(i.instruction_id_list)]
    expected_count = 344 if args.mode == "subset" else 540
    if len(subset) != expected_count:
        raise SystemExit(f"Unexpected matched prompt count: {len(subset)}")
    print(f"Scoring mode: {args.mode}; exact-matched comparison: {len(subset)}/{len(inputs)} whole prompts", flush=True)
    replies = {}
    resolved = errors = 0
    with (out / "responses.jsonl").open("w", encoding="utf-8") as f:
        for i, sample in enumerate(inputs, 1):
            trace = ""
            try:
                run = subprocess.run(
                    [str(cli), "--offline", "--plain", "--trace", "--once", sample.prompt],
                    cwd=pathlib.Path(__file__).resolve().parents[1],
                    capture_output=True, text=True, encoding="utf-8", timeout=10,
                )
                response = run.stdout.removesuffix("\n") if run.returncode == 0 else ""
                trace = run.stderr
                errors += run.returncode != 0
                resolved += "resolved=true " in trace
            except subprocess.TimeoutExpired:
                errors += 1
                response = ""
                trace = "timeout"
            replies[sample.prompt] = response
            f.write(json.dumps({"key":sample.key, "prompt":sample.prompt,"response":response,"trace":trace}, ensure_ascii=False)+"\n")
            if i % 100 == 0:
                print(f"{i}/{len(inputs)} public prompts executed", flush=True)
    report = {
        "input_git_blobs": actual_blobs,
        "mode": args.mode,
        "python_version": platform.python_version(),
        "dependency_versions": dependency_versions,
        "langdetect_seed": 0 if args.mode == "full" else None,
        "total_executed": len(inputs),
        "published_response_prompt_mismatch_keys": unmatched,
        "runtime_resolved_not_accuracy": resolved,
        "runtime_errors": errors,
        "excluded_checker_types": sorted(excluded),
        "subset_prompt_count": len(subset),
        "results": {},
    }
    scoring_sets = [("c_beta", replies, subset), ("published_gpt4", gpt, subset)]
    if args.mode == "full":
        scoring_sets.append(("c_beta_all_541", replies, inputs))
    for label, responses, samples in scoring_sets:
        report["results"][label] = {}
        for mode in ("strict", "loose"):
            random.seed(0)
            check = getattr(grader, "test_instruction_following_" + mode)
            outputs = [check(i, responses) for i in samples]
            report["results"][label][mode] = summarize(outputs)
            with (out / f"{label}-{mode}.jsonl").open("w", encoding="utf-8") as scored:
                for sample, result in zip(samples, outputs):
                    scored.write(json.dumps({
                        "key": sample.key,
                        "instruction_id_list": result.instruction_id_list,
                        "follow_instruction_list": result.follow_instruction_list,
                        "follow_all_instructions": result.follow_all_instructions,
                    }) + "\n")
    (out / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
