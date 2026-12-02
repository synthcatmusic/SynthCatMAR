"""Offline study: interpolation error vs directly designed FIR at target cutoff.
This does not implement a live filter bank or change the DSP engine."""
import argparse,csv
import numpy as np
from scipy.signal import firwin

def main():
 p=argparse.ArgumentParser();p.add_argument('output');a=p.parse_args();rows=[]
 for fs in (44100,48000,88200,96000,176400,192000):
  m=round(.02*fs);n=1<<18
  def response(fc):
   h=firwin(2*m+1,fc,fs=fs,window='blackman',scale=True)
   return np.fft.rfft(h,n=n)*np.exp(2j*np.pi*np.fft.rfftfreq(n)*m)
  for fc in (150,180,400,750,1500,2500,4000,7500):
   for width in (5,10,15,20,25,30,40,60,100):
    l=response(fc);r=response(fc+width)
    for t in (.25,.5,.75):
     target=fc+t*width;actual=(1-t)*l+t*r;ideal=response(target)
     e=float(np.max(np.abs(actual-ideal)))
     rows.append(dict(fs=fs,anchor_a=fc,spacing_hz=width,blend=t,target_hz=target,max_amplitude_error=e))
 with open(a.output,'w',newline='') as f:
  w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
if __name__=='__main__':main()
