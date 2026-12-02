"""Offline proof-of-concept only. Four-neighbor local interpolation, not live coefficient publication."""
import csv,sys,json
from pathlib import Path
import numpy as np
from scipy.signal import firwin
out=Path(sys.argv[1]); rows=[]
for fs in (44100,48000,88200,96000,176400,192000):
 m=round(.02*fs);n=65536
 def response(f):return np.fft.rfft(firwin(2*m+1,f,fs=fs,window='blackman',scale=True),n=n)
 for fc in (150,180,400,750,1500,2500,4000,7500):
  for spacing in (5,10,20,40):
   # Ghost anchors outside the user range are valid design frequencies; they are not exposed as controls.
   anchors=np.stack([response(fc+j*spacing) for j in (-1,0,1,2)])
   for t in (.125,.25,.5,.75,.875):
    weights=np.array([-t*(t-1)*(t-2)/6,(t+1)*(t-1)*(t-2)/2,-(t+1)*t*(t-2)/2,(t+1)*t*(t-1)/6])
    assert abs(weights.sum()-1)<1e-14
    target=response(fc+t*spacing)
    lin=(1-t)*anchors[1]+t*anchors[2];cub=np.sum(weights[:,None]*anchors,axis=0)
    rows.append([fs,fc,spacing,t,float(np.max(abs(lin-target))),float(np.max(abs(cub-target))),float(np.max(abs(cub)))])
with (out/'cubic-grid.csv').open('w') as f:
 w=csv.writer(f);w.writerow(['fs','anchor_hz','spacing_hz','fraction','linear_max_error','cubic_max_error','cubic_max_gain']);w.writerows(rows)
summary={s:{'linear_max_error':max(r[4] for r in rows if r[2]==s),'cubic_max_error':max(r[5] for r in rows if r[2]==s),'max_gain':max(r[6] for r in rows if r[2]==s)} for s in (5,10,20,40)}
(out/'cubic-summary.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2));print('Cases:',len(rows))
