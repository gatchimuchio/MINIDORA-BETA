# SPDX-License-Identifier: Apache-2.0
"""Public benchmark runner. Product sees only user inputs, never references or checker metadata."""
import argparse, collections, concurrent.futures, csv, hashlib, json, os, pathlib, subprocess, sys, time
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def generate(driver, knowledge, vocabulary, prompts):
    raw_input=b''.join(str(len(s.encode())).encode()+b'\n'+s.encode() for s in prompts)
    try:
        p=subprocess.run([driver,knowledge,vocabulary],input=raw_input,capture_output=True,timeout=120)
        if p.returncode:raise ValueError("driver failure")
        raw=p.stdout; out=[]
        for s in prompts:
            header,sep,raw=raw.partition(b'\n')
            if not sep:raise ValueError("reply frame missing")
            ok,closed,actions,web,size=map(int,header.split())
            if size<0 or size>len(raw):raise ValueError("invalid reply size")
            answer,raw=raw[:size],raw[size:]
            out.append(dict(input_bytes=len(s.encode()),ok=bool(ok),resolved=bool(closed),actions=actions,web=web,answer=answer.decode()))
        if raw:raise ValueError("trailing bytes")
        return out
    except (ValueError,OSError,subprocess.TimeoutExpired,UnicodeError) as error:
        return [dict(input_bytes=len(s.encode()),ok=False,resolved=False,actions=0,web=0,answer='',transport_error=type(error).__name__) for s in prompts]
def load_cases(kind,path):
    if kind=='coqa':
        data=json.loads(pathlib.Path(path).read_text())['data']
        for row in data:
            prompts=[x['input_text'] for x in row['questions']]
            prompts[0]="Passage: "+row['story']+"\nQuestion: "+prompts[0]
            yield dict(id=row['id'],category=row['source'],prompts=prompts,turn_ids=[x['turn_id'] for x in row['questions']])
    elif kind=='multi-if':
        with open(path,newline='',encoding='utf-8') as f:
            for i,row in enumerate(csv.DictReader(f)):
                messages=[json.loads(row[f'turn_{j}_prompt']) for j in (1,2,3) if row[f'turn_{j}_prompt'] not in ('','None')]
                assert all(m['role']=='user' for m in messages)
                yield dict(id=i,category=row['language'],prompts=[m['content'] for m in messages],key=row['key'])
    elif kind=='collie':
        import dill
        with open(path,'rb') as f:data=dill.load(f)
        for group,rows in data.items():
            for i,r in enumerate(rows):
                yield dict(id=f'{group}:{i}',category=group,prompts=[r['prompt']])
def main():
    p=argparse.ArgumentParser();p.add_argument('--kind',choices=['coqa','multi-if','collie'],required=True)
    for arg in ('data','driver','knowledge','vocabulary','out','revision'):p.add_argument('--'+arg,required=True)
    p.add_argument('--workers',type=int,default=8);args=p.parse_args()
    cases=list(load_cases(args.kind,args.data))
    def one(r):
        prompts=r.pop('prompts');t=time.perf_counter()
        r['replies']=generate(args.driver,args.knowledge,args.vocabulary,prompts)
        r['elapsed_ms']=round((time.perf_counter()-t)*1000,3);return r
    dest=pathlib.Path(args.out);dest.mkdir(parents=True,exist_ok=True)
    b=collections.Counter()
    with (dest/'responses.jsonl').open('w',encoding='utf-8') as f, concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as ex:
        for r in ex.map(one,cases):
            f.write(json.dumps(r,ensure_ascii=True)+'\n')
            b['tasks']+=1
            for t in r['replies']:
                b['turns']+=1;b['returned']+=t['ok'] and bool(t['answer']);b['rejected']+=not t['ok'];b['internal_closure']+=t['resolved'];b['web_calls']+=t['web'];b['transport_errors']+='transport_error' in t
    report=dict(kind=args.kind,revision=args.revision,dataset_sha256=sha(args.data),driver_sha256=sha(args.driver),knowledge_sha256=sha(args.knowledge),vocabulary_sha256=sha(args.vocabulary),response_sha256=sha(dest/'responses.jsonl'),counts=dict(b))
    (dest/'execution.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
if __name__=='__main__':main()
