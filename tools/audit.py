#!/usr/bin/env python3
"""audit.py <render>: what each drive type really does - harmonics, touch, frequency response, DC, level"""
import sys, subprocess, numpy as np
from scipy.signal import welch, csd
R = sys.argv[1]; SR = 48000; T = ['SCREAM', 'OD', 'BLUES', 'GOLD', 'RODENT']
def run(t, push, drv, tape, tone, f, a, secs=3.0, mass=0.0):
    subprocess.run([R, '/tmp/aud/o.f32', str(t), str(push), str(drv), str(tape), str(tone), str(f), str(a), str(secs), str(mass)], check=True, capture_output=True)
    return np.fromfile('/tmp/aud/o.f32', np.float32).astype(np.float64)
def harm(y, f0):
    y = y[-65536:]; dc = y.mean(); w = np.blackman(len(y)); X = np.abs(np.fft.rfft((y - dc) * w)); fr = np.fft.rfftfreq(len(y), 1 / SR)
    h = [X[np.abs(fr - k * f0) < 4].max() ** 2 for k in range(1, 16)]
    rms = np.sqrt(np.mean(y ** 2))
    thd = 10 * np.log10(sum(h[1:]) / h[0]); ev = sum(h[1::2]); od = sum(h[2::2])
    rel = [10 * np.log10(h[k] / h[0]) for k in range(1, 5)]
    return thd, 10 * np.log10(ev / od), rel, dc, rms
import os
if os.getenv('ONLY')=='resp': pass
print('== harmonics, 220 Hz at -10 dBFS (TAPE 0) ==   THD | even-odd | H2 H3 H4 H5 (dBc) | DC | out/in dB')
for t in range(5):
    for d in (0.3, 0.6, 1.0):
        thd, eo, rel, dc, rms = harm(run(t, d, d, 0, 0.5, 220, 0.316), 220)
        print(f'{T[t]:7s} d{d:.1f}  THD {thd:6.1f}  e/o {eo:6.1f}  ' + ' '.join(f'{r:6.1f}' for r in rel) + f'  DC {dc:+.4f}  lvl {20*np.log10(rms/0.2236):+5.1f}')
print('== touch: THD at -30 / -20 / -10 dBFS, drive 0.6 ==')
for t in range(5):
    print(f'{T[t]:7s} ' + '  '.join(f'{harm(run(t, .6, .6, 0, .5, 220, a), 220)[0]:6.1f}' for a in (0.0316, 0.1, 0.316)))
print('== small-signal response (dB vs 1 kHz), noise -60 dBFS, drive 0.6, TONE 0.5 ==')
F = [60, 100, 150, 250, 400, 720, 1000, 2000, 4000, 8000, 12000, 16000]
print('        ' + ''.join(f'{f:>7d}' for f in F))
def resp(t, d, tone, a=0.001, tape=0):
    x = np.random.default_rng(1).standard_normal(int(SR * 3)).astype(np.float32)
    y = run(t, d, d, tape, tone, 0, a)
    x = a * x[: len(y)]
    f, Pyy = welch(y[SR:], SR, nperseg=8192); f, Pxx = welch(x[SR:], SR, nperseg=8192); H = np.sqrt(Pyy / Pxx)   # (power ratio: the flutter would smear a cross-spectrum)
    g = lambda q: 20 * np.log10(np.interp(q, f, H)); return [g(q) - g(1000) for q in F]
for t in range(5):
    print(f'{T[t]:7s} ' + ''.join(f'{v:7.1f}' for v in resp(t, .6, .5)))
print('-- TONE 0 / 0.5 / 1 (SCREAM, RODENT) --')
for t in (0, 4):
    for tn in (0, .5, 1):
        print(f'{T[t]:7s} t{tn:.1f} ' + ''.join(f'{v:7.1f}' for v in resp(t, .6, tn)))
print('-- drive 0.1 / 1.0 (SCREAM, OD) --')
for t in (0, 1):
    for d in (0.1, 1.0):
        print(f'{T[t]:7s} d{d:.1f} ' + ''.join(f'{v:7.1f}' for v in resp(t, d, .5)))
