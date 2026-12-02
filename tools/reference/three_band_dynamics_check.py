#!/usr/bin/env python3
"""Independent SciPy crossovers and scalar dB-domain dynamics, fixed settings."""
import argparse
import math
import io
import subprocess
import numpy as np
from scipy.signal import firwin, fftconvolve, lfilter

SETTINGS = [(-24., 4., 0., 2., 60., False, 1.),
            (-30., 3., 6., 5., 90., True, .35),
            (-20., 6., 12., .1, 150., False, 0.)]


def gain_reference(x, fs, settings):
    threshold, ratio, knee, attack, release, rms, link = settings
    mag = np.minimum(np.abs(x), 1e6)
    if rms:
        pole = math.exp(-1 / (fs * .03))
        mag = np.sqrt(np.maximum(0., lfilter([1 - pole], [1, -pole], mag**2, axis=0)))
    level = 20 * np.log10(np.clip(mag, 1e-12, 1e6))
    level = np.column_stack((level, np.max(level, axis=1)))
    delta = level - threshold
    target = np.maximum(0., delta)
    if knee:
        within = np.abs(delta) < knee / 2
        target[within] = (delta[within] + knee / 2)**2 / (2 * knee)
    target *= 1 / ratio - 1
    a, r = math.exp(-1000 / (fs * attack)), math.exp(-1000 / (fs * release))
    state = np.zeros(3)
    result = np.empty_like(x)
    for i, wanted in enumerate(target):
        decay = np.where(wanted < state, a, r)
        state = decay * state + (1 - decay) * wanted
        state[np.abs(state) < 1e-12] = 0.
        result[i] = 10 ** (((1 - link) * state[:2] + link * state[2]) / 20)
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary')
    args = p.parse_args()
    count = 0
    errors = np.zeros(3)
    for fs in (44100, 48000, 88200, 96000, 176400, 192000):
        data = subprocess.run([args.binary, '--oracle', str(fs)], text=True, capture_output=True, check=True).stdout
        y = np.loadtxt(io.StringIO(data), delimiter=',', skiprows=1)
        assert y.shape[1] == 20 and np.isfinite(y).all()
        x = y[:, :2]
        d = round(fs * .02)
        low = firwin(2*d+1, 180, window='blackman', fs=fs)
        upper = firwin(2*d+1, 2500, window='blackman', fs=fs)
        delta = np.zeros(2*d+1)
        delta[d] = 1.
        for k, h in enumerate((low, upper-low, delta-upper)):
            h = np.pad(h, (256, 0))
            band = np.stack([fftconvolve(x[:, j], h)[:len(x)] for j in range(2)], axis=1)
            gain = gain_reference(band, fs, SETTINGS[k])
            got = y[:, 2+6*k:8+6*k]
            for i, expected in enumerate((band, band*gain, gain)):
                error = np.max(np.abs(got[:, 2*i:2*i+2]-expected))
                errors[i] = max(errors[i], error)
                assert error < (2e-12 if i == 0 else 2e-9), (fs, k, i, error)
                count += expected.size
    print(f'{count} independent comparisons; max input/output/gain absolute errors {errors}')


if __name__ == '__main__':
    main()
