"""Independent batch convolution reference; no C++ or streaming-ring dependency."""
import numpy as np


def halfband():
    n = np.arange(-64, 65)
    h = .5 * np.sinc(n / 2) * np.kaiser(129, 9)
    h[n % 2 == 0] = 0
    h[64] = .5
    h[n % 2 != 0] *= .5 / h[n % 2 != 0].sum()
    return h


def shape(x, model):
    x = np.clip(x, -32, 32)
    if model == 0:
        b = np.arctanh(.35)
        return (np.tanh(x + b) - .35) / (1 - .35**2)
    if model == 1:
        return np.arctan(x)
    if model == 2:
        return .65*x/np.sqrt(1+4*x*x) + .35*x/np.sqrt(1+.25*x*x)
    return x / (1+x**4)**.25


def process(x, stages, model=None):
    h = halfband()
    for _ in range(stages):
        z = np.zeros(2 * len(x))
        z[::2] = x
        x = np.convolve(z, 2*h)[:len(z)]
    if model is not None:
        x = shape(x, model)
    for _ in range(stages):
        x = np.convolve(x, h)[:len(x):2]
    return x


def main():
    n = 4096
    x = 2*np.sin(2*np.pi*7*np.arange(n+512)/48)
    # Coherent 7 kHz at 48 kHz: use 4032 samples (84 periods of 48 samples).
    # 13 kHz is a folded fifth harmonic; higher orders may share that bin.
    indices = np.arange(4032)
    def binamp(y):
        return abs(2*np.mean(y[512:512+len(indices)]*np.exp(-2j*np.pi*13*indices/48)))
    for m in range(4):
        print(m, [20*np.log10(max(binamp(process(x,s,m)),1e-30)) for s in range(4)])
    impulse = np.zeros(512); impulse[0] = 1
    for s in (1,2,3):
        y = process(impulse,s)
        print('latency', s, np.argmax(abs(y)), 'DC',sum(y))
    # Selected deterministic reference samples for nonlinear streaming tests.
    x = .8*np.sin(.137*np.arange(384)) + .3*np.cos(.391*np.arange(384))
    print('golden rows:')
    for s in (1,2,3):
        for m in range(4):
            y = process(x,s,m)
            print('{'+', '.join(f'{v:.17g}' for v in y[[0,31,64,111,128,191,255,383]])+'},')
    h = halfband(); mag = abs(np.fft.rfft(h, 131072)); f = np.linspace(0,1,len(mag))
    print('pass dB min/max',20*np.log10(mag[f<=20000/44100].min()),20*np.log10(mag[f<=20000/44100].max()))
    print('stop dB max',20*np.log10(mag[f>=1-20000/44100].max()))


if __name__ == '__main__':
    main()
