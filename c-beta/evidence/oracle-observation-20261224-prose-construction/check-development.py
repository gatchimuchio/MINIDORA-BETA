"""Recheck author-created development responses; no public benchmark input."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent
# sentence count, total words, words per sentence, whole word counts,
# per-sentence word counts, required text, excluded text.
RULES = {
 0:(1,0,0,{'lantern':1},{},'',[]),
 1:(3,18,6,{}, {},'',[]),
 2:(2,0,0,{'bridge':2},{},'',[]),
 3:(1,10,0,{'notebook':1,'window':1},{},'',[]),
 4:(1,8,0,{'harbor':1},{},'',[]),
 5:(4,0,0,{'garden':1},{},' |  | ',[]),
 6:(2,12,0,{}, {},'', [',']),
 7:(3,0,0,{}, {},'Today ',[]),
 8:(3,0,0,{'copper':2,'garden':0},{},'',[]),
 9:(1,0,0,{'harbor':1},{},'',[]),
 10:(1,0,0,{'orchard':1,'river':1},{},'',[]),
 11:(2,10,5,{}, {},'',[]),
 12:(1,0,0,{'harbor':2},{},'',[]),
 14:(1,0,0,{'lighthouse':1},{},'',[]),
 15:(1,0,0,{'lighthouse':1},{},'',[]),
 17:(1,0,0,{'lighthouse':1},{},'',[]),
 20:(1,0,0,{'oak':1},{},'',[]),
 21:(1,0,0,{'oak':2,'stone':2},{},'',[]),
 22:(1,0,0,{'garden':0},{},'',[]),
 23:(1,4,0,{}, {},'', [',']),
 24:(2,0,0,{}, {'path':1},'',[]),
 25:(2,0,0,{}, {'river':1},'',[])
}
def count(text, word):
    return len(re.findall(r'\b'+re.escape(word)+r'\b',text,re.I))

def words(text):
    return len(re.findall(r"[A-Za-z]+(?:['-][A-Za-z]+)*",text))

def score(file):
    rows=[]
    for i,line in enumerate(file.read_text().splitlines()):
        p,a=line.split(' => ',1)
        resolved=p.startswith('1 ')
        prompt=p[2:]
        if i in RULES:
            n,w,each,ww,ee,req,forbid=RULES[i]
            ss=[x.strip(' |') for x in re.findall(r'[^.!?]+[.!?]',a) if x.strip(' |')]
            ok=(resolved and len(ss)==n and (not w or words(a)==w)
                and (not each or all(words(x)==each for x in ss))
                and all(count(a,k)==v for k,v in ww.items())
                and all(count(x,k)==v for k,v in ee.items() for x in ss)
                and req in a and not any(f in a for f in forbid))
            if i==5:
                ok=ok and all(words(x)>=6 for x in ss) and len(a.split(' |  | '))==2
            if i==7:
                ok=ok and all(x.startswith('Today ') for x in ss)
            if i in (15,17):
                ok=ok and a==a.upper() and a==rows[14]['answer'].upper()
        elif i==13:
            ok=not resolved
        elif i==16:
            ok=not resolved and rows[15]['pass'] and 'could not be fulfilled' in a
        elif i in (18,19):
            ok=resolved and '庭' in a and a.count('。')==1 and (i!=19 or len(a)<=30)
        else:
            raise ValueError(i)
        rows.append({'prompt':prompt,'answer':a,'resolved':resolved,'pass':bool(ok)})
    return {'passed':sum(x['pass'] for x in rows),'total':len(rows),'results':rows}

if __name__=='__main__':
    result={x:score(ROOT/('development-'+x+'.txt')) for x in ('before','after')}
    expected=json.loads((ROOT/'development-score.json').read_text())
    assert result==expected
    print({x:(v['passed'],v['total']) for x,v in result.items()})
