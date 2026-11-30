"""Independent convolution and analytical peak sweep for experimental Phase 6.1."""
import argparse
import json
import subprocess
import numpy as np


def prototype(factor, half, beta):
    t = np.arange(2*half*factor+1)/factor-half
    h = np.sinc(t)*np.kaiser(t.size, beta)
    for p in range(factor):
        h[p::factor] /= h[p::factor].sum()
    return h


def linear_up(x, factor, half, beta):
    z = np.zeros(len(x)*factor)
    z[::factor] = x
    return np.convolve(z, prototype(factor, half, beta))[:len(z)]


def periodic_up(x, factor, half, beta):
    n = x.shape[1]
    h = prototype(factor, half, beta)
    kernels = np.zeros((factor, n))
    for p in range(factor):
        a = h[p::factor]
        kernels[p, :len(a)] = a
    y = np.fft.irfft(np.fft.rfft(x)[:, None, :]*np.fft.rfft(kernels)[None, :, :], n=n)
    return y.transpose(0, 2, 1).reshape(len(x), n*factor)


def bank(n, lo, hi):
    phase = np.arange(17)[:, None, None]/32
    t = np.arange(n)[None, :, None]-phase
    return np.cos(2*np.pi*t*np.arange(lo, hi)/n).mean(axis=2)


def bounds(y):
    db = 20*np.log10(np.max(np.abs(y), axis=1))
    return [float(db.min()), float(db.max())]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    state = 0x9e3779b9
    x = []
    for _ in range(2048):
        state = (state*1664525+1013904223)&0xffffffff
        x.append(((state>>16)-32768)/32768)
    x = np.pad(np.asarray(x), (0, 528))
    expected = linear_up(linear_up(x, 2, 256, 3), 4, 16, 8).reshape(-1, 8)
    actual = np.loadtxt(subprocess.check_output([args.probe, "--dump"], text=True).splitlines(), delimiter=",")
    assert actual.shape == expected.shape and np.isfinite(actual).all()
    error = float(np.max(np.abs(actual-expected)))
    assert error < 2e-12, error
    results = []
    for n, lo, hi in [(960,100,122),(960,240,241),(960,345,367),(960,430,452),
                      (960,455,477),(960,471,479),(960,1,479),(4096,2040,2048)]:
        x = bank(n, lo, hi)
        result = dict(period=n, bins=[lo,hi-1], legacy4x=bounds(periodic_up(x,4,80,3)),
                      legacy2x=bounds(periodic_up(x,2,64,3)), legacy1x=bounds(x),
                      cascade8x=bounds(periodic_up(periodic_up(x,2,256,3),4,16,8)))
        results.append(result)
    print(json.dumps(dict(samples=int(actual.size), max_sample_error=error, banks=results), indent=2))
    # Extreme-edge 4096 bank is diagnostic only: a finite FIR cannot uniformly
    # reconstruct the unknown continuous signal arbitrarily close to Nyquist.
    assert all(r["cascade8x"][0]>=-.07 and r["cascade8x"][1]<=.03 for r in results[:-1])


if __name__ == "__main__":
    main()
