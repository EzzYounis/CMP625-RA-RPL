import sys,zipfile,csv,subprocess,io,os
from pathlib import Path
archive=zipfile.ZipFile(sys.argv[1]) if len(sys.argv)>1 else None
import study
subprocess.run(['g++','-std=c++17','-O2','Stock.cc','V3.cc','RA.cc','-x','c++','replay.cpp.in','-o','replay'],check=True)
keys=[(seed,*c) for seed in range(623455,623466) for c in study.cases]
masks=[study.mask(*k) for k in keys]
lines=subprocess.check_output(['./replay'],input='\n'.join(masks)+'\n',text=True).splitlines()
assert len(lines)==len(keys)
rows=[];verified=0
for (seed,profile,p,d),line in zip(keys,lines):
 a=line.split()
 for i,v in enumerate(study.modes):
  lost,count,t,trace=a[4*i:4*i+4]
  if archive and seed==623455 and profile in ('stable','flat') and p in (100,80,60,40,0) and i<2:
   name=f'output/p{p}-{d}s-{seed}-{v}/target.csv'
   raw=list(csv.DictReader(archive.read(name).decode().splitlines()))
   actual=''.join(chr(66+int(r['parent'])+(12 if not r['up_ms'] else 0)) for r in raw)
   assert trace==actual,(name,trace,actual)
   verified+=len(raw)
  rows.append(dict(seed=seed,profile=profile,retention_pct=p,seconds=d,policy=v,missing_of_120=int(lost),changes=int(count),first_change_s=float(t)+.288 if int(t)>=0 else ''))
study.writecsv(Path('replay.csv'),rows)
print('Archived sensor 22 samples matched:',verified)
for profile,p,d in study.cases:
 subset=[r for r in rows if (r['profile'],r['retention_pct'],r['seconds'])==(profile,p,d)]
 print(profile,p,d,[r['missing_of_120'] for r in subset[:3]],[[sum(r[k] for r in subset[3+i::3]) for i in range(3)] for k in ['missing_of_120','changes']])
