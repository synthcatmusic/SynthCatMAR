"""Frozen-time frequency responses, not a time-varying audibility test."""
import csv,json,pathlib
import numpy as np
from scipy.signal import firwin
out=pathlib.Path('logs-f6');out.mkdir(exist_ok=True)
rates=(44100,48000,88200,96000,176400,192000)
rows=[]
for fs in rates:
 m=int(np.floor(.02*fs+.5));n=32768
 def H(fc):return np.fft.rfft(firwin(2*m+1,fc,fs=fs,window='blackman',scale=True),n=n)
 for name,lo,hi in [('low',150,800),('high',1500,8000)]:
  for step in (5,10,20,40):
   for a in np.linspace(lo,hi-step,9):
    b=a+step;h0,h1=H(a),H(b)
    for t in (.125,.25,.375,.5,.625,.75,.875):
     e=float(np.max(np.abs((1-t)*h0+t*h1-H(a+t*step))))
     rows.append(dict(fs=fs,edge=name,a_hz=a,b_hz=b,blend=t,step_hz=step,max_error=e))
with (out/'frequency.csv').open('w',newline='') as f:
 w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
lat=[]
for fs in rates:
 fade=int(np.floor(.02*fs+.5))
 for p in (128,256,512):
  for step in (5,10,20,40):
   for edge,distance in [('low',650),('high',6500)]:
    count=int(np.ceil(distance/step));start=p+2*p+p//2;period=((2*p+p//2+fade+p-1)//p)*p
    lat.append(dict(fs=fs,partition=p,step_hz=step,edge=edge,steps=count,settle_seconds=(start+(count-1)*period+fade)/fs))
with (out/'settling.csv').open('w',newline='') as f:
 w=csv.DictWriter(f,fieldnames=lat[0]);w.writeheader();w.writerows(lat)
fs=48000;m=960;n=262144
h=lambda fc:np.fft.rfft(firwin(2*m+1,fc,fs=fs,window='blackman',scale=True),n=n)
wide={edge:float(np.max(np.abs((h(a)+h(b))/2-h((a+b)/2)))) for edge,a,b in [('low',150,800),('high',1500,8000)]}
summary={'cases':len(rows),'max_error':{str(step):max(r['max_error'] for r in rows if r['step_hz']==step) for step in (5,10,20,40)},'wide_48k':wide,'settling_48k_256':[r for r in lat if r['fs']==48000 and r['partition']==256]}
(out/'summary.json').write_text(json.dumps(summary,indent=2)+'\n');print(json.dumps(summary,indent=2))
