"""Offline alternative FIR lengths + exact partition-boundary event counts (not CPU timings)."""
import argparse,csv,math
from pathlib import Path
import numpy as np
from scipy.signal import firwin

def main():
 p=argparse.ArgumentParser();p.add_argument('out');a=p.parse_args();out=Path(a.out)
 def save(name,rows):
  with open(out/name,'w',newline='') as f:
   w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
 rows=[]
 for fs in (44100,48000,88200,96000,176400,192000):
  for ms in (5,10,15,20):
   m=round(fs*ms/1000); n=1<<18;f=np.fft.rfftfreq(n,1/fs)
   l=firwin(2*m+1,180,fs=fs,window='blackman');h=firwin(2*m+1,2500,fs=fs,window='blackman');d=np.zeros(2*m+1);d[m]=1
   H=np.abs(np.fft.rfft(l,n=n)); f90=f[np.flatnonzero(H<=.9)[0]];f10=f[np.flatnonzero(H<=.1)[0]]
   y=d+(10**.3-1)*l;z=d+(10**(-.3)-1)*(h-l)
   for part in (128,256,512):
    rows.append(dict(fs=fs,half_ms=ms,partition=part,latency_ms=1000*(m+part)/fs,low_transition_hz=f10-f90,low_at_180_db=20*np.log10(np.interp(180,f,H)),low_boost_pre_energy_percent=100*np.dot(y[:m],y[:m])/np.dot(y,y),mid_cut_pre_energy_percent=100*np.dot(z[:m],z[:m])/np.dot(z,z)))
 save('latency-study.csv',rows)
 rows=[]
 for part in (128,256,512):
  for b in (32,64,127,128,255,256,512):
   for phase in ('sync','staggered'):
    # all start phases, half-open callback [start,start+b)
    counts=[sum((i%part==part-1)+((i+(part//2 if phase=='staggered' else 0))%part==part-1) for i in range(s,s+b)) for s in range(part)]
    rows.append(dict(partition=part,buffer=b,architecture=phase,max_boundary_events=max(counts),mean_boundary_events=sum(counts)/len(counts),fraction_callbacks_2_or_more=sum(c>=2 for c in counts)/len(counts)))
 save('boundary-phase.csv',rows)
if __name__=='__main__':main()
