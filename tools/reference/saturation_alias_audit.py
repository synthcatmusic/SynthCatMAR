"""Independent rate/frequency/amplitude sweep against the streaming implementation.

Only the raw fixed-factor nonlinear FIR kernel is tested here.  The spectral
residual excludes DC and in-band integer harmonics; folded components can share
those bins, so this is not total alias energy or a certified rejection bound.
"""
import argparse
import csv
import json
import subprocess
from pathlib import Path
import numpy as np
from saturation_oversampling_reference import process, shape

N, WARM = 2048, 512
RATES = (44100, 48000, 88200, 96000, 176400, 192000)
TOLERANCE = 2e-10


def matrix():
    for rate in RATES:
        for model in range(4):
            for stages in (1, 2, 3):
                for hz in (997, 6000, 17000, rate*45//100):
                    for amplitude in (.1, .5, 2.):
                        yield rate, model, stages, (N*hz+rate//2)//rate, amplitude


def residual_rms(y, bin_index):
    z = np.fft.rfft(y)
    z[::bin_index] = 0
    # Parseval for an even-length real transform; Nyquist is not doubled.
    return float(np.sqrt(2*np.sum(np.abs(z[1:-1])**2)+abs(z[-1])**2)/N)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    cases = list(matrix())
    stream = subprocess.run([str(args.probe.resolve())], check=True,
                            stdout=subprocess.PIPE, timeout=300).stdout
    data = np.frombuffer(stream, dtype="<f8")
    if len(data) != len(cases)*N or not np.isfinite(data).all():
        raise RuntimeError("Unexpected or nonfinite C++ sample stream")
    data = data.reshape(len(cases), N)
    indices = np.arange(N+WARM, dtype=np.float64)
    rows = []
    for (rate, model, stages, bin_index, amplitude), actual in zip(cases, data):
        x = amplitude*np.sin(2*np.pi*bin_index*indices/N)
        expected = process(x, stages, model)[WARM:]
        if not np.isfinite(expected).all():
            raise RuntimeError("Nonfinite independent reference")
        error = float(np.max(np.abs(actual-expected)))
        raw = shape(x, model)[WARM:]
        rows.append(dict(rate_hz=rate, model=model, factor=2**stages,
                         frequency_hz=rate*bin_index/N, amplitude=amplitude,
                         max_sample_error=error,
                         residual_rms=residual_rms(actual, bin_index),
                         raw_residual_rms=residual_rms(raw, bin_index)))
    with (args.output/"alias_sweep.csv").open("w", newline="", encoding="utf-8") as out:
        writer=csv.DictWriter(out, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    worst=max(rows,key=lambda r:r["max_sample_error"])
    summary=dict(cases=len(rows), samples=len(rows)*N,
                 tolerance=TOLERANCE, max_sample_error=worst["max_sample_error"],
                 worst_case=worst,
                 cases_exceeding_tolerance=sum(r["max_sample_error"]>TOLERANCE for r in rows),
                 residual_by_factor={str(f):dict(
                     worst_rms=max(r["residual_rms"] for r in rows if r["factor"]==f),
                     cases_lower_than_raw=sum(r["residual_rms"]<r["raw_residual_rms"]
                                             for r in rows if r["factor"]==f))
                     for f in (2,4,8)})
    (args.output/"summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    print(json.dumps(summary,indent=2),flush=True)
    if summary["cases_exceeding_tolerance"]:
        raise SystemExit("Streaming kernel differs from independent convolution")


if __name__=="__main__":
    main()
