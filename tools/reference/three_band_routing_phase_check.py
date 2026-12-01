"""Independent static transfer analysis: LR4 sum and raw vs matched dry.
Does not model time-varying filter state or compressor modulation.
"""
import csv
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfreqz

out=Path(__file__).resolve().parents[2]/'logs-g1'/'phase-analysis.csv'
out.parent.mkdir(exist_ok=True)
rows=[]
for fs in (44100,48000,88200,96000,176400,192000):
    f=np.geomspace(20,min(20000,fs*.499),32768)
    def split(fc):
        _,lo=sosfreqz(butter(2,fc,fs=fs,output='sos'),worN=f,fs=fs)
        _,hi=sosfreqz(butter(2,fc,fs=fs,btype='high',output='sos'),worN=f,fs=fs)
        return lo**2,hi**2
    for low,high in ((150,1500),(180,2500),(800,8000)):
        l,h=split(low); ll,hh=split(high)
        bands=np.array([l*(ll+hh),h*ll,h*hh]); total=bands.sum(axis=0)
        raw=.5+.5*total; matched=.5*total+.5*total
        pos=np.argmin(abs(raw))
        rows.append(dict(fs=fs,low=low,high=high,max_sum_amplitude_error=np.max(abs(abs(total)-1)),max_matched_amplitude_error=np.max(abs(abs(matched)-1)),raw_half_min_db=20*np.log10(abs(raw[pos])),raw_half_min_hz=f[pos]))
with out.open('w',newline='') as fp:
    w=csv.DictWriter(fp,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
print(f'{len(rows)} static configurations; {len(rows)*len(f)} frequency samples')
print('max magnitude error',max(r['max_sum_amplitude_error'] for r in rows))
print('48k default',next(r for r in rows if r['fs']==48000 and r['low']==180))
