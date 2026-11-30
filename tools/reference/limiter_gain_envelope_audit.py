"""Independent recurrence for limiter release and stereo link."""
import argparse
import json
import subprocess
import numpy as np

RATES = (44100, 48000, 88200, 96000, 176400, 192000)
RELEASES = (5, 100, 2000)
LINKS = (0, .5, 1)
N = 4096


def caps():
    x = np.ones((N, 2))
    s = 0x9e3779b9
    for i in range(N):
        s = (1664525*s+1013904223)&0xffffffff
        if i%23 == 0:
            x[i, 0] = (s>>16)/65535
        s = (1664525*s+1013904223)&0xffffffff
        if i%31 == 0:
            x[i, 1] = (s>>16)/65535
        if i%997 == 0:
            x[i, 0] = 0
        if i%719 == 0:
            x[i, 1] = 0
    return x


def reference(x, rate, ms, link):
    decay = np.exp(-1000/(rate*ms))
    env = np.ones(2)
    result = np.empty_like(x)
    for i, cap in enumerate(x):
        # Equivalent recurrence in decay form, independent of expm1 and
        # delta update used in the production implementation.
        env = np.minimum(cap, decay*env+(1-decay)*cap)
        result[i] = (1-link)*env+link*np.min(env)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    actual = np.loadtxt(subprocess.check_output([args.probe, "--dump"], text=True).splitlines(), delimiter=",")
    configs = [(r, m, l) for r in RATES for m in RELEASES for l in LINKS]
    assert actual.shape == (N*len(configs), 5) and np.isfinite(actual).all()
    x = caps()
    max_error = 0.
    for i, (rate, ms, link) in enumerate(configs):
        a = actual[i*N:(i+1)*N]
        assert np.all(a[:, :3] == [rate, ms, link])
        assert np.all(a[:, 3:] >= 0) and np.all(a[:, 3:] <= x)
        if link == 1:
            assert np.array_equal(a[:, 3], a[:, 4])
        error = float(np.max(np.abs(a[:, 3:]-reference(x, rate, ms, link))))
        assert error < 2e-11, (rate, ms, link, error)
        max_error = max(max_error, error)
    print(json.dumps(dict(configurations=len(configs), channel_gain_values=2*N*len(configs),
                          max_error=max_error, cap_violations=0), indent=2))


if __name__ == "__main__":
    main()
