"""Compare periodic true-peak estimates with the exact peak of synthetic tone banks."""

import numpy as np

PERIOD = 960
POSITIONS = np.arange(17) / 32
# Several coherent bands plus single tones whose sample grid can miss the crest.
BANDS = [(100, 122), (240, 241), (345, 367), (430, 452), (455, 477), (471, 479)]

# label, factor, half length, Kaiser beta, per-phase DC normalization
POLICIES = [
    ("baseline 1x", 1, 0, 0, False),
    ("baseline 2x", 2, 32, 9, False),
    ("baseline 4x", 4, 24, 9, False),
    ("more phases only", 8, 24, 9, True),
    ("4x medium", 4, 48, 3, True),
    ("selected 2x", 2, 64, 3, True),
    ("selected 4x", 4, 80, 3, True),
    ("long 4x, beta 5", 4, 96, 5, True),
    ("long 8x", 8, 80, 3, True),
    ("very long 8x", 8, 128, 5, True),
]


def signals(lower, upper):
    bins = np.arange(lower, upper)
    time = np.arange(PERIOD)[None, :, None] - POSITIONS[:, None, None]
    # At the fractional offset all cosines reach +1. The continuous peak is exactly 1.
    return np.cos(2 * np.pi * time * bins / PERIOD).mean(axis=2)


def estimate_peak(inputs, factor, half_length, beta, normalize_phases):
    sample_peak = np.max(np.abs(inputs), axis=1)
    if factor == 1:
        return sample_peak

    taps = 2 * half_length + 1
    coordinates = np.arange(2 * half_length * factor + 1) / factor - half_length
    prototype = np.sinc(coordinates) * np.kaiser(coordinates.size, beta)
    prototype *= factor / prototype.sum()
    kernels = np.zeros((factor, PERIOD))
    for phase in range(factor):
        coeffs = prototype[phase::factor]
        if normalize_phases:
            coeffs = coeffs / coeffs.sum()
        kernels[phase, :len(coeffs)] = coeffs
    assert taps <= PERIOD

    # Circular convolution gives the steady-state response to the periodic bank.
    spectrum = np.fft.rfft(inputs)[:, None, :] * np.fft.rfft(kernels)[None, :, :]
    samples = np.fft.irfft(spectrum, n=PERIOD)
    peak = np.max(np.abs(samples), axis=(1, 2))
    return np.maximum(sample_peak, peak) if normalize_phases else peak


def macs(factor, half_length, skip_integral):
    if factor == 1:
        return 0
    if skip_integral:
        return (factor - 1) * (2 * half_length)
    return factor * (2 * half_length + 1)


def main():
    banks = [signals(*band) for band in BANDS]
    case = BANDS.index((455, 477))
    print("Frequency bands (Fs units), each expressed as min/max error over 17 phases:")
    print(" ".join(f"{lower / PERIOD:.3f}–{(upper - 1) / PERIOD:.3f}" for lower, upper in BANDS))
    for label, factor, half_length, beta, normalize_phases in POLICIES:
        measurements = [
            20 * np.log10(estimate_peak(x, factor, half_length, beta, normalize_phases)) for x in banks
        ]
        costs = macs(factor, half_length, normalize_phases)
        print(f"{label:19} {costs:4} MAC/sample/ch | original {measurements[case][12]:+.4f} dB | "
              + " ".join(f"{values.min():+.3f}/{values.max():+.3f}" for values in measurements))


if __name__ == "__main__":
    main()
