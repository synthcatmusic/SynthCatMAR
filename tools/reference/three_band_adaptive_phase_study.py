"""Independent EMA + gain oracle, replay of real IIR/FIR outputs. No perceptual claims."""
import argparse,csv,subprocess,tempfile
from pathlib import Path
import numpy as np
from scipy.signal import lfilter,hilbert
from three_band_phase_aware_study import worst_hz,RATES,db,rms

def main():
 p=argparse.ArgumentParser();p.add_argument('probe',type=Path);p.add_argument('mixer',type=Path);p.add_argument('output',type=Path);a=p.parse_args();rows=[];err=0.;gainerr=0.;werr=0.;samples=0;checks=0
 with tempfile.TemporaryDirectory() as td:
  x=Path(td)/'probe.bin';y=Path(td)/'mix.bin'
  for fs in RATES:
   hz=worst_hz(fs);start=int(fs*.3+.5);length=int(fs*.005+.5);wait=int(fs*.015+.5)
   alpha=-np.expm1(-1/(fs*.002))
   for kind in range(6):
    subprocess.run([str(a.probe.resolve()),str(fs),str(hz),str(kind),str(x)],check=True)
    source=np.fromfile(x,np.float32).reshape(-1,6).astype(float);A=source[:,2:4];B=source[:,4:6];N=len(A)
    ea,eb,c=lfilter([alpha],[1,-(1-alpha)],np.stack([np.mean(A*A,axis=1),np.mean(B*B,axis=1),np.mean(A*B,axis=1)]),axis=1)
    for reverse in (0,1):
     subprocess.run([str(a.mixer.resolve()),str(x),str(y),str(fs),str(reverse)],check=True)
     out=np.fromfile(y,np.float64).reshape(-1,4,4);assert len(out)==N;checks+=1
     for j,name in enumerate(('linear','bounded3','bounded6','quiet3')):
      actual=out[:,j,:2];w=out[:,j,2];g=out[:,j,3]
      begin=start
      if j==3:
       eligible=np.flatnonzero(np.maximum(ea[start:start+wait],eb[start:start+wait])<=1.e-5)
       begin=start+int(eligible[0]) if len(eligible) else start+wait-1
      wref=np.clip((np.arange(N)-begin+1)/length,0,1);wref=1-wref if reverse else wref
      u=1-wref;v=wref;power=u*u*ea+v*v*eb;mixpower=np.maximum(0,power+2*u*v*c)
      cap=10**((6 if j==2 else 3)/20)
      gref=np.where((c<0)&(wref>0)&(wref<1),np.clip(np.sqrt((power+1e-12)/(mixpower+1e-12)),1,cap),1) if j else np.ones(N)
      ref=gref[:,None]*(u[:,None]*A+v[:,None]*B)
      e=float(np.max(abs(actual-ref)));ge=float(np.max(abs(g-gref)));we=float(np.max(abs(w-wref)));err=max(err,e);gainerr=max(gainerr,ge);werr=max(werr,we);samples+=actual.size
      assert e<1e-10 and ge<1e-10 and we<1e-10;checks+=3
      assert np.isfinite(actual).all() and np.array_equal(actual[:begin],(B if reverse else A)[:begin]) and np.array_equal(actual[begin+length:],(A if reverse else B)[begin+length:]);checks+=3
      if kind in (0,3):assert np.max(abs(actual[:,0]-actual[:,1]))<=2*max(np.max(abs(A[:,0]-A[:,1])),np.max(abs(B[:,0]-B[:,1])))+1e-14;checks+=1
      core=slice(begin,begin+length);extent=slice(start-256,begin+length+256);env_min=env_rms=np.nan
      if kind in (0,3):
       env=abs(hilbert(actual[:,0]));refenv=.5*(np.median(env[start-2048:start-1024])+np.median(env[begin+length+1024:begin+length+2048]));env_min=db(np.min(env[core])/refenv);env_rms=db(rms(env[core])/refenv)
      peak=max(np.max(abs(A[extent])),np.max(abs(B[extent])),1e-15)
      base=np.maximum(abs(A[extent]),abs(B[extent]))
      rows.append(dict(fs=fs,kind=kind,reverse=reverse,method=name,hz=hz,wait_ms=(begin-start)*1000/fs,min_envelope_db=env_min,rms_envelope_db=env_rms,peak_ratio_db=db(np.max(abs(actual[extent]))/peak),max_pointwise_peak_excess=float(np.max(abs(actual[extent])-base)),max_gain_db=db(np.max(g)),max_step=float(np.max(abs(np.diff(actual[extent],axis=0))))))
 with a.output.open('w',newline='') as f:
  w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
 print(f'{len(rows)} rows; {samples} output samples; {checks} assertions; max sample error {err:.12g}; max gain error {gainerr:.12g}; max weight error {werr:.12g}')
 for name in ('linear','bounded3','bounded6','quiet3'):
  q=[r for r in rows if r['method']==name];neutral=[r for r in q if r['kind']==0];active=[r for r in q if r['kind']==3]
  print(name,'neutral worst/median min dB',min(r['min_envelope_db'] for r in neutral),np.median([r['min_envelope_db'] for r in neutral]),'neutral median RMS dB',np.median([r['rms_envelope_db'] for r in neutral]),'active worst min dB',min(r['min_envelope_db'] for r in active),'max peak ratio dB',max(r['peak_ratio_db'] for r in q),'wait max ms',max(r['wait_ms'] for r in q),'wait median ms',np.median([r['wait_ms'] for r in q]))
if __name__=='__main__':main()
