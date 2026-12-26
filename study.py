from pathlib import Path
import random,subprocess,sys,os,csv,statistics,math,json,hashlib,zipfile
here=Path(__file__).resolve().parent
os.chdir(here)
modes=['Stock','V3','RA']
fixed=[(75,50),(23,15),(75,15),(127,15),(30,50),(75,34),(120,50),(23,85),(75,85),(127,85)]+[(x,y) for y in (5,33,67,95) for x in (10,60,140)]
blocks=[(x,y,w,3) for x,w in [(16,38),(94,39)] for y in (18,40,58,80)]+[(65,23,20,4),(65,73,20,4)]
fixed += [(92,8),(54,14),(143,28),(100,35),(77,47),(73,55),(126,68),(70,90)]
def generate():
 assert len(set(fixed))==30
 ini=[]
 for i,(x,y) in enumerate(fixed):
  assert 0<x<150 and 0<y<100 and not any(a<=x<=a+w and b<=y<=b+h for a,b,w,h in blocks)
  ini.append(f'*.node[{i}].mobility.typename = "StationaryMobility"')
  for axis,a in zip('XYZ',(x,y,4.5 if i<10 else 1.5)):ini.append(f'*.node[{i}].mobility.initial{axis} = {a}m')
 return '\n'.join(ini)
def floor():
 return '<environment>\n'+''.join(f'<object position="min {x} {y} 0" orientation="0 0 0" shape="cuboid {w} {h} 3" material="concrete" fill-color="122 141 160" opacity="0.75"/>\n' for x,y,w,h in blocks)+'</environment>\n'
def writecsv(path,rows):
 with path.open('w',newline='') as f:
  w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
def tier(i):
 if i==0:return 0
 if i in (2,4,5,6,8):return 1
 if i in (1,3,7,9):return 2
 if 10<=i<30:return 3
 raise ValueError(f'Unknown node {i}')
def validate(key,start,parent,end,hops,events,legacy=False):
 def bad(reason):
  raise ValueError(f'Invalid path {reason}: source/slot={key} tx={start} rx={end} first_parent={parent} hops={hops} forward={events}')
 if end<start or not 0<=parent<=9:bad('time or parent')
 if not 1<=hops<=tier(parent)+1 or ((hops==1)!=(parent==0)):bad('hop count')
 if legacy:return
 at=parent;prev=start
 for step in range(2,hops+1):
  matches=[(t,d) for t,node,d,h in events if node==at and h==step and prev<=t<=end]
  if not matches:bad('no matching forward')
  prev,dest=min(matches)
  if not 0<=dest<=9 or tier(dest)>=tier(at):bad('tier order')
  at=dest
 if at!=0:bad('gateway not reached')
def analyse(path,legacy=False):
 forwards={}

 sent={};rx={};switches={};lost={};positions={};dups=0
 for node in range(30):
  switches[node]=lost[node]=0
  positions[node]=set()
  for row in csv.reader((path/f'log-{node}.csv').open()):
   ts,i,kind,s,q,a,b=row;i,s,q,a,b=map(int,[i,s,q,a,b]);ts=float(ts)
   if i!=node:raise ValueError('Wrong sender log')
   key=s,q
   if kind=='slot':
    if key in sent or i!=s:raise ValueError('duplicate slot')
    sent[key]=ts,a
   if kind=='forward':forwards.setdefault(key,[]).append((ts,i,a,b))
   if kind=='arrive':
    if i!=0:raise ValueError('wrong gateway')
    if key in rx:dups+=1
    rx.setdefault(key,(ts,a))
   if kind=='position' and q>=60:positions[i].add((a,b))
   if kind=='parent' and q>=60:
    if a>=0 and b>=0:switches[i]+=1
    if a>=0 and b<0:lost[i]+=1
 expected={(i,q) for i in range(10,30) for q in range(60,1260) if (q-60+i)%(1 if i>=22 else [3,5,10][(i-10)%3])==0}
 if set(sent)!=expected or not set(rx)<=expected:raise ValueError('Traffic schedule mismatch')
 if not all(positions[i]=={(100*x,100*y)} for i,(x,y) in enumerate(fixed)):raise ValueError('Mobility validation failed')
 rows=[]
 for k,(t,p) in sorted(sent.items()):
  lag=(rx[k][0]-t)*1000 if k in rx else None
  if lag is not None:validate(k,t,p,*rx[k],forwards.get(k,[]),legacy)
  rows.append(dict(node=k[0],slot=k[1],time=t,parent=p,up_ms=lag,hops=rx[k][1] if k in rx else None))
 writecsv(path/'samples.csv',rows)
 totals=[]
 for tag,ids in [('one_second_sensors',range(22,30)),('slower_sensors',range(10,22)),('all',range(10,30))]:
  g=[r for r in rows if r['node'] in ids];up=[r['up_ms'] for r in g if r['up_ms'] is not None]
  totals.append(dict(group=tag,slots=len(g),received=len(up),direct=sum(r['hops']==1 for r in g),two_hop=sum(r['hops']==2 for r in g),three_hop=sum(r['hops']==3 for r in g),delivery_pct=100*len(up)/len(g),no_parent=sum(r['parent']<0 for r in g),switches=sum(switches[i] for i in ids),missing=len(g)-len(up),parent_losses=sum(lost[i] for i in ids),mean_ms=statistics.mean(up) if up else None,p95_ms=sorted(up)[math.ceil(len(up)*.95)-1] if up else None))
 writecsv(path/'nodes.csv',[dict(node=i,switches=switches[i],losses=lost[i],positions=len(positions[i]),received=sum(k[0]==i for k in rx)) for i in range(30)])
 if not rx:raise ValueError('No successful deliveries. Inspect the radio and routing settings.')
 return totals
def connectivity(path,short):
 rows=[];arrivals=0
 for node in range(30):
  heard=direct=linked=slots=online=0
  setting='unknown'
  for t,i,e,src,q,a,b in csv.reader((path/f'log-{node}.csv').open()):
   if e=='limitedBroadcast':setting=int(a)
   if e=='beaconCount':
    heard+=int(a)
    if int(src)==0:direct+=int(a)
   if e=='state' and int(a)>=0:linked+=1
   if e=='slot':
    slots+=1;online+=int(int(a)>=0)
   if e=='arrive' and node==0:arrivals+=1
  rows.append(dict(node=node,broadcast=setting,beacons_rx=heard,root_beacons_rx=direct,linked_ticks=linked,slots=slots,slots_with_parent=online))
 writecsv(path/'connectivity.csv',rows)
 cnt=sum(r['beacons_rx'] for r in rows)
 routers=sum(r['linked_ticks']>0 for r in rows[1:10])
 clients=sum(r['slots_with_parent']>0 for r in rows[10:])
 print('Beacon receptions',cnt,'routers with parents',routers,'sources with parents',clients,'gateway receipts',arrivals,flush=True)
 if not cnt:raise ValueError('No beacon receptions. Check IPv4 and the wireless path in the connectivity logs.')
 if not routers:raise ValueError('Beacons received but routers never joined. Inspect root_beacons_rx.')
 if not clients:raise ValueError('All sources lack usable parents. Check connectivity.csv.')
 if short and not arrivals:raise ValueError('Parents selected but no gateway delivery during the short test.')
 if clients<20 or routers<9:
  print('REVIEW: no parent in observed window. Routers', [r['node'] for r in rows[1:10] if not r['linked_ticks']], 'sources',[r['node'] for r in rows[10:] if not r['slots_with_parent']],flush=True)
  if not short and getattr(sys,'argv',[]) and '--full' in sys.argv:print('Retaining disconnected sources in denominator.')

def diagnose(path,limit=3):
 choices=better=strong=0
 rows=[]
 for node in range(1,30):
  data={};failed=set();slots=set()
  for r in csv.DictReader((path/'samples.csv').open()):
   if int(r['node'])!=node:continue
   slots.add(int(r['slot']))
   if not r['up_ms']:failed.add(int(r['slot']))
  for t,i,e,src,q,a,b in csv.reader((path/f'log-{node}.csv').open()):
   q=int(q);a=int(a);b=int(b)
   if q<60:continue
   if e=='choice' and node>=10:
    choices+=1
    better+=int(b>0)
    strong+=int(b>=192)
   if e in ('prior','priorMetric','chosenMetric'):data[q,e]=(int(src),a,b)
   if e=='parent' and a>=0:
    old,age,hits=data[q,'prior']
    old2,cost,rank=data[q,'priorMetric']
    new,ncost,nrank=data.get((q,'chosenMetric'),(-1,None,None))
    if old!=a or old2!=a or new!=b:raise ValueError('Parent audit mismatch')
    reason='beacon expiry' if age>limit else 'zero hits' if hits==0 else 'link limit' if cost>512 else 'rank or path limit' if cost+rank>32768 else 'eligible comparison'
    rows.append(dict(node=node,slot=q,old=a,new=b,age_ticks=age,hits=hits,raw_etx=round(10/hits,4) if hits else None,old_metric=cost,old_rank=rank,new_metric=ncost,new_rank=nrank,reason=reason,preceding_lost=len(failed.intersection(range(q-3,q))),preceding_slots=len(slots.intersection(range(q-3,q)))))
 if rows:writecsv(path/'decisions.csv',rows)
 from collections import Counter
 totals=Counter(r['reason'] for r in rows if r['node']>=10)
 print('Sensor transitions:',dict(totals),flush=True)
 return dict(sensor_choice_ticks=choices,better_ticks=better,stock_margin_ticks=strong,transitions=sum(totals.values()),expired=totals['beacon expiry'],eligible=totals['eligible comparison'])
cases=[('stable',100,0)]+[('flat',p,d) for p in (90,80,70,60,40,0) for d in (20,90)]+[('brief',60,5),('cycling',60,90),('imperfect',80,90),('asymmetric',80,90)]
def mask(seed,profile,p,d):
 bits=''
 for j in range(360):
  t=j%90
  u=int.from_bytes(hashlib.sha256(f'{seed}/{j}'.encode()).digest()[:8],'big')/2**64
  prob=100
  if t<d:
   if j<180:prob=100 if profile=='cycling' and t%20>=10 else p
   elif profile=='imperfect':prob=90
   elif profile=='asymmetric' and j>=270:prob=60
  bits+=str(int(u>=prob/100))
 return bits
def check():
 assert len(cases)==17
 for n in range(623455,623466):
  for profile,p,d in cases:
   m=mask(n,profile,p,d)
   assert len(m)==360 and all(m[k]=='0' for k in range(360) if k%90>=d)
   if p==0:assert m.count('1')==2*d
   if d==20:assert all(m[j]==mask(n,profile,p,90)[j] for j in range(360) if j%90<20)
 print('Paired loss schedules passed')
def detail(path,p,d,expected):
 records=list(csv.DictReader((path/'samples.csv').open()))
 target=[r for r in records if r['node']=='22']
 assert len(target)==1200
 def window(a,b):return [r for r in target if a<=float(r['time'])<b]
 pre=window(280,300)
 if len(pre)!=20 or any(r['parent']!='1' for r in pre):raise ValueError('Check sensor 22 initial route')

 gates={};changes=[];choices=0
 extra=0;alt_rx=0;alt_drop=0
 for node in [22,*range(10)]:
  for t,i,e,src,q,a,b in csv.reader((path/f'log-{node}.csv').open()):
   if e=='gate':
    k=int(a)
    assert 0<=k<360 and (k//90 in (0,2))==(node==22) and b==expected[k]
    if 180<=k<270:
     alt_rx+=1;alt_drop+=int(b);continue
    assert k not in gates
    gates[k]=int(b)
   if node==22 and e=='raSwitch' and 300<=float(t)<420:extra+=1
   if node==22 and e=='parent' and 300<=float(t)<420:changes.append((t,a,b))
   if node==22 and e=='choice' and 280<=float(t)<300:choices+=1
 if not choices:raise ValueError('No usable alternative before impairment')
 if not any(k<90 for k in gates):raise ValueError('No relay 1 beacons in audit window')
 def missing(rs):return sum(not r['up_ms'] for r in rs)
 def stats(a,b):
  rs=window(a,b)
  assert len(rs)==b-a
  return missing(rs)
 period=window(300,420)
 delays=[float(r['up_ms']) for r in period if r['up_ms']]
 active=[k for k in gates if k%90<d]
 rows=[]
 for r in period:
  j=int(float(r['time']))-300
  rows.append(dict(**r,in_period=int(j<d),beacon1_rejected=gates.get(j),data_rejected=gates.get((90 if r['parent']=='1' else 270)+j)))
 writecsv(path/'target.csv',rows)
 for r in rows:
  if r['data_rejected']==1:assert not r['up_ms']
 return dict(ra_extra_switches=extra,alternative_beacons_seen_90s=alt_rx,alternative_beacons_rejected_90s=alt_drop,target_missing_full=missing(target),pre_missing=missing(pre),active_slots=d,
  active_missing=stats(300,300+d),post30_missing=stats(300+d,330+d),
  window_missing=missing(period),window_delivered=120-missing(period),
  window_success_mean_ms=statistics.mean(delays) if delays else None,
  changes=len(changes),first_change_s=changes[0][0] if changes else None,
  final_parent=period[-1]['parent'],beacons_seen=sum(k<90 for k in active),
  beacons_rejected=sum(gates[k] for k in active if k<90),
  reports_seen=sum(k>=90 for k in active),reports_rejected=sum(gates[k] for k in active if k>=90))

def main():
 import argparse
 parser=argparse.ArgumentParser()
 parser.add_argument('--gui',action='store_true')
 parser.add_argument('--variant',choices=modes,default='Stock')
 parser.add_argument('--seed',type=int,default=623455)
 args=parser.parse_args()
 n=args.seed
 root=Path('output');root.mkdir(exist_ok=True)
 Path('floor.xml').write_text(floor())
 inet=Path(os.environ['INET_ROOT'])/'src'
 results=[];audit=[]
 def simulate(path,text,short=False):
    path.mkdir(exist_ok=True)
    Path('run.ini').write_text(text)
    (path/'settings.ini').write_text(text)
    cmd=['opp_run','-u','Qtenv' if args.gui and not short else 'Cmdenv','-n','.:{}'.format(inet),'-l',str(inet/'INET'),'-l','./cmp625','-f','run.ini']
    if args.gui and not short:subprocess.run(cmd,check=True);return
    with (path/'console.txt').open('w') as out:
     code=subprocess.run(cmd,stdout=out,stderr=subprocess.STDOUT).returncode
    if code:
     print((path/'console.txt').read_text(errors='replace')[-3000:]);raise SystemExit(code)
    connectivity(path,short)
 ini=generate()
 path=root/'preflight'
 text=Path('omnetpp.ini').read_text().replace('1266s','85s').replace('**.scalar-recording = false','**.scalar-recording = true').replace('**.statistic-recording = false','**.statistic-recording = true')
 text+=f'\nseed-set = {n}\noutput-scalar-file = {path}/preflight.sca\n*.node[*].app[0].mode = 0\n*.node[*].app[0].outfile = "{path}/log"\n'+ini+'\n'
 print('Running separate 85-second connectivity check',flush=True)
 simulate(path,text,True)
 comparisons=[]
 for profile,p,d in ([('flat',80,90)] if args.gui else cases):
  for mode,variant in enumerate(modes):
   if args.gui and variant!=args.variant:continue
   name=f'{profile}-p{p}-{d}s-{n}-{variant}'
   path=root/name
   print('Running',name,flush=True)
   text=Path('omnetpp.ini').read_text()+f'\nseed-set = {n}\n*.node[*].app[0].maxAge = 3\n*.node[*].app[0].mode = {[0,3,4][mode]}\n*.node[*].app[0].lossMask = "{mask(n,profile,p,d)}"\n*.node[*].app[0].outfile = "{path}/log"\n'+ini+'\n'
   simulate(path,text)
   if args.gui:return
   g=analyse(path)
   key=dict(seed=n,profile=profile,keep_pct=p,duration_s=d,variant=variant)
   focus=detail(path,p,d,mask(n,profile,p,d))
   if mode==0:stock=focus
   comparisons.append(dict(**key,**focus,extra_delivered_vs_stock=focus['window_delivered']-stock['window_delivered']))
   writecsv(root/'paired.csv',comparisons)
   audit.append(dict(job=name,**diagnose(path)))
   writecsv(root/'audit.csv',audit)
   print('Node 22 received',focus['window_delivered'],'/120. Network',g[-1]['received'],'/12640',flush=True)
   for stats in g:results.append(dict(**key,**stats))
   writecsv(root/'summary.csv',results)
 assert len(comparisons)==len(cases)*3
if __name__=='__main__':main()
