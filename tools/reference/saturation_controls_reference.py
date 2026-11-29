"""Independent scalar reference for the Phase 5.3 control fixture."""
import math


def fixture():
    x = .7
    drive = 10
    v = x * drive
    b = math.atanh(.35)
    a = [
        (math.tanh(v+b)-.35)/(1-.35**2),
        math.atan(v),
        .65*v/math.sqrt(1+4*v*v)+.35*v/math.sqrt(1+.25*v*v),
        v/(1+v**4)**.25,
    ]
    return [.6*x+.4*(.75*a[m]+.25*a[(m+1)%4])/drive for m in range(4)]


if __name__ == "__main__":
    print(", ".join(format(y, ".17g") for y in fixture()))
