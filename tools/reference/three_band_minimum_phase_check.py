import sys, csv, json
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfilt, sosfreqz
raw=np.fromfile(sys.argv[1],dtype='<f8'); dst=Path(sys.argv[2]); off=0; worst=0.; worst_db=0.; worst_cutoff=0.; count=0; rows=[]
for fs in (44100,48000,88200,96000,176400,192000):
 for lo in (150,180,475,800):
  for hi in (1500,2500,4750,8000):
   n=int(fs*.1); x=np.zeros(n);x[0]=1
   real=raw[off:off+3*n].reshape(n,3);off+=3*n
   def lr(f,kind):
    s=butter(2,f,fs=fs,btype=kind,output='sos');return np.concatenate([s,s])
   ll,lh,hl,hh=lr(lo,'low'),lr(lo,'high'),lr(hi,'low'),lr(hi,'high')
   a=sosfilt(ll,x);b=sosfilt(lh,x)
   ref=np.column_stack([sosfilt(hl,a)+sosfilt(hh,a),sosfilt(hl,b),sosfilt(hh,b)])
   e=float(np.max(np.abs(real-ref)));worst=max(worst,e);count+=real.size
   assert e<2e-10,(fs,lo,hi,e)
   w=np.geomspace(10,fs*.499,8192)
   L,H,U,V=[sosfreqz(s,worN=w,fs=fs)[1] for s in (ll,lh,hl,hh)]
   total=(L+H)*(U+V); db=np.max(np.abs(20*np.log10(abs(total))));worst_db=max(worst_db,float(db))
   # Actual C++ impulse response's sum vs ideal all-pass magnitude, including finite truncation.
   resp=np.fft.rfft(real.sum(axis=1),n=65536);actual_db=float(np.max(np.abs(20*np.log10(np.maximum(abs(resp),1e-300)))))
   assert actual_db<1e-6,(fs,lo,hi,actual_db)
   assert db<1e-8
   cut=abs(sosfreqz(ll,worN=[lo],fs=fs)[1][0]);cut_hi=abs(sosfreqz(hl,worN=[hi],fs=fs)[1][0]);err=max(abs(cut-.5),abs(cut_hi-.5));worst_cutoff=max(worst_cutoff,float(err))
   assert err<1e-9
   rows.append([fs,lo,hi,e,actual_db,db,20*np.log10(cut),20*np.log10(cut_hi),np.max(abs(real.sum(axis=1)-x))])
assert off==len(raw)
with (dst/'frequency.csv').open('w') as f:
 w=csv.writer(f);w.writerow(['fs','low_hz','high_hz','max_oracle_error','actual_sum_max_abs_db','analytic_sum_max_abs_db','low_lp_cutoff_db','upper_lp_cutoff_db','sum_vs_dry_max_abs']);w.writerows(rows)
summary={'static_configurations':len(rows),'sample_values_compared':count,'max_sample_error':worst,'max_analytic_sum_abs_db':worst_db,'max_actual_sum_abs_db':max(r[4] for r in rows),'max_cutoff_amplitude_error':worst_cutoff,'example_48k_180_2500':next(r for r in rows if r[:3]==[48000,180,2500])}
(dst/'summary.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2))
