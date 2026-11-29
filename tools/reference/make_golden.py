#!/usr/bin/env python3
"""Independent reference implementation used to generate Source/Tests/ReferenceData.h.

 * K-weighting: the 48 kHz coefficient table printed in ITU-R BS.1770 (scipy.signal.lfilter, float64).
   For other sample rates the same analogue prototype used by the C++ code is used (the design formula
   reproduces the 48 kHz table to 1e-15, see kweight_check.py).
 * Gating blocks, integrated loudness: BS.1770 / EBU Tech 3341 section 2.3 (all blocks stored, exact thresholds).
 * Loudness range: literal port of the MATLAB reference in EBU Tech 3342 section 5.
 * True peak: ideal band-limited interpolation (FFT resampling) of periodic test signals.
 * pyloudnorm (third-party) is reported as a cross-check only: its RLB filter deviates ~0.04 dB from the table.
Run:  python3 tools/reference/make_golden.py > Source/Tests/ReferenceData.h
"""
import math, sys
import numpy as np
import scipy.signal as sg
import scipy.signal as sig
import pyloudnorm as pyln

OFFSET = -0.691

def kcoeffs(fs):
    if abs(fs - 48000.0) < 1e-9:     # official table
        return ([1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585]), \
               ([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621])
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = math.tan(math.pi*f0/fs); Vh = 10**(G/20); Vb = Vh**0.4996667741545416; a0 = 1 + K/Q + K*K
    s1 = ([(Vh + Vb*K/Q + K*K)/a0, 2*(K*K - Vh)/a0, (Vh - Vb*K/Q + K*K)/a0], [1.0, 2*(K*K - 1)/a0, (1 - K/Q + K*K)/a0])
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = math.tan(math.pi*f0/fs); a0 = 1 + K/Q + K*K
    return s1, ([1.0, -2.0, 1.0], [1.0, 2*(K*K - 1)/a0, (1 - K/Q + K*K)/a0])

def kweight(x, fs):
    s1, s2 = kcoeffs(fs)
    y = sg.lfilter(s1[0], s1[1], x, axis=0)
    return sg.lfilter(s2[0], s2[1], y, axis=0)

def lufs(z):
    return OFFSET + 10*np.log10(z) if z > 0 else -np.inf

def program_signal(fs, segments, mono=False):
    n_total = int(round(sum(d for d, _ in segments) * fs))
    t = np.arange(n_total, dtype=np.float64) / fs
    ends = np.cumsum([d for d, _ in segments]); amp = np.empty(n_total)
    start = 0.0
    for (d, db), end in zip(segments, ends):
        amp[(t >= start) & (t < end)] = 10**(db/20); start = end
    Lt = [(220.0, 0.6, 0.0), (1234.5, 0.3, 0.5), (7000.0, 0.1, 1.1)]
    Rt = [(330.0, 0.5, 0.3), (2345.0, 0.4, 0.0), (11000.0, 0.1, 0.7)]
    L = amp * sum(a*np.sin(2*np.pi*f*t + p) for f, a, p in Lt)
    R = 0.9 * amp * sum(a*np.sin(2*np.pi*f*t + p) for f, a, p in Rt)
    x = np.stack([L, R], axis=1) if not mono else L[:, None]
    return x.astype(np.float32).astype(np.float64)

def analyse(x, fs):
    slice_len = int(round(0.01*fs)); n_slices = x.shape[0] // slice_len
    y = kweight(x, fs)
    k_e = (y[:n_slices*slice_len]**2).reshape(n_slices, slice_len, -1).sum(axis=1)       # [slice, ch]
    r_e = (x[:n_slices*slice_len]**2).reshape(n_slices, slice_len, -1).sum(axis=1)
    pk = np.abs(x[:n_slices*slice_len]).reshape(n_slices, slice_len, -1).max(axis=(1, 2))
    def win_z(end, n):  # window of n slices ending at slice index `end` (exclusive)
        return (k_e[end-n:end].sum(axis=0) / (n*slice_len)).sum()
    out = {"slice_len": slice_len, "n_slices": n_slices}
    # gating blocks every 10 slices from slice 40
    blocks = np.array([win_z(e, 40) for e in range(40, n_slices+1, 10)])
    lk = np.array([lufs(z) for z in blocks])
    ab = blocks[lk > -70]
    if len(ab):
        thr = lufs(ab.mean()) - 10
        rel = blocks[(lk > -70) & (lk > thr)]
        out["integrated"] = lufs(rel.mean())
    # short-term every 10 slices from slice 300 ; LRA per Tech 3342 MATLAB
    st = np.array([lufs(win_z(e, 300)) for e in range(300, n_slices+1, 10)])
    absg = st[st >= -70]
    power = (10**(absg/10)).sum()/len(absg)
    relg = absg[absg >= 10*np.log10(power) - 20]
    n = len(relg); srt = np.sort(relg)
    lo = srt[int(math.floor((n-1)*10/100 + 1 + 0.5)) - 1]; hi = srt[int(math.floor((n-1)*95/100 + 1 + 0.5)) - 1]
    out["lra"] = hi - lo
    # momentary / short-term / rms / peaks at the end of the stream and at probe times
    def at(end):
        d = {}
        d["momentary"] = lufs(win_z(end, 40)) if end >= 40 else None
        d["short_term"] = lufs(win_z(end, 300)) if end >= 300 else None
        if end >= 40:
            d["rms400_db"] = [10*np.log10(r_e[end-40:end, c].sum()/(40*slice_len)) for c in range(x.shape[1])]
        if end >= 300:
            ms = np.mean([r_e[end-300:end, c].sum()/(300*slice_len) for c in range(x.shape[1])])
            d["rms3s_db"] = 10*np.log10(ms)
            d["peak3s_db"] = 20*np.log10(pk[end-300:end].max())
        return d
    out["at"] = at
    out["rms_integrated_db"] = 10*np.log10(np.mean([r_e[:, c].sum()/(n_slices*slice_len) for c in range(x.shape[1])]))
    out["peak_db"] = 20*np.log10(np.abs(x[:n_slices*slice_len]).max())
    allk = np.array([lufs(win_z(e, 40)) for e in range(40, n_slices+1)])
    allst = np.array([lufs(win_z(e, 300)) for e in range(300, n_slices+1)])
    out["max_m"] = allk.max(); out["max_s"] = allst.max()
    return out

def fft_true_peak_db(x, factor=4):
    y = sg.resample(x, len(x)*factor)            # ideal band-limited interpolation for periodic input
    return 20*np.log10(np.abs(y).max())

def f(v): return "%.9f" % v

def main():
    segments = [(10, -60.0), (15, -30.0), (20, -18.0), (15, -24.0), (10, -45.0), (20, -15.0)]   # 90 s
    print("// GENERATED by tools/reference/make_golden.py - do not edit by hand.")
    print("// Independent NumPy/SciPy implementation of ITU-R BS.1770 gating, EBU Tech 3341 windows and the")
    print("// EBU Tech 3342 MATLAB loudness-range reference (see that script for details).")
    print("#pragma once\n\nnamespace synthcat::test::reference\n{")
    print("    // 'program' test signal: segments {duration s, level dBFS}")
    print("    struct Segment { double seconds, levelDb; };")
    print("    inline constexpr Segment kProgramSegments[] = { " + ", ".join("{ %s, %s }" % (f(d), f(l)) for d, l in segments) + " };")
    print("    struct ProgramResult { double sampleRate; double integrated, lra, maxMomentary, maxShortTerm, rmsIntegratedDb, peakDb;")
    print("                           double momentary75, shortTerm75, rms400L75, rms400R75, rms3s75, peak3s75, pyloudnormIntegrated; };")
    rows = []
    for fs in (44100.0, 48000.0, 96000.0):
        x = program_signal(fs, segments)
        a = analyse(x, fs)
        end75 = int(round(75.0*100))
        d = a["at"](end75)
        pyl = pyln.Meter(int(fs)).integrated_loudness(x.astype(np.float32).astype(np.float64))
        rows.append("        { %s, %s, %s, %s, %s, %s, %s,\n          %s, %s, %s, %s, %s, %s, %s }" % (
            f(fs), f(a["integrated"]), f(a["lra"]), f(a["max_m"]), f(a["max_s"]), f(a["rms_integrated_db"]), f(a["peak_db"]),
            f(d["momentary"]), f(d["short_term"]), f(d["rms400_db"][0]), f(d["rms400_db"][1]), f(d["rms3s_db"]), f(d["peak3s_db"]), f(pyl)))
    print("    inline constexpr ProgramResult kProgramResults[] = {\n" + ",\n".join(rows) + " };")

    # mono variant of the 48 kHz program signal (single centre channel)
    x = program_signal(48000.0, segments, mono=True); a = analyse(x, 48000.0)
    print("    inline constexpr double kProgramMono48kIntegrated = %s;" % f(a["integrated"]))
    print("    inline constexpr double kProgramMono48kLra = %s;" % f(a["lra"]))

    # true peak references: periodic signals, ideal interpolation
    fs = 48000.0; N = 4800; n = np.arange(N)
    cases = [("tpFs4Phase45Amp1", 1.0*np.sin(2*np.pi*(fs/4)/fs*n + math.radians(45))),
             ("tp17760Hz", 0.9*np.sin(2*np.pi*17760.0/fs*n + 0.3)),
             ("tp9600Hz", 0.8*np.sin(2*np.pi*9600.0/fs*n + 1.0)),
             ("tpTwoTone", 0.45*np.sin(2*np.pi*14400.0/fs*n + 0.2) + 0.45*np.sin(2*np.pi*19200.0/fs*n + 2.0))]
    for name, s in cases:
        s32 = s.astype(np.float32).astype(np.float64)
        print("    inline constexpr double k%s_SamplePeakDb = %s;" % (name, f(20*np.log10(np.abs(s32).max()))))
        print("    inline constexpr double k%s_TruePeakDb = %s;" % (name, f(fft_true_peak_db(s32))))
    print("}")

main()
