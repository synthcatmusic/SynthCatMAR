"""Independent NumPy AC-RMS fixture and bilinear magnitude reference."""
import numpy as np


def main():
    x = .5 * np.sin(2 * np.pi * np.arange(1024) / 1024)
    bias = np.arctanh(.35)
    y = (np.tanh(x + bias) - .35) / (1 - .35**2)
    print("Tube DC:", np.mean(y), "AC RMS gain:", np.sqrt(.125 / np.var(y)))
    for rate in (44100, 48000, 88200, 96000, 176400, 192000):
        f = np.array([2., 10., 20., 100., 1000.])
        w = np.tan(np.pi * f / rate)
        k = np.tan(np.pi * 2 / rate)
        print(rate, 20 * np.log10(w / np.hypot(w, k)))


if __name__ == "__main__":
    main()
