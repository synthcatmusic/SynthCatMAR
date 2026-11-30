"""Independent lookahead scheduler reference: sliding minima and direct convolution."""
import argparse
import json
import subprocess
import numpy as np
from numpy.lib.stride_tricks import sliding_window_view

LENGTHS = (0, 1, 7, 64, 240, 1024, 4096)
N = 12000


def caps():
    x = np.ones(N)
    s = 0x9e3779b9
    for i in range(N):
        s = (s*1664525+1013904223)&0xffffffff
        if i%11 == 0:
            x[i] = (s>>16)/65535
        if i%997 == 0:
            x[i] = 0
    return x


def reference(x, lookahead):
    width = lookahead+1
    padded = np.pad(x, (lookahead, 0), constant_values=1)
    minima = sliding_window_view(padded, width).min(axis=1)
    gain = np.convolve(np.pad(minima, (lookahead, 0), constant_values=1),
                       np.ones(width)/width, mode="valid")
    # Same exact cap constraint, only for finite-precision roundoff.
    return np.minimum(np.maximum(gain, 0), padded[:len(x)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    out = subprocess.check_output([args.probe, "--dump"], text=True)
    actual = np.loadtxt(out.splitlines(), delimiter=",")
    assert actual.shape == (N*len(LENGTHS), 3) and np.isfinite(actual).all()
    x = caps()
    rows = []
    for i, l in enumerate(LENGTHS):
        a = actual[i*N:(i+1)*N]
        assert np.all(a[:, 0] == l)
        assert np.array_equal(a[:, 2], np.arange(N)>=l)
        expected = reference(x, l)
        error = float(np.max(np.abs(a[:, 1]-expected)))
        violations = int(np.count_nonzero(a[l:, 1] > x[:N-l]))
        assert error < 2e-12 and violations == 0
        rows.append(dict(lookahead=l, max_error=error, cap_violations=violations))
    print(json.dumps(dict(samples=N*len(LENGTHS), results=rows,
                          max_error=max(r["max_error"] for r in rows)), indent=2))


if __name__ == "__main__":
    main()
