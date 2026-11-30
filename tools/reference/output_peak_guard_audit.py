"""Independent finite-grid guard reconstruction and attenuation diagnostics."""
import argparse
import json
import subprocess
import numpy as np
from limiter_peak_audit import linear_up
from limiter_engine_audit import ideal_grid_peak

TAIL = 528
CEILING = .8912509
TARGET = CEILING*10**(-.2/20)


def reconstruct(x):
    return linear_up(linear_up(np.pad(x, (0, TAIL)), 2, 256, 3), 4, 16, 8)


def reference(x, block):
    n = len(x)
    last = (n-1+block-1)//block
    # Deliberately use whole-record masked arrays and convolution, rather
    # than local-support indexing and streaming stage state in C++.
    weights = np.maximum(0., 1.-np.abs(np.arange(n)[None,:]-np.arange(last+1)[:,None]*block)/block)
    assert np.array_equal(weights.sum(axis=0), np.ones(n))
    budget = np.zeros(((n+TAIL)*8, 2))
    for w in weights:
        for ch in range(2):
            budget[:, ch] += np.abs(reconstruct(x[:,ch]*w))
    caps = []
    for b in range(last+1):
        begin = max(0,b*block-block)
        end = min(n,b*block+block)
        peak = np.max(budget[begin*8:(end+TAIL)*8])
        caps.append(min(1.,TARGET*(1-1e-5)/max(peak,np.finfo(float).tiny)))
    g = np.asarray(caps)@weights
    return (x*g[:,None]).astype(np.float32), g


def peak(x, fn):
    return max(float(np.max(np.abs(fn(x[:,ch])))) for ch in range(2))


def db(x):
    return float(20*np.log10(max(x,np.finfo(float).tiny)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    a = np.loadtxt(subprocess.check_output([args.probe,"--dump"],text=True).splitlines(),delimiter=",")
    assert a.shape == (4*3*4096,8) and np.isfinite(a).all()
    results = []
    for mode in range(4):
        for block in (128,512,1024):
            q = a[(a[:,0]==mode)&(a[:,1]==block)]
            assert np.array_equal(q[:,2],np.arange(4096))
            x,y,g = q[:,3:5],q[:,5:7],q[:,7]
            expected,ref_gain = reference(x,block)
            gain_error = float(np.max(np.abs(g-ref_gain)))
            audio_error = float(np.max(np.abs(y-expected)))
            assert gain_error < 2e-10 and audio_error < 2e-7
            before = peak(x,reconstruct)
            after = peak(y,reconstruct)
            assert after<=TARGET
            if mode==0:
                assert np.array_equal(x,y)
            results.append(dict(mode=mode,block=block,gain_error=gain_error,audio_error=audio_error,
                                fir_before_excess_db=db(before/CEILING),
                                fir_after_excess_db=db(after/CEILING),
                                fft32_after_excess_db=db(peak(y,ideal_grid_peak)/CEILING),
                                rms_change_db=db(np.linalg.norm(y)/np.linalg.norm(x)),
                                minimum_gain_db=db(g.min())))
    print(json.dumps(dict(configurations=len(results),frames=len(a),results=results,
                          max_gain_error=max(r["gain_error"] for r in results),
                          max_audio_error=max(r["audio_error"] for r in results),
                          max_fir_excess_db=max(r["fir_after_excess_db"] for r in results),
                          max_fft32_excess_db=max(r["fft32_after_excess_db"] for r in results),
                          min_rms_change_db=min(r["rms_change_db"] for r in results)),indent=2))


if __name__ == "__main__":
    main()
