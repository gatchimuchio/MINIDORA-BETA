#!/usr/bin/env python3
"""Independent, offline comparison with published IFEval GPT-4 responses.

Supply the original Google Research instruction_following_eval directory.
The six checker types needing unavailable third-party NLP dependencies are
excluded *before* response generation. The official remaining checker
bodies and strict/loose functions are executed unmodified. No dataset or
answers are read by the C product.
"""
import argparse
import ast
import collections
import hashlib
import json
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
    args = parser.parse_args()
    root = args.official_dir.resolve()
    cli = args.cli.resolve()
    out = args.output_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    util = load_module(root, "instructions_util")
    instr = load_module(root, "instructions", instructions_util=util)
    registry = load_module(root, "instructions_registry", instructions=instr)
    grader = load_module(root, "evaluation_lib", instructions_registry=registry)
    inputs = grader.read_prompt_list(root / "data/input_data.jsonl")
    gpt_file = root / "data/input_response_data_gpt4_20231107_145030.jsonl"
    gpt = grader.read_prompt_to_response_dict(gpt_file)
    assert len(inputs) == 541 and len(gpt) == 541
    unmatched = [i.key for i in inputs if i.prompt not in gpt]
    subset = [i for i in inputs if i.prompt in gpt and not EXCLUDED.intersection(i.instruction_id_list)]
    print(f"Predeclared dependency-independent subset: {len(subset)}/{len(inputs)} whole prompts", flush=True)
    replies = {}
    resolved = errors = 0
    with (out / "responses.jsonl").open("w", encoding="utf-8") as f:
        for i, sample in enumerate(inputs, 1):
            trace = ""
            try:
                run = subprocess.run(
                    [str(cli), "--plain", "--trace", "--once", sample.prompt],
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
        "input_git_blobs": hashes(root, ["data/input_data.jsonl", "data/" + gpt_file.name, "instructions_util.py", "instructions.py", "instructions_registry.py", "evaluation_lib.py"]),
        "total_executed": len(inputs),
        "published_response_prompt_mismatch_keys": unmatched,
        "runtime_resolved_not_accuracy": resolved,
        "runtime_errors": errors,
        "excluded_checker_types": sorted(EXCLUDED),
        "subset_prompt_count": len(subset),
        "results": {},
    }
    for label, responses in [("c_beta", replies), ("published_gpt4", gpt)]:
        report["results"][label] = {}
        for mode in ("strict", "loose"):
            random.seed(0)
            check = getattr(grader, "test_instruction_following_" + mode)
            outputs = [check(i, responses) for i in subset]
            report["results"][label][mode] = summarize(outputs)
    (out / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
