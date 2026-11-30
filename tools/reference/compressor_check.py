"""Independent scalar compressor reference; run with Python 3 and a C++17 compiler."""
import math
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROBE = r'''
#include "Source/DSP/Dynamics/CompressorCore.h"
#include <iomanip>
#include <iostream>
#include <limits>
using synthcat::dynamics::CompressorCore;
using synthcat::dynamics::CompressorSettings;
int main() {
    CompressorCore c;
    std::cout << std::setprecision(17);
    double fs, t, r, k, a, rel;
    int n;
    while (std::cin >> fs >> t >> r >> k >> a >> rel >> n) {
        c.configure(fs, {t,r,k,a,rel}); c.reset();
        for (int i=0; i<n; ++i) {
            double x; std::cin >> x;
            const double target = c.targetGainDb(c.detectorDb(x));
            const double gain = c.processDetector(x);
            std::cout << target << ' ' << c.gainDb() << ' ' << gain << '\n';
        }
    }
    c.configure(std::numeric_limits<double>::quiet_NaN(), {}); c.reset();
    for (double x : {0.0, std::numeric_limits<double>::infinity(),
                     std::numeric_limits<double>::quiet_NaN()})
        if (c.processDetector(x) != 1.0) return 2;
}
'''


def reference(level, threshold, ratio, knee):
    # Compute output level, then subtract input (not the C++ gain formula).
    lower, upper = threshold - knee / 2, threshold + knee / 2
    if level <= lower:
        output = level
    elif level >= upper or knee == 0:
        output = threshold + (level - threshold) / ratio
    else:
        distance = level - lower
        end_derivative = 1 - distance / knee * (1 - 1 / ratio)
        output = lower + distance * (1 + end_derivative) / 2
    return output - level


def main():
    cases, expected = [], []
    levels = [-120, -80, -42, -30, -24, -18, -12, -6, 0, 12, 24]
    for fs in (8000, 44100, 48000, 96000, 192000, 384000):
        for ratio in (1, 2, 4, 20, 40):
            for knee in (0, 6, 24):
                for attack, release in ((0.01, 1), (10, 100), (1000, 5000)):
                    samples = [10 ** (v / 20) for v in levels] + [1.0]*128 + [0.0]*128
                    cases.append(f'{fs} -18 {ratio} {knee} {attack} {release} {len(samples)}')
                    cases.append(' '.join(map(str, samples)))
                    state = 0.0
                    for x in samples:
                        level = 20 * math.log10(max(1e-12, min(1e6, abs(x))))
                        target = reference(level, -18, ratio, knee)
                        tau = attack if target < state else release
                        state = target + (state - target) * math.exp(-1000 / (fs * tau))
                        if abs(state) < 1e-12:
                            state = 0.0
                        expected.append((target, state, 10 ** (state / 20)))
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp)/'probe.cpp', Path(tmp)/'probe'
        src.write_text(PROBE)
        flags = shlex.split(os.environ.get('CXXFLAGS', ''))
        subprocess.run(shlex.split(os.environ.get('CXX', 'c++')) + ['-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT), *flags, str(src), '-o', str(exe)], check=True)
        result = subprocess.run([str(exe)], input='\n'.join(cases)+'\n', text=True, capture_output=True, check=True)
    rows = result.stdout.splitlines()
    if len(rows) != len(expected):
        raise AssertionError((len(rows), len(expected)))
    maximum = 0.0
    for i, (row, want) in enumerate(zip(rows, expected)):
        actual = tuple(map(float, row.split()))
        if len(actual) != 3 or not all(math.isfinite(x) for x in actual):
            raise AssertionError((i, actual))
        if not (actual[0] <= 0 and actual[1] <= 0 and 0 < actual[2] <= 1):
            raise AssertionError((i, actual))
        error = max(abs(a-b) for a,b in zip(actual,want))
        maximum = max(maximum,error)
        if error > 2e-10:
            raise AssertionError((i, actual, want, error))
    print(f'{len(expected)} frames, {len(expected)*3} comparisons; maximum absolute error {maximum:.3g}')


if __name__ == '__main__':
    main()
