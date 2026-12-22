# SPDX-License-Identifier: Apache-2.0
"""Execute original public benchmark inputs, without grading or prompt rewriting."""
import argparse, collections, concurrent.futures, hashlib, json, pathlib, subprocess, time
def digest(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def execute(row, driver, knowledge, vocabulary, kind):
    turns=[row['query']] if kind=='writing' else row['turns']
    ident=row['index'] if kind=='writing' else row['question_id']
    category=row['domain1'] if kind=='writing' else row['category']
    language=row['lang'] if kind=='writing' else kind
    frames=b''.join(str(len(x.encode('utf-8'))).encode()+b'\n'+x.encode('utf-8') for x in turns)
    t=time.perf_counter()
    try:
        p=subprocess.run([driver,knowledge,vocabulary],input=frames,capture_output=True,timeout=60)
        raw=p.stdout; replies=[]
        for prompt in turns:
            header,sep,raw=raw.partition(b'\n')
            if not sep: raise ValueError('missing reply header')
            ok,closed,actions,web,size=map(int,header.split())
            if size<0 or size>len(raw): raise ValueError('invalid reply frame')
            out,raw=raw[:size],raw[size:]
            replies.append({'input_bytes':len(prompt.encode('utf-8')),'ok':bool(ok),'resolved':bool(closed),'actions':actions,'web_searches':web,'output_bytes':size,'answer':out.decode('utf-8')})
        if raw or p.returncode: raise ValueError('transport exit '+str(p.returncode))
    except (subprocess.TimeoutExpired, OSError, ValueError, UnicodeError) as error:
        # Failed tasks count in the denominator; no retry or truncation.
        replies=[{'input_bytes':len(prompt.encode('utf-8')),'ok':False,'resolved':False,'actions':0,'web_searches':0,'output_bytes':0,'answer':'','transport_error':type(error).__name__} for prompt in turns]
    return {'id':ident,'category':category,'language':language,'turns':replies,'elapsed_ms':round((time.perf_counter()-t)*1000,3)}
def summarize(rows):
    buckets=collections.defaultdict(list)
    for x in rows:
        for name in ['all','language:'+x['language'],'category:'+x['category']]:
            buckets[name].append(x)
    def totals(a):
        turns=[t for x in a for t in x['turns']]
        return {'tasks':len(a),'turns':len(turns),'tasks_with_all_turns_returned':sum(all(t['ok'] and t['output_bytes'] for t in x['turns']) for x in a),
                'tasks_with_all_turns_resolved':sum(all(t['resolved'] for t in x['turns']) for x in a),
                'returned':sum(t['ok'] and t['output_bytes']>0 for t in turns),
                'api_rejected':sum(not t['ok'] for t in turns),'internal_closure':sum(t['resolved'] for t in turns),'external_queries':sum(t['web_searches'] for t in turns),
                'input_bytes_max':max(t['input_bytes'] for t in turns),'input_over_8192':sum(t['input_bytes']>8192 for t in turns),
                'transport_error':sum('transport_error' in t for t in turns),'elapsed_task_ms_p50': sorted(x['elapsed_ms'] for x in a)[len(a)//2]}
    return {k:totals(a) for k,a in sorted(buckets.items())}
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--driver',required=True);ap.add_argument('--knowledge',required=True);ap.add_argument('--vocabulary',required=True)
    ap.add_argument('--dataset',required=True);ap.add_argument('--kind',choices=['writing','en','ja'],required=True);ap.add_argument('--out',required=True)
    ap.add_argument('--revision',required=True);ap.add_argument('--dataset-revision',required=True);ap.add_argument('--workers',type=int,default=4);args=ap.parse_args()
    rows=[json.loads(x) for x in pathlib.Path(args.dataset).read_text(encoding='utf-8').splitlines() if x.strip()]
    out=pathlib.Path(args.out);out.mkdir(parents=True,exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
        result=list(pool.map(lambda x:execute(x,args.driver,args.knowledge,args.vocabulary,args.kind),rows))
    response=out/'responses.jsonl'
    with response.open('w',encoding='utf-8') as f:
        for row in result: f.write(json.dumps(row,ensure_ascii=False)+'\n')
    report={'kind':args.kind,'revision':args.revision,'dataset_revision':args.dataset_revision,'dataset_sha256':digest(args.dataset),'driver_sha256':digest(args.driver),'response_sha256':digest(response),
            'knowledge_sha256':digest(args.knowledge),'vocabulary_sha256':digest(args.vocabulary),'offline':True,'fresh_session_per_task':True,'retained_session_across_turns':True,
            'official_quality_score':None,'metrics_are_not_quality_scores':True,'groups':summarize(result)}
    (out/'summary.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'kind':args.kind,'all':report['groups']['all'],'language':{k:v for k,v in report['groups'].items() if k.startswith('language:')}}))
    if args.kind!='writing':
        with (out/'fastchat_answers.jsonl').open('w',encoding='utf-8') as f:
            for row in result: f.write(json.dumps({'question_id':row['id'],'answer_id':f"minidora-{row['id']}",'model_id':'minidora-c-beta-'+args.revision[:7],'choices':[{'index':0,'turns':[t['answer'] for t in row['turns']]}],'tstamp':0},ensure_ascii=False)+'\n')
    else:
        with (out/'writingbench_answers.jsonl').open('w',encoding='utf-8') as f:
            for row in result: f.write(json.dumps({'index':row['id'],'response':row['turns'][0]['answer']},ensure_ascii=False)+'\n')
if __name__=='__main__':main()
