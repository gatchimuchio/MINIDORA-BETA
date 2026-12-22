# SPDX-License-Identifier: Apache-2.0
"""Apply unmodified public checkers to exact emitted responses, separately from runtime."""
import argparse,collections,csv,json,pathlib,random,sys
def read_records(path):
    with open(path,encoding='utf-8') as f:return list(map(json.loads,f))
def multi(data, records):
    import langdetect, metrics
    # Fix the upstream heuristic's random seed for repeatability; no LLM judge.
    langdetect.DetectorFactory.seed=0
    random.seed(0)
    rows=list(csv.DictReader(open(data,newline='',encoding='utf-8')))
    buckets=collections.defaultdict(lambda:dict(strict=[],loose=[]))
    errors=collections.Counter()
    for r in records:
        source=rows[r['id']]
        for j,t in enumerate(r['replies'],1):
            ids=json.loads(source[f'turn_{j}_instruction_id_list'])
            kwargs=[json.loads(k) for k in json.loads(source[f'turn_{j}_kwargs'])]
            arg=dict(response=t['answer'],instruction_id_list=ids,kwargs=kwargs)
            try:
                strict=metrics.gen_acc_strict(arg)
                loose=metrics.gen_acc_loose(arg)
            except Exception as exc:
                errors[type(exc).__name__]+=1
                continue
            for l in ('ALL',source['language']):
                for turn in ('ALL',str(j)):
                    bucket=buckets[(l,turn)];bucket['strict'].append(strict);bucket['loose'].append(loose)
    result={}
    for (lang,turn),b in buckets.items():
        s=metrics.parse_result(b['strict']);l=metrics.parse_result(b['loose'])
        result.setdefault(lang,{})[turn]=dict(turns=len(b['strict']),instructions=sum(len(x['instruction_id_list']) for x in b['strict']),
            prompt_strict=100*s[0],instruction_strict=100*s[1],prompt_loose=100*l[0],instruction_loose=100*l[1],overall=25*sum(s+l))
    return dict(official_checker=True,seed=0,scored=sum(len(r['replies']) for r in records)-sum(errors.values()),errors=dict(errors),groups=result)
def collie(data,records):
    import dill
    with open(data,'rb') as f:examples=dill.load(f)
    by_id={f'{group}:{i}':e for group,rows in examples.items() for i,e in enumerate(rows)}
    prompt_answers={};buckets=collections.defaultdict(collections.Counter);errors=collections.Counter();ref_fail=collections.Counter()
    for r in records:
        e=by_id[r['id']];c=e['constraint'];a=r['replies'][0]['answer']
        prompt_answers.setdefault(e['prompt'],set()).add(a)
        try:
            if not c.check(e['example'],e['targets']):ref_fail[r['category']]+=1
            passed=bool(c.check(a,e['targets'])) if a else False
        except Exception as exc:
            errors[type(exc).__name__]+=1;continue
        for group in ('ALL',r['category'],r['category'].split('_')[1]):
            buckets[group]['total']+=1;buckets[group]['pass']+=passed
    result={k:dict(v,pass_percent=100*v['pass']/v['total']) for k,v in buckets.items()}
    return dict(official_checker=True,instances=len(records),unique_prompts=len(prompt_answers),identical_prompt_output_conflicts=sum(len(x)>1 for x in prompt_answers.values()),reference_sanity_failures=dict(ref_fail),errors=dict(errors),groups=result)
def main():
    p=argparse.ArgumentParser()
    p.add_argument('--kind',choices=['multi-if','collie'],required=True);p.add_argument('--data',required=True);p.add_argument('--responses',required=True);p.add_argument('--out',required=True);a=p.parse_args()
    records=read_records(a.responses)
    result=(multi if a.kind=='multi-if' else collie)(a.data,records)
    pathlib.Path(a.out).write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:v for k,v in result.items() if k!='groups'}))
    print(json.dumps(result['groups']['ALL']))
if __name__=='__main__':main()
