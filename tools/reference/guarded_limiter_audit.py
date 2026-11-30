"""Independent reconstruction diagnostics on actual guarded limiter output."""
import argparse
import json
import subprocess
import numpy as np
from limiter_peak_audit import linear_up
from limiter_engine_audit import ideal_grid_peak

N = 4099
RATES = (44100,48000,88200,96000,176400,192000)


def fir_peak(x):
    y = linear_up(linear_up(np.pad(x,(0,528)),2,256,3),4,16,8)
    return float(np.max(np.abs(y)))


def db(r):
    return float(20*np.log10(max(r,np.finfo(float).tiny)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe",required=True)
    args = parser.parse_args()
    a = np.loadtxt(subprocess.check_output([args.probe,"--dump"],text=True).splitlines(),delimiter=",")
    assert a.shape == (24*N,8) and np.isfinite(a).all()
    results=[]
    for rate in RATES:
        for mode in range(4):
            q=a[(a[:,0]==rate)&(a[:,1]==mode)]
            assert np.array_equal(q[:,2],np.arange(N))
            target=q[0,3]
            assert np.all(q[:,3]==target)
            ch=1 if mode==0 else 2
            x,y=q[:,4:4+ch],q[:,6:6+ch]
            before=max(fir_peak(x[:,c]) for c in range(ch))
            after=max(fir_peak(y[:,c]) for c in range(ch))
            fft=max(ideal_grid_peak(y[:,c]) for c in range(ch))
            assert after<=target
            results.append(dict(rate=rate,mode=mode,fir_before_db=db(before/target),
                                fir_after_db=db(after/target),fft32_after_db=db(fft/target),
                                rms_change_db=db(np.linalg.norm(y)/np.linalg.norm(x))))
    print(json.dumps(dict(configurations=len(results),frames=len(a),results=results,
                          max_fir_excess_db=max(r["fir_after_db"] for r in results),
                          max_fft32_excess_db=max(r["fft32_after_db"] for r in results),
                          min_rms_change_db=min(r["rms_change_db"] for r in results)),indent=2))


if __name__=="__main__":
    main()
