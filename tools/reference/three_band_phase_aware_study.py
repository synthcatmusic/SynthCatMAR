"""Offline WOLA polar interpolation on actual engine outputs; not real-time code.
All transforms use centered frames, sqrt periodic Hann and explicit normalization.
No claim of perfect reconstruction for arbitrary time-varying spectral edits.
"""
import argparse, csv, subprocess, tempfile
from pathlib import Path
import numpy as np
from scipy.signal import hilbert, butter, sosfreqz
from scipy.fft import rfft, irfft

RATES=(44100,48000,88200,96000,176400,192000)

def wola(a,b,w,n,polar):
    hop=n//8
    win=np.sqrt(np.hanning(n+1)[:-1])[:,None]
    pad=n
    aa=np.pad(a,((pad,pad+n),(0,0)));bb=np.pad(b,((pad,pad+n),(0,0)))
    out=np.zeros_like(aa);norm=np.zeros(len(aa))
    for i in range(0,len(aa)-n+1,hop):
        t=w[np.clip(i+n//2-pad,0,len(w)-1)]
        if t==0:z=aa[i:i+n]*win
        elif t==1:z=bb[i:i+n]*win
        else:
            A=rfft(aa[i:i+n]*win,axis=0);B=rfft(bb[i:i+n]*win,axis=0)
            if polar:
                # Shortest arc, per channel. When one endpoint is negligible,
                # use the phase of the non-negligible endpoint. DC/Nyquist real.
                ma=np.abs(A);mb=np.abs(B)
                phase=np.angle(A);delta=np.angle(B*np.conj(A))
                phase=np.where(ma<1e-12,np.angle(B),phase)
                delta=np.where((ma<1e-12)|(mb<1e-12),0.,delta)
                C=((1-t)*ma+t*mb)*np.exp(1j*(phase+t*delta))
                C[[0,-1]]=((1-t)*A+t*B)[[0,-1]].real
            else:C=(1-t)*A+t*B
            z=irfft(C,n=n,axis=0)
        out[i:i+n]+=z*win;norm[i:i+n]+=win[:,0]**2
    sl=slice(pad,pad+len(w));return out[sl]/norm[sl,None]

def worst_hz(fs):
    f=np.linspace(1500,8000,200001);H=np.ones(len(f),complex)
    for c in (180,2500):
        _,l=sosfreqz(butter(2,c,fs=fs,output='sos'),worN=f,fs=fs)
        _,h=sosfreqz(butter(2,c,fs=fs,btype='high',output='sos'),worN=f,fs=fs)
        H*=l*l+h*h
    return f[np.argmin(abs(1+H))]

def db(x):return float(20*np.log10(max(float(x),1e-15)))
def rms(x):return float(np.sqrt(np.mean(x*x)))

def main():
    p=argparse.ArgumentParser();p.add_argument('probe',type=Path);p.add_argument('output',type=Path);args=p.parse_args()
    rows=[];checks=0;endpoint_error=0.;mono_error=0.;identity_error=0.
    with tempfile.TemporaryDirectory() as td:
        for fs in RATES:
            hz=worst_hz(fs)
            for kind in range(6):
                fn=Path(td)/'probe.bin';subprocess.run([str(args.probe.resolve()),str(fs),str(hz),str(kind),str(fn)],check=True)
                data=np.fromfile(fn,dtype=np.float32).reshape(-1,6).astype(float);a=data[:,2:4];b=data[:,4:6];N=len(a);start=round(fs*.3);length=int(fs*.005+.5)
                for reverse in (False,True):
                    if reverse:a,b=b,a
                    w=np.clip((np.arange(N)-start+1)/length,0.,1.);lin=a*(1-w[:,None])+b*w[:,None]
                    for n in (256,512,1024):
                        # Restrict FFT computation to a region around transition, with steady padding.
                        left=((start-3*n)//(n//8))*(n//8);right=start+length+3*n;offset=start-left
                        aa,bb,ww=a[left:right],b[left:right],w[left:right]
                        polar=wola(aa,bb,ww,n,True);control=wola(aa,bb,ww,n,False)
                        ident=wola(aa,aa,ww,n,True)
                        ident_err=float(np.max(abs(ident-aa)));identity_error=max(identity_error,ident_err)
                        assert ident_err<1e-10;checks+=1
                        for name,y in [('linear',lin[left:right]),('wola_linear',control),('wola_polar',polar)]:
                            assert np.isfinite(y).all();checks+=1
                            err=max(np.max(abs(y[:n]-aa[:n])),np.max(abs(y[-n:]-bb[-n:])))
                            endpoint_error=max(endpoint_error,float(err));assert err<1e-10;checks+=1
                            if kind in (0,3):
                                mono=float(np.max(abs(y[:,0]-y[:,1])));mono_error=max(mono_error,mono);assert mono<1e-10;checks+=1
                            core=slice(offset,offset+length);extent=slice(offset-n,offset+length+n)
                            seg=y[core];pre=aa[:n];post=bb[-n:]
                            base=max(rms(pre),rms(post),1e-15)
                            # Hilbert envelope is a diagnostic on steady sinusoidal cases only.
                            env_min=env_rms=phase_dev=np.nan
                            if kind in (0,3):
                                # Use entire record with candidate substituted into local region, avoiding short-segment Hilbert edges.
                                full=lin.copy();full[left:right]=y;an=hilbert(full[:,0]);env=abs(an[start:start+length]);ref=.5*(np.median(abs(an[start-4*n:start-3*n]))+np.median(abs(an[start+length+3*n:start+length+4*n])))
                                env_min=db(np.min(env)/ref);env_rms=db(np.sqrt(np.mean(env**2))/ref)
                                inst=np.diff(np.unwrap(np.angle(an)))*fs/(2*np.pi);phase_dev=float(np.max(abs(inst[start:start+length-1]-hz)))
                            peak=max(np.max(abs(aa[extent])),np.max(abs(bb[extent])),1e-15)
                            rows.append(dict(fs=fs,kind=kind,reverse=int(reverse),fft=n,method=name,hz=hz,min_envelope_db=env_min,rms_envelope_db=env_rms,max_inst_freq_deviation_hz=phase_dev,transition_rms_db=db(rms(seg)/base),peak_ratio_db=db(np.max(abs(y[extent]))/peak),max_step=float(np.max(abs(np.diff(y[extent],axis=0))))))
    args.output.parent.mkdir(exist_ok=True,parents=True)
    with args.output.open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0]);writer.writeheader();writer.writerows(rows)
    print(f'{len(rows)} measurement rows, {checks} assertions; endpoint max {endpoint_error:.3g}; identity max {identity_error:.3g}; mono max {mono_error:.3g}')
    for n in (256,512,1024):
        for method in ('linear','wola_linear','wola_polar'):
            q=[r for r in rows if r['fft']==n and r['method']==method and r['kind']==0]
            print(n,method,'neutral tone min envelope worst/median dB',min(r['min_envelope_db'] for r in q),np.median([r['min_envelope_db'] for r in q]),'RMS median dB',np.median([r['rms_envelope_db'] for r in q]),'max inst freq deviation Hz',max(r['max_inst_freq_deviation_hz'] for r in q))
    for r in rows:
        if r['fs']==48000 and r['kind']==0 and not r['reverse'] and r['fft']==512:print('48k default',r)
if __name__=='__main__':main()
