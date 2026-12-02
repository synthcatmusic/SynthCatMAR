"""Independent frozen response and time-varying sinusoidal reference. Not perceptual tests."""
import argparse
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfreqz
import csv

def ap(fs, cut, w):
    # LR4 sum: squared Butterworth LP + HP. Two compensated splits cascade.
    _,l=sosfreqz(butter(2,cut,fs=fs,output='sos'),worN=w,fs=fs)
    _,h=sosfreqz(butter(2,cut,fs=fs,btype='high',output='sos'),worN=w,fs=fs)
    return l*l+h*h

def db(a): return 20*np.log10(np.maximum(np.abs(a),1e-15))

def main():
    p=argparse.ArgumentParser();p.add_argument('out',type=Path);args=p.parse_args();args.out.mkdir(parents=True,exist_ok=True)
    rows=[]; tones=[]
    for fs in (44100,48000,88200,96000,176400,192000):
        freqs=np.linspace(20,20000,100001)
        for lo in (150,180,475,800):
            for hi in (1500,2500,4750,8000):
                H=ap(fs,lo,freqs)*ap(fs,hi,freqs)
                lin=np.abs((H+1)/2);eq=np.abs((H+1)/np.sqrt(2));j=np.argmin(lin)
                rows.append([fs,lo,hi,float(freqs[j]),float(db(lin[j])),float(db(eq[j])),float(np.max(np.abs(np.abs(H)-1)))])
                for ms in (1,5,20):
                    # Envelopes of a steady complex sinusoid during the transition; phase delay removed.
                    N=round(fs*ms/1000);w=np.arange(1,N+1)/N
                    envelope=(1-w)*H[j]+w
                    equal=np.cos(w*np.pi/2)*H[j]+np.sin(w*np.pi/2)
                    tones.append([fs,lo,hi,ms,float(freqs[j]),float(db(np.min(np.abs(envelope)))),float(db(np.sqrt(np.mean(np.abs(envelope)**2)))),float(db(np.min(np.abs(equal)))),float(db(np.sqrt(np.mean(np.abs(equal)**2))))])
    for filename,header,data in [('frozen.csv','fs,low,high,worst_hz,linear_mid_db,equal_power_mid_db,iir_max_mag_error',rows),('tone_envelopes.csv','fs,low,high,ms,hz,min_linear_db,rms_linear_db,min_equal_power_db,rms_equal_power_db',tones)]:
        with (args.out/filename).open('w',newline='') as f:
            writer=csv.writer(f);writer.writerow(header.split(','));writer.writerows(data)
    default=next(r for r in rows if r[:3]==[48000,180,2500]);print('default frozen:',default)
    print('worst frozen:',min(rows,key=lambda r:r[4]));print('default envelopes:',[r for r in tones if r[:3]==[48000,180,2500]])
    print(len(rows),'frozen responses;',len(tones),'tone-envelope cases')
if __name__=='__main__':main()
