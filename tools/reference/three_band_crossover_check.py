#!/usr/bin/env python3
"""Independent SciPy FIR design, convolution and complex response reference."""
import argparse
import csv
import io
import subprocess
import numpy as np
from scipy.signal import firwin, fftconvolve, freqz


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary')
    p.add_argument('--csv', required=True)
    args = p.parse_args()
    count = 0
    max_error = 0.
    rows = []
    for fs in (44100, 48000, 88200, 96000, 176400, 192000):
        m = round(fs * .020)
        for lo, hi in ((150, 1500), (180, 2500), (800, 8000)):
            data = subprocess.run([args.binary, str(fs), str(lo), str(hi)], check=True, text=True, capture_output=True).stdout
            y = np.loadtxt(io.StringIO(data), delimiter=',', skiprows=1)
            assert y.shape == (4*m+513, 4) and np.isfinite(y).all()
            x = y[:, 0]
            a = firwin(2*m+1, lo, fs=fs, window='blackman')
            b = firwin(2*m+1, hi, fs=fs, window='blackman')
            delta = np.zeros(2*m+1)
            delta[m] = 1.
            kernels = np.array([a, b-a, delta-b])
            ref = np.stack([fftconvolve(x, h)[:len(x)] for h in kernels], axis=1)
            error = float(np.max(np.abs(y[:, 1:]-ref)))
            assert error < 2e-12, (fs, lo, hi, error)
            max_error = max(max_error, error)
            count += ref.size
            impulse = y[:2*m+1, 1:].T
            assert np.max(np.abs(impulse - impulse[:, ::-1])) < 2e-15
            # Use a fixed dense grid, exact cutoffs separately.
            f = np.linspace(0., fs/2, 131073)
            # FFT of measured impulse, including Nyquist.
            response = np.fft.rfft(impulse, n=262144, axis=1)
            corrected = response * np.exp(2j*np.pi*f*m/fs)
            phase_err = float(np.max(np.abs(corrected.imag)))
            flat_err = float(np.max(np.abs(corrected.sum(axis=0)-1.)))
            assert phase_err < 2e-11 and flat_err < 2e-11
            _, cut_a = freqz(impulse[0], worN=[lo], fs=fs)
            _, cut_b = freqz(impulse[0]+impulse[1], worN=[hi], fs=fs)
            cut_lo, cut_hi = 20*np.log10(abs(cut_a[0])), 20*np.log10(abs(cut_b[0]))
            assert abs(cut_lo+6.020599913)<.03 and abs(cut_hi+6.020599913)<.03
            stop_low = 20*np.log10(np.max(np.abs(response[0, f>=lo+150])))
            stop_high = 20*np.log10(np.max(np.abs(response[2, f<=hi-150])))
            stop_mid = 20*np.log10(np.max(np.abs(response[1, (f<=lo-150)|(f>=hi+150)])))
            assert max(stop_low, stop_high, stop_mid)<-60.
            rows.append(dict(rate=fs, lower_hz=lo, upper_hz=hi, latency_samples=m,
                             sample_error=error, symmetry_error=float(np.max(np.abs(impulse-impulse[:, ::-1]))),
                             phase_corrected_imag=phase_err, sum_error=flat_err, low_cut_db=cut_lo,
                             upper_cut_db=cut_hi, low_stop_db=stop_low, mid_stop_db=stop_mid, high_stop_db=stop_high))
    with open(args.csv, 'w', newline='') as out:
        writer = csv.DictWriter(out, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print(f'{count} SciPy sample comparisons passed, max absolute error {max_error:.12g}')
    print('Worst sum error:', max(r['sum_error'] for r in rows))
    print('Worst phase-corrected imaginary:', max(r['phase_corrected_imag'] for r in rows))
    print('Worst stopband dB:', max(max(r['low_stop_db'], r['mid_stop_db'], r['high_stop_db']) for r in rows))


if __name__ == '__main__':
    main()
