"""Independent SciPy audit of actual staggered C++ crossover impulse output."""
import argparse, csv, json
from pathlib import Path
import numpy as np
from scipy.signal import firwin

ANCHORS = (((150.,1500.),(800.,8000.)),((180.,2500.),(240.,3500.)))

def db(x): return 20*np.log10(np.maximum(np.abs(x),1e-15))
def ratio_db(x): return 10*np.log10(max(x,1e-30))
def main():
    p=argparse.ArgumentParser();p.add_argument('index');p.add_argument('binary');p.add_argument('output');a=p.parse_args()
    root=Path(a.output);root.mkdir(parents=True,exist_ok=True)
    raw=np.memmap(a.binary,dtype=np.float64,mode='r');offset=0;rows=[];spectra=[];checks=0
    worst=dict(oracle=0.,stereo=0.,reconstruction=0.,symmetry=0.)
    for r in csv.DictReader(open(a.index)):
        fs=int(float(r['fs'])); part=int(r['partition']); d=int(r['delay']); n=int(r['length']); m=d-part; aid=int(r['anchor_set']); lo=float(r['blend_low']); hi=float(r['blend_high']); dynamic=bool(int(r['dynamic']))
        x=raw[offset:offset+n*6].reshape(n,2,3);offset+=n*6
        assert d==round(fs*.02)+part and n==2*m+part+2;checks+=2
        impulse=np.zeros(n);impulse[d]=1.
        filters=np.array([[np.pad(firwin(2*m+1,fc,fs=fs,window='blackman',scale=True),(part,1)) for fc in pair] for pair in ANCHORS[aid]])
        l=np.full(n,lo);h=np.full(n,hi)
        if dynamic:
            # Target setter called before processing sample: first sample is 1/m into ramp.
            for weights,target1,target2 in [(l,1.,.25),(h,.75,1.)]:
                k=d-m//2;weights[k:]=np.minimum(1.,np.arange(1,n-k+1)/m)*target1
                start=weights[d-1];weights[d:]=start+np.minimum(1.,np.arange(1,n-d+1)/m)*(target2-start)
        lower=(1-l)*filters[0,0]+l*filters[1,0]; upper=(1-h)*filters[0,1]+h*filters[1,1]
        ref=np.stack([lower,upper-lower,impulse-upper],axis=1)
        errs={'oracle':float(np.max(np.abs(x-ref[:,None,:]))),'stereo':float(np.max(np.abs(x[:,0]-x[:,1]))),'reconstruction':float(np.max(np.abs(x.sum(axis=2)-impulse[:,None])))}
        for k,v in errs.items():
            assert v<2e-13,(r,k,v);worst[k]=max(worst[k],v);checks+=1
        if dynamic:continue
        ir=x[part:part+2*m+1,0,:].copy()
        sym=float(np.max(np.abs(ir-ir[::-1])));assert sym<2e-13;worst['symmetry']=max(worst['symmetry'],sym);checks+=1
        # Zero-phase responses after removing nominal FIR delay. DC and Nyquist included.
        N=1<<18;f=np.fft.rfftfreq(N,1/fs);H=np.fft.rfft(ir,n=N,axis=0)*np.exp(2j*np.pi*f*m/fs)[:,None]
        assert np.max(np.abs(H.imag))<2e-10;checks+=1
        low=H[:,0].real;upper=1-H[:,2].real
        assert abs(low[0]-1)<2e-13 and abs(upper[0]-1)<2e-13;checks+=2
        # -6 dB nominal crossover midpoint is amplitude 0.5. For interpolated filters this need not be unique.
        for label,weights,t,fc0,fc1 in [('low',low,lo,ANCHORS[aid][0][0],ANCHORS[aid][1][0]),('high',upper,hi,ANCHORS[aid][0][1],ANCHORS[aid][1][1])]:
            mask=(f>=fc0)&(f<=fc1);plateau=mask&(weights>=10**(-7/20))&(weights<=10**(-5/20)); width=float(plateau.sum()*fs/N)
            # 10-90% amplitude transition span, measured across first descent from DC.
            f90=f[np.flatnonzero(weights<=.9)[0]];f10=f[np.flatnonzero(weights<=.1)[0]]
            fmid=np.sqrt(fc0*fc1);mid=float(np.interp(fmid,f,weights));nominal=(1-t)*fc0+t*fc1;actual=float(np.interp(nominal,f,weights))
            rows.append(dict(fs=fs,partition=part,anchor_set=aid,low_blend=lo,high_blend=hi,crossover=label,blend=t,anchor_a=fc0,anchor_b=fc1,plateau_hz=width,transition_90_10_hz=float(f10-f90),midpoint_db=float(db(mid)),nominal_linear_hz=nominal,amplitude_at_nominal_db=float(db(actual))))
        # Equal band gain exactly reconstructs. With unequal gains, quantify pre-centre energy.
        for name,g in [('low',[1,0,0]),('mid',[0,1,0]),('high',[0,0,1]),('equal',[1,1,1]),('low_plus_6dB',[10**(.3),1,1]),('mid_minus_6dB',[1,10**(-.3),1])]:
            y=ir@np.array(g);total=np.dot(y,y);pre=np.dot(y[:m],y[:m]);post=np.dot(y[m+1:],y[m+1:]);assert abs(pre-post)<2e-13;checks+=1
            # peak vs main centre, and energy outside the nearest 5 ms before centre
            span=round(fs*.005); peak=float(np.max(np.abs(y[:m]))); early=float(np.dot(y[:m-span],y[:m-span]));
            spectra.append(dict(fs=fs,partition=part,anchor_set=aid,low_blend=lo,high_blend=hi,configuration=name,pre_energy_percent=float(100*pre/total),pre_peak_dbfs=float(db(peak)),pre_peak_relative_db=float(db(peak/max(abs(y[m]),1e-15))),pre_energy_earlier_than_5ms_percent=float(100*early/total),centre=float(y[m])))
    assert offset==raw.size;checks+=1
    for name,data in [('frequency.csv',rows),('ringing.csv',spectra)]:
        with open(root/name,'w',newline='') as stream:
            w=csv.DictWriter(stream,fieldnames=data[0].keys());w.writeheader();w.writerows(data)
    summary=dict(cases=252,static_cases=len(spectra)//6,dynamic_cases=252-len(spectra)//6,scalar_assertions=checks,band_sample_comparisons=int(raw.size),max_errors=worst)
    (root/'summary.json').write_text(json.dumps(summary,indent=2)+'\n');print(json.dumps(summary,indent=2))
if __name__=='__main__':main()
