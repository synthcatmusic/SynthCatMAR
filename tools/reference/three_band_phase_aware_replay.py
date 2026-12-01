"""Compare causal C++ output delayed by N with independent centered NumPy WOLA."""
import argparse, subprocess, tempfile
from pathlib import Path
import numpy as np
from three_band_phase_aware_study import RATES, worst_hz, wola

def main():
 p=argparse.ArgumentParser();p.add_argument('probe',type=Path);p.add_argument('wola',type=Path);args=p.parse_args();count=0;worst=0.
 with tempfile.TemporaryDirectory() as td:
  fn=Path(td)/'in.bin';out=Path(td)/'out.bin'
  for fs in RATES:
   for kind in (0,1,2,3,4,5):
    subprocess.run([str(args.probe.resolve()),str(fs),str(worst_hz(fs)),str(kind),str(fn)],check=True)
    a=np.fromfile(fn,dtype=np.float32).reshape(-1,6).astype(float);start=round(fs*.3);length=int(fs*.005+.5);w=np.clip((np.arange(len(a))-start+1)/length,0.,1.)
    for n in (256,512,1024):
     subprocess.run([str(args.wola.resolve()),str(n),str(fn),str(out),str(fs)],check=True)
     y=np.fromfile(out,dtype=np.float64).reshape(-1,2);assert np.max(abs(y[:n]))<1e-12
     l=((start-3*n)//(n//8))*(n//8);r=start+length+3*n
     ref=wola(a[l:r,2:4],a[l:r,4:6],w[l:r],n,True)
     err=np.max(abs(y[n+l:n+r]-ref));worst=max(worst,err);count+=ref.size
     if err>=1e-10:raise AssertionError((fs,kind,n,err))
 print(f'108 cases; {count} sample values compared; maximum absolute difference {worst:.12g}')
if __name__=='__main__':main()
