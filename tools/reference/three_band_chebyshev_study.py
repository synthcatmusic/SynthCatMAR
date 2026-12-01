import numpy as np
from numpy.polynomial.chebyshev import chebvander
import csv,sys
from pathlib import Path
out=Path(sys.argv[1] if len(sys.argv)>1 else 'logs-f8');out.mkdir(exist_ok=True)
rows=[]
for fs in (44100,48000,96000,192000):
 m=round(fs*.02);t=np.arange(-m,m+1);w=np.blackman(2*m+1)
 def kernels(f):
  f=np.asarray(f)[:,None];h=2*f/fs*np.sinc(2*f/fs*t)*w;return h/h.sum(axis=1,keepdims=True)
 for width in (40,80,160,320):
  for deg in (3,5,7,9,13,17):
   x=np.cos(np.pi*(np.arange(deg+1)+.5)/(deg+1));v=chebvander(x,deg);z=np.linspace(-1,1,17);vz=chebvander(z,deg);worst=0.;freqworst=0.
   for lo,hi in ((150,800),(1500,8000)):
    for start in np.linspace(lo,hi-width,3):
     mid=start+width/2; exact=kernels(mid+width/2*z);approx=vz@np.linalg.solve(v,kernels(mid+width/2*x));diff=approx-exact
     worst=max(worst,np.max(np.sum(abs(diff),axis=1)))
     freqworst=max(freqworst,np.max(abs(np.fft.rfft(diff,n=8192,axis=1))))
   rows.append((fs,width,deg,worst,freqworst))
with (out/'chebyshev-grid.csv').open('w') as f:
 w=csv.writer(f);w.writerow(['fs','width_hz','degree','max_l1_kernel_error','max_complex_frequency_error']);w.writerows(rows)
for width,deg in sorted(set((r[1],r[2]) for r in rows)):
 s=[r for r in rows if r[1:3]==(width,deg)];print(width,deg,max(r[3] for r in s),max(r[4] for r in s))
