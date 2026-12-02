"""Independent SciPy exact per-output FIR check (sampled frames) and frozen response grid."""
import csv,json,sys
from pathlib import Path
import numpy as np
import pandas as pd
from scipy.signal import firwin
src,out=Path(sys.argv[1]),Path(sys.argv[2]);out.mkdir(exist_ok=True,parents=True)
data=pd.read_csv(src);rows=[];grid=[]
for (fs,spacing),g in data.groupby(['fs','spacing']):
 m=round(.02*fs);x=g[['l','r']].to_numpy();x=np.pad(x,((2*m,0),(0,0)));v=g[['ll','lm','lh','rl','rm','rh']].to_numpy();freq=g[['lo','hi']].to_numpy()
 indices=np.unique(np.r_[np.arange(0,len(g),31),m,m+m//2,2*m+m//2-1,len(g)-1]);worst=0
 for i in indices:
  a,b=(firwin(2*m+1,fc,fs=fs,window='blackman',scale=True) for fc in freq[i]);hist=x[i:i+2*m+1][::-1];lo=a@hist;highlp=b@hist;dry=hist[m];ref=np.stack([lo,highlp-lo,dry-highlp],axis=1).ravel();worst=max(worst,float(np.max(abs(ref-v[i]))))
 rows.append([fs,spacing,len(indices)*6,worst]);assert worst<(.00005 if spacing==5 else .0008)
 for lower,upper in ((150,800),(1500,8000)):
  for cell in np.unique(np.linspace(lower,upper-spacing,9).round().astype(int)//spacing*spacing):
   anchors=np.stack([np.fft.rfft(firwin(2*m+1,cell+j*spacing,fs=fs,window='blackman',scale=True),32768) for j in (-1,0,1,2)])
   for t in (.125,.25,.5,.75,.875):
    w=np.array([-t*(t-1)*(t-2)/6,(t+1)*(t-1)*(t-2)/2,-(t+1)*t*(t-2)/2,(t+1)*t*(t-1)/6]);a=np.sum(w[:,None]*anchors,axis=0);b=np.fft.rfft(firwin(2*m+1,cell+t*spacing,fs=fs,window='blackman',scale=True),32768);grid.append([fs,spacing,cell,t,float(np.max(abs(a-b)))])
for file,header,values in [('scipy-dynamic.csv',['fs','spacing','band_samples','max_abs_sample_error'],rows),('scipy-frozen.csv',['fs','spacing','cell_hz','fraction','max_abs_response_error'],grid)]:
 with (out/file).open('w') as f:w=csv.writer(f);w.writerow(header);w.writerows(values)
s={str(sp):{'sample_comparisons':int(sum(r[2] for r in rows if r[1]==sp)),'max_sample_error':max(r[3] for r in rows if r[1]==sp),'frozen_cases':sum(r[1]==sp for r in grid),'max_response_error':max(r[4] for r in grid if r[1]==sp)} for sp in (5,10)}
(out/'scipy-summary.json').write_text(json.dumps(s,indent=2,default=lambda x:x.item()));print(json.dumps(s,indent=2,default=lambda x:x.item()))
