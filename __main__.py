import argparse,os,sys,zipfile,subprocess,shutil,tempfile,shlex,traceback,hashlib
from pathlib import Path
p=argparse.ArgumentParser(description='CMP625 OMNeT++ factory. Default launches 51 stationary runs.')
g=p.add_mutually_exclusive_group()
for option in ['check','gui','validate']:g.add_argument('--'+option,action='store_true')
p.add_argument('--variant',choices=['Stock','V3','RA'],help='Choose a policy for Qtenv')
p.add_argument('--seed',type=int,choices=range(623455,623466),default=623455)
args=p.parse_args()
if args.variant and not args.gui:p.error('--variant requires --gui')
archive=Path(sys.argv[0]).resolve()
if args.validate:
 import tempfile as tf
 with tf.TemporaryDirectory(dir=archive.parent) as scratch:
  summary=Path(scratch)/'RA-validation.zip'
  with zipfile.ZipFile(summary,'w',zipfile.ZIP_DEFLATED) as result:
   for n in range(623456,623466):
    print('Validation seed',n,flush=True)
    proc=subprocess.Popen([sys.executable,str(archive),'--seed',str(n)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    saved=None
    for line in proc.stdout:
     print(line,end='',flush=True)
     if line.startswith('Archive: '):saved=Path(line[9:].strip())
    if proc.wait() or not saved:raise SystemExit('Stopped. Completed seed archives remain beside the launcher.')
    with zipfile.ZipFile(saved) as z:
     for name in ['paired','summary','audit']:
      result.writestr(f'{n}/{name}.csv',z.read('output/'+name+'.csv'))
  dest=archive.parent/('RA-validation-'+Path(scratch).name+'.zip')
  summary.rename(dest)
  print('Validation summary:',dest)
 sys.exit(0)
base=Path.home()/'CMP625-OMNeT';base.mkdir(parents=True,exist_ok=True)
target=Path(tempfile.mkdtemp(dir=base,prefix='study-'))
os.chdir(target)
with zipfile.ZipFile(archive) as z:z.extractall()
print('Source and run directory:',target,flush=True)
def run(cmd):
 print(shlex.join(map(str,cmd)),flush=True)
 with open('build.log','a') as log:
  with subprocess.Popen(list(map(str,cmd)),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace') as proc:
   for line in proc.stdout:
    print(line,end='',flush=True);log.write(line)
   if proc.wait():raise RuntimeError('Command failed. Check build.log')
def bundle(name):
 dest=archive.parent/(name+'-'+target.name+'.zip')
 with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as z:
  for f in target.rglob('*'):
   if f.is_file() and not f.is_symlink() and f.suffix in {'.sca','.ini','.movements','.xml','.log','.txt','.csv','.cc','.ned','.h','.py','.sh','.in','.md'} and 'out' not in f.parts:
    z.write(f,str(f.relative_to(target)))
  z.write('NOTICE')
 print('Archive:',dest)
try:
 run(['g++','-std=c++17','-O2','Stock.cc','V1.cc','V2.cc','V3.cc','-x','c++','test.cpp.in','-o','verify'])
 run(['./verify'])
 run(['g++','-std=c++17','-O2','RA.cc','-x','c++','checkRA.cpp.in','-o','checkRA'])
 run(['./checkRA'])
 run([sys.executable,'testpaths.py'])
 run(['g++','-std=c++17','-O2','-x','c++','gatecheck.cpp.in','-o','gatecheck'])
 run(['./gatecheck'])
 run([sys.executable,'-c','import study; study.check()'])
 run([sys.executable,'-c','import study; assert study.generate().count("StationaryMobility")==30;print("30 stationary positions validated")'])
 if args.check:sys.exit(0)
 ws=base/'workspace'
 command=['bash',target/'launch.sh',ws,'--seed',str(args.seed)]+(['--gui','--variant',args.variant or 'RA'] if args.gui else [])
 if shutil.which('opp_run') and os.getenv('INET_ROOT'):run(command)
 else:
  if not shutil.which('nix-shell'):
   raise RuntimeError('Install Nix in WSL as described in README.md, reopen Ubuntu and rerun. No network simulation has started.')
  opp=shutil.which('opp_env')
  if not opp:
   venv=base/'tools'
   if not (venv/'bin/python').exists():run([sys.executable,'-m','venv',venv])
   opp=venv/'bin/opp_env'
   if not opp.exists():run([venv/'bin/python','-m','pip','install','opp-env'])
  run([opp,'run','inet-4.6']+([] if (ws/'.opp_env').is_dir() else ['--init'])+['-w',ws,'--install','--build-modes=release','-c',shlex.join(list(map(str,command)))])
 if not args.gui:
  if not Path('output/paired.csv').exists():raise RuntimeError('Incomplete run')
  bundle('RA-results-'+str(args.seed))
except Exception:
 Path('error.txt').write_text(traceback.format_exc())
 traceback.print_exc();bundle('RA-check');sys.exit(1)
