"""Author-created capability diagnostic. No fixed-oracle items or predictions.
Runs identical requests on two C17 ordinary-API CLI drivers. The checks
measure closure, required/forbidden source facts, output structure and
prior-surface retention only, not fluency or unrestricted competence.
"""
import argparse
import json
import pathlib
import re
import subprocess

# Each row: request, expected closure, required substrings, forbidden
# substrings, paragraph count, previous surface relation.
CASES = [
    [("I'd like a paragraph about transformer.", True, ["voltage", "electromagnetic induction"], [], 1, None)],
    [("Would it be possible to produce a passage about pump?", True, ["fluid", "pressure"], [], 1, None)],
    [("Can I get a brief overview of the Moon?", True, ["satellite", "Earth"], [], None, None)],
    [("Compose two paragraphs about carbon dioxide.", True, ["greenhouse gas", "CO₂", "compound"], [], 2, None)],
    [("Write a paragraph about oxygen. Use exactly two sentences.", True, ["Element 8", "ordinary air"], [], 1, None)],
    [("水について文章を書いて", True, ["水素", "酸素"], [], None, None)],
    [("太陽について説明文をお願いします", True, ["恒星", "核融合"], [], None, None)],
    [("I'd appreciate it if you could write a short overview of the pump.", True, ["fluid", "pressure"], [], None, None)],
    [("I need a paragraph about platypus.", True, ["WordNet", "mammal"], [], 1, None)],
    [("Please write a paragraph about an undocumented experimental object ZZKQ.", False, [], [], None, None)],
    [("Write a paragraph about transformer.", True, ["AC voltage", "electromagnetic induction"], [], 1, None),
     ("Do the same for pump.", True, ["fluid", "pressure"], ["AC voltage"], 1, None),
     ("Make the previous answer uppercase.", True, ["FLUID", "PRESSURE"], ["AC VOLTAGE"], 1, "uppercase"),
     ("Show the previous answer.", True, ["FLUID", "PRESSURE"], [], 1, "same")],
    [("Write a paragraph about the Moon.", True, ["Earth", "satellite"], [], 1, None),
     ("Show the previous answer.", True, ["Earth", "satellite"], [], 1, "same")],
    [("I need a pump.", True, [], ["The term pump refers to"], None, None)],
    [("Explain pump. It should withstand pressure.", False, [], [], None, None)],
    [("What is a device that contains the word 'Cedar'?", False, [], [], None, None)],
    [("Write a report about a device that contains the word 'Cedar'.", False, [], [], None, None)],
    [("Write a sentence that contains the word 'Cedar'.", True, ["Cedar"], [], None, None)],
    [("TrialValveR's mass is 9 kg.", True, ["9 kg"], [], None, None),
     ("TrialValveR's color is orange.", True, ["orange"], [], None, None),
     ("Could I have a paragraph about TrialValveR?", True, ["9 kg", "orange", "speaker statement"], [], 1, None),
     ("TrialValveR's mass is 11 kg.", True, ["11 kg"], [], None, None),
     ("Write a paragraph about TrialValveR.", False, ["9 kg", "11 kg"], [], None, None)],
    [("Write a paragraph about transformer. Use exactly two paragraphs.", False, [], [], None, None)],
    [("月についての段落を書いて", True, ["地球", "衛星"], [], 1, None)],
    [("Write an article about the Moon.", True, ["Earth", "satellite"], [], None, None),
     ("Now do the same for the Sun.", True, ["nuclear fusion", "star"], ["natural satellite"], None, None)],
]

def run(root):
    root = pathlib.Path(root)
    driver = root / "build/fixture-driver"
    rows = []
    for sequence in CASES:
        p = subprocess.Popen([str(driver), str(root / "data/knowledge.tsv"), str(root / "data/vocabulary.tsv")],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        previous = None
        for request, expected, must, forbidden, paragraphs, relation in sequence:
            raw = request.encode()
            p.stdin.write(str(len(raw)).encode() + b"\n" + raw)
            p.stdin.flush()
            header = p.stdout.readline().split()
            if not header:
                raise RuntimeError("driver response missing")
            answer = p.stdout.read(int(header[-1])).decode()
            resolved = header[1] == b"1"
            actual_paragraphs = len([part for part in re.split(r"\n[ \t]*\n", answer.strip()) if part.strip()])
            ok = (resolved == expected
                  and all(word.lower() in answer.lower() for word in must)
                  and all(word.lower() not in answer.lower() for word in forbidden)
                  and (paragraphs is None or paragraphs == actual_paragraphs))
            if relation == "uppercase":
                ok = ok and previous is not None and answer == previous.upper()
            elif relation == "same":
                ok = ok and answer == previous
            rows.append({"request": request, "expected_resolved": expected, "resolved": resolved,
                         "answer": answer, "pass": bool(ok)})
            previous = answer
        p.stdin.close()
        assert p.wait() == 0
    return {"passed": sum(row["pass"] for row in rows), "total": len(rows), "results": rows}

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("before")
    p.add_argument("after")
    p.add_argument("output")
    args = p.parse_args()
    result = {"before": run(args.before), "after": run(args.after)}
    pathlib.Path(args.output).write_text(json.dumps(result, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    for name, detail in result.items():
        print(name, detail["passed"], "/", detail["total"])
        for row in detail["results"]:
            if not row["pass"]:
                print("FAIL", row["request"], "=>", row["answer"].replace("\n", " ")[:180])
