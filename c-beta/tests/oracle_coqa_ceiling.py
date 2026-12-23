"""Aggregate upper bound of the pinned CoQA evaluator, not a product input.

Leave-one-out max averaging is ((n-1)*largest + second_largest)/n.
For F1, maximize over ordered pairs and length. At a fixed output length,
unigram overlap has additive, descending marginal gains per token. The top
L marginals give the exact optimum (ties admit a prefix-closed selection).
Only aggregate numbers are emitted; predictions are never constructed.
"""
import argparse
import importlib.util
import json
from collections import Counter
from fractions import Fraction
from itertools import permutations

def upper(gold, normalize):
    n = len(gold)
    normalized = [normalize(a) for a in gold]
    exact = Fraction(1) if n == 1 or len(set(normalized)) < n else Fraction(n-1, n)
    if exact == 1:
        return exact, Fraction(1)
    bags = [Counter(a.split()) for a in normalized]
    if any(a == b for a,b in permutations(bags, 2)):
        return exact, Fraction(1)
    lens = [sum(a.values()) for a in bags]
    best = Fraction((n-1), n) if 0 in lens else Fraction(0)
    for i,j in permutations(range(n), 2):
        a,b = bags[i], bags[j]
        for length in range(1, sum((a | b).values())+1):
            x = Fraction(2*(n-1), n*(length+lens[i]))
            y = Fraction(2, n*(length+lens[j]))
            gains = [x*(k <= a[t]) + y*(k <= b[t])
                     for t in a.keys() | b.keys()
                     for k in range(1, max(a[t], b[t])+1)]
            best = max(best, sum(sorted(gains, reverse=True)[:length]))
    return exact, best

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--checker', required=True)
    ap.add_argument('--data', required=True)
    args = ap.parse_args()
    spec = importlib.util.spec_from_file_location('official_coqa', args.checker)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    ev = module.CoQAEvaluator(args.data)
    em = f1 = Fraction()
    for gold in ev.gold_data.values():
        a,b = upper(gold,ev.normalize_answer)
        em += a; f1 += b
    n = len(ev.gold_data)
    print(json.dumps({'turns':n,'theoretical_EM_percent':float(100*em/n),
                      'theoretical_F1_percent':float(100*f1/n)}))
if __name__ == '__main__':
    main()
