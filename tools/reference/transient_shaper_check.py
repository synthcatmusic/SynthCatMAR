#!/usr/bin/env python3
"""Independent scalar recurrence and automation reference for the transient core."""
import argparse
import csv
import math
import struct
import subprocess


def f32(x):
    return struct.unpack('f', struct.pack('f', x))[0]


def reference(rate):
    # Closed-form linear interpolation of controls rather than incremental ramps.
    duration = round(rate * .020)
    old = target = (6., -4.)
    start = -duration
    changes = {256: (-9., 8.), 1024: (12., -12.), 2048: (0., 0.), 3072: (4., 6.)}
    envelopes = [0., 0., 0.]
    gain = 0.
    decay = [(math.exp(-1 / (rate * a)), math.exp(-1 / (rate * r)))
             for a, r in ((.001, .020), (.030, .020), (.001, .150))]
    smooth = math.exp(-1 / (rate * .001))

    def controls(i):
        u = min(1., max(0., (i - start + 1) / duration))
        return tuple(a * (1 - u) + b * u for a, b in zip(old, target))

    for i in range(4096):
        if i in changes:
            old = controls(i - 1)
            target = changes[i]
            start = i
        left = 0. if i < 256 or i >= 3072 else .5 if i < 1024 else .0625 if i < 2048 else (i % 127 - 63) / 128
        right = -.5 * left
        peak = max(abs(left), abs(right))
        for k, (a, r) in enumerate(decay):
            pole = a if peak > envelopes[k] else r
            envelopes[k] = pole * envelopes[k] + (1 - pole) * peak
            if envelopes[k] < 1e-30:
                envelopes[k] = 0.
        fast, slow_a, slow_r = envelopes
        attack, sustain = controls(i)
        wanted = attack * max(0., fast - slow_a) / (fast + 1e-5)
        wanted += sustain * max(0., slow_r - fast) / (slow_r + 1e-5)
        wanted = min(24., max(-24., wanted))
        gain = smooth * gain + (1 - smooth) * wanted
        if abs(gain) < 1e-12:
            gain = 0.
        linear = 10 ** (gain / 20)
        yield (left, right, fast, slow_a, slow_r, gain, f32(left * linear), f32(right * linear))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary')
    args = p.parse_args()
    rates = (44100, 48000, 88200, 96000, 176400, 192000)
    names = ('left', 'right', 'fast', 'slow_attack', 'slow_release', 'gain_db', 'out_left', 'out_right')
    errors = dict.fromkeys(names, 0.)
    comparisons = 0
    data = subprocess.run([args.binary, '--oracle'], check=True, text=True, capture_output=True).stdout
    rows = iter(csv.DictReader(data.splitlines()))
    for rate in rates:
        for i, expected in enumerate(reference(rate)):
            row = next(rows)
            if int(float(row['rate'])) != rate or int(row['index']) != i:
                raise AssertionError('Unexpected fixture order')
            for k, want in zip(names, expected):
                got = float(row[k])
                error = abs(got - want)
                errors[k] = max(errors[k], error)
                tolerance = 2e-6 if k.startswith('out_') else 2e-10 if k == 'gain_db' else 2e-12
                if not math.isfinite(got) or error > tolerance:
                    raise AssertionError((rate, i, k, got, want, error))
                comparisons += 1
    if next(rows, None) is not None:
        raise AssertionError('Unexpected extra rows')
    print(f'{comparisons} reference comparisons passed')
    for k, v in errors.items():
        print(f'{k}: maximum absolute error {v:.12g}')


if __name__ == '__main__':
    main()
