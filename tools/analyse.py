#!/usr/bin/env python3
"""analyse.py <dir>: aliasing and sub cleanliness from measure's raw files (lower is cleaner)"""
import sys, glob, os, numpy as np
d = sys.argv[1]; SR = 48000
def spec(x):
    x = x[-65536:] * np.hanning(65536); X = np.abs(np.fft.rfft(x)) ** 2; f = np.fft.rfftfreq(65536, 1 / SR); return f, X
for name in ['SCREAM', 'OD', 'BLUES', 'GOLD', 'RODENT']:
    f, X = spec(np.fromfile(f'{d}/alias-{name}.f32', np.float32))
    k = f / 5300.0; near = np.abs(k - np.round(k)) * 5300 < 15 * np.maximum(1, np.round(k)); ok = f > 20   # (the wow widens each harmonic by its number)
    al = 10 * np.log10(X[ok & ~near].sum() / X[ok & near].sum())
    f2, Y = spec(np.fromfile(f'{d}/sub-{name}.f32', np.float32))
    fund = Y[np.abs(f2 - 50) < 6].sum(); rest = Y[(f2 > 75)].sum()
    print(f'{name:7s} aliasing {al:6.1f} dB   sub harmonics {10*np.log10(rest/fund):6.1f} dB')
