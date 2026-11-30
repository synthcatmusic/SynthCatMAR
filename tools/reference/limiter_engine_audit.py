"""Independent composite input-peak-controlled engine reference and output diagnostics."""
import argparse
import json
import subprocess
import numpy as np
from limiter_peak_audit import linear_up
from lookahead_gain_audit import reference as scheduled_gain
from limiter_gain_envelope_audit import reference as envelope

RATES = (44100, 48000, 88200, 96000, 176400, 192000)
N = 4096
D = 264


def signal():
    s = 0x9e3779b9
    x = np.empty((N, 2), dtype=np.float32)
    for i in range(N):
        s = (1664525*s+1013904223)&0xffffffff
        x[i, 0] = ((s>>16)-32768)/32768*(2 if i%512<128 else .25)
        s = (1664525*s+1013904223)&0xffffffff
        x[i, 1] = ((s>>16)-32768)/32768*(1.5 if i%701<70 else .125)
    return x


def ceiling_float(db):
    c = 10**(db/20)
    f = np.float32(c)
    return float(np.nextafter(f, np.float32(0)) if float(f)>c else f)


def reconstructed(x):
    return linear_up(linear_up(x, 2, 256, 3), 4, 16, 8)


def ideal_grid_peak(x, factor=32):
    # Diagnostic periodic Fourier interpolation of a finite, guarded record.
    # Split the real Nyquist coefficient between the positive/negative images.
    x = np.pad(x, (1024, 1024))
    if len(x)%2:
        x = np.pad(x, (0, 1))
    spectrum = np.fft.rfft(x)
    spectrum[-1] *= .5
    return float(np.max(np.abs(np.fft.irfft(spectrum, n=len(x)*factor)*factor)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    actual = np.loadtxt(subprocess.check_output([args.probe, "--dump"], text=True).splitlines(), delimiter=",")
    assert np.isfinite(actual).all()
    source = signal()
    start = 0
    results = []
    for rate in RATES:
        for mode in range(3):
            channels = 1 if mode == 0 else 2
            look = (0, int(np.floor(rate*.005+.5)), 4096)[mode]
            db, ms, link = (-1.,-3.,-.3)[mode], (5.,100.,2000.)[mode], (0.,.5,1.)[mode]
            latency = D+look
            total = N+latency+528
            x = np.pad(source[:, :channels], ((0,total-N),(0,0))).astype(float)
            ceiling = ceiling_float(db)
            peak = np.column_stack([np.max(np.abs(reconstructed(x[:,ch]).reshape(-1,8)),axis=1)
                                    for ch in range(channels)])
            caps = np.minimum(1., ceiling/np.maximum(peak, np.finfo(float).tiny))
            g = np.column_stack([scheduled_gain(caps[:,ch],look) for ch in range(channels)])
            if channels == 1:
                g = np.repeat(g,2,axis=1)
            expected_gain = np.ones((total,2))
            expected_gain[latency:] = envelope(g[latency:],rate,ms,link)
            expected_audio = np.zeros((total,2),dtype=np.float32)
            expected_audio[latency:,:channels] = np.clip(x[:total-latency]*expected_gain[latency:,:channels],
                                                        -ceiling,ceiling).astype(np.float32)
            a = actual[start:start+total]
            assert a.shape == (total,8)
            assert np.all(a[:,:2] == [rate,mode])
            assert np.array_equal(a[:,2],np.arange(total))
            assert np.array_equal(a[:,3],np.arange(total)>=latency)
            gain_error = float(np.max(np.abs(a[:,6:]-expected_gain)))
            audio_error = float(np.max(np.abs(a[:,4:6]-expected_audio)))
            assert gain_error < 2e-10 and audio_error < 2e-7
            assert np.max(np.abs(a[:,4:6])) <= ceiling
            # Explicitly diagnostic only: time-varying gain can create new ISP.
            # Measure actual float output, not the predicted input waveform.
            fir_peak = max(float(np.max(np.abs(reconstructed(np.pad(a[:,4+ch],(0,528))))))
                           for ch in range(channels))
            fft_peak = max(ideal_grid_peak(a[:,4+ch]) for ch in range(channels))
            results.append(dict(rate=rate,mode=mode,latency=latency,frames=total,
                                gain_error=gain_error,audio_error=audio_error,
                                fir_output_excess_db=float(20*np.log10(fir_peak/ceiling)),
                                periodic_fft32x_excess_db=float(20*np.log10(fft_peak/ceiling))))
            start += total
    assert start == len(actual)
    print(json.dumps(dict(configurations=len(results),frames=start,
                          max_gain_error=max(r["gain_error"] for r in results),
                          max_audio_error=max(r["audio_error"] for r in results),
                          max_fir_output_excess_db=max(r["fir_output_excess_db"] for r in results),
                          max_periodic_fft32x_excess_db=max(r["periodic_fft32x_excess_db"] for r in results),
                          results=results),indent=2))


if __name__ == "__main__":
    main()
