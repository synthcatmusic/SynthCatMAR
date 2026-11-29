"""Checks the K-weighting design formulas used in C++ against
 (a) the coefficient table printed in ITU-R BS.1770 (48 kHz) and
 (b) pyloudnorm's independent implementation at other sample rates."""
import numpy as np, math
import pyloudnorm as pyln

def design(fs):
    # stage 1: high-shelf
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = math.tan(math.pi*f0/fs); Vh = 10**(G/20); Vb = Vh**0.4996667741545416
    a0 = 1 + K/Q + K*K
    s1 = ([(Vh + Vb*K/Q + K*K)/a0, 2*(K*K - Vh)/a0, (Vh - Vb*K/Q + K*K)/a0],
          [1.0, 2*(K*K - 1)/a0, (1 - K/Q + K*K)/a0])
    # stage 2: RLB high-pass
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = math.tan(math.pi*f0/fs); a0 = 1 + K/Q + K*K
    s2 = ([1.0, -2.0, 1.0], [1.0, 2*(K*K - 1)/a0, (1 - K/Q + K*K)/a0])
    return s1, s2

# BS.1770 table, 48 kHz
std1 = ([1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585])
std2 = ([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621])
s1, s2 = design(48000.0)
print("48 kHz max |diff| vs BS.1770 table: stage1 b %.2e a %.2e | stage2 a %.2e" % (
      np.max(np.abs(np.array(s1[0])-std1[0])), np.max(np.abs(np.array(s1[1])-std1[1])),
      np.max(np.abs(np.array(s2[1])-std2[1]))))

# gain at 997 Hz
import scipy.signal as sg
def mag_db(fs, f):
    s1, s2 = design(fs)
    w, h1 = sg.freqz(s1[0], s1[1], worN=[2*math.pi*f/fs]); w, h2 = sg.freqz(s2[0], s2[1], worN=[2*math.pi*f/fs])
    return 20*math.log10(abs(h1[0]*h2[0]))
print("K-weighting gain at 997 Hz, 48k: %.4f dB (BS.1770 offset is +0.691)" % mag_db(48000, 997))

# pyloudnorm's own filter design at several rates (independent code path)
for fs in (44100, 48000, 88200, 96000, 176400, 192000):
    m = pyln.Meter(fs)
    d = 0.0
    mine = design(float(fs))
    for name, (b, a) in (("high_shelf", mine[0]), ("high_pass", mine[1])):
        f = m._filters[name]
        d = max(d, np.max(np.abs(np.array(b)-f.b)), np.max(np.abs(np.array(a)-f.a)))
    print("fs=%6d  max |coef diff| vs pyloudnorm: %.2e" % (fs, d))
