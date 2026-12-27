#!/usr/bin/env python3
"""The DMA samples: drums for the title's tune and explosions for the game,
all made here from sines and noise. Writes src/samples.bin (8 bits signed,
mono, one after the other) and src/samples.h (where each is). They are
checked in: the build needs no Python."""
import math, random, os

random.seed(1993)
TAU = 2 * math.pi
LOW, HIGH = 12517, 25033

def noise(n): return [random.uniform(-1, 1) for _ in range(n)]
def lowpass(x, f, rate):
    """f: a number or a function of the time; two poles"""
    a = b = 0.0
    out = []
    for i, v in enumerate(x):
        k = 1 - math.exp(-TAU * (f(i / rate) if callable(f) else f) / rate)
        a += k * (v - a)
        b += k * (a - b)
        out.append(b)
    return out
def highpass(x, f, rate): return [v - w for v, w in zip(x, lowpass(x, f, rate))]
def sweep(n, f, rate, shape=math.sin):
    p, out = 0.0, []
    for i in range(n):
        p += TAU * f(i / rate) / rate
        out.append(shape(p))
    return out
def env(x, rate, tau, attack=0.0008):
    return [v * min(1, i / rate / attack) * math.exp(-i / rate / tau) for i, v in enumerate(x)]
def add(*parts):
    n = max(len(x) for _, x in parts)
    return [sum(g * x[i] for g, x in parts if i < len(x)) for i in range(n)]
def drive(x, g): return [math.tanh(g * v) for v in x]
def norm(x):
    m = max(map(abs, x))
    return [v / m for v in x]
def saw(p): return (p / math.pi) % 2 - 1
def square(p): return 1.0 if math.sin(p) > 0 else -1.0

def kick():
    n = int(.23 * LOW)
    body = env(sweep(n, lambda t: 48 + 190 * math.exp(-t / .022), LOW), LOW, .11)
    click = env(noise(n), LOW, .003)
    return drive(add((1, body), (.35, click)), 1.9)
def snare():
    n = int(.19 * HIGH)
    tone = env(sweep(n, lambda t: 185 + 90 * math.exp(-t / .012), HIGH), HIGH, .045)
    rattle = env(highpass(noise(n), 1500, HIGH), HIGH, .060)
    return drive(add((.8, tone), (1, norm(rattle))), 1.7)
def tom():
    n = int(.26 * LOW)
    return drive(env(sweep(n, lambda t: 88 + 80 * math.exp(-t / .05), LOW), LOW, .10), 1.6)
def crash():
    n = int(.80 * LOW)
    metal = [0.0] * n
    for f in (2047, 2963, 3719, 4421, 5231, 5813):
        metal = [m + v for m, v in zip(metal, sweep(n, lambda t: f, LOW, square))]
    ring = env(add((.5, norm(metal)), (1, noise(n))), LOW, .26)
    return drive(add((1.0, norm(kick())), (.75, norm(highpass(ring, 1200, LOW)))), 1.3)
def zap():
    n = int(.42 * LOW)
    return env(sweep(n, lambda t: 90 + 2600 * math.exp(-t / .09), LOW, square), LOW, .16)
def stab():
    """a minor chord as from a sampler that was full"""
    n, out = int(.42 * LOW), None
    parts = []
    for f in (110, 220, 261.63, 329.63, 440):
        for d in (.996, 1.004):
            parts.append((1, sweep(n, lambda t: f * d, LOW, saw)))
    x = lowpass(add(*parts), lambda t: 900 + 4500 * math.exp(-t / .07), LOW)
    return drive(env(norm(x), LOW, .17, .002), 1.5)
def boom(secs, tau, f0, gain):
    n = int(secs * LOW)
    rumble = norm(lowpass(noise(n), lambda t: 120 + f0 * math.exp(-t / (tau * .6)), LOW))
    grain = [v * (.6 + .4 * math.sin(TAU * 23 * i / LOW + 3 * math.sin(i / 700)))
             for i, v in enumerate(rumble)]
    thump = env(sweep(n, lambda t: 34 + 90 * math.exp(-t / .06), LOW), LOW, tau)
    return drive(add((1.2, env(grain, LOW, tau)), (.6, thump)), gain)
def clang():
    n = int(.36 * LOW)
    metal = [0.0] * n
    for f, g in ((213, 1), (391, .8), (677, .7), (1129, .5), (1873, .4)):
        metal = add((1, metal), (g, env(sweep(n, lambda t: f, LOW), LOW, .11 * 213 / f + .03)))
    return drive(add((1, norm(metal)), (.9, env(lowpass(noise(n), 2500, LOW), LOW, .05))), 1.8)
def warp():
    n = int(.95 * LOW)
    a = sweep(n, lambda t: 110 * 2 ** (3.2 * t), LOW, saw)
    b = sweep(n, lambda t: 111.5 * 2 ** (3.2 * t), LOW, saw)
    x = lowpass(add((1, a), (1, b)), lambda t: 500 + 4500 * t, LOW)
    return [v * min(1, i / n * 5) * min(1, (n - i) / n * 3.5) for i, v in enumerate(norm(x))]

samples = [('KICK', kick(), .98), ('SNARE', snare(), .90), ('TOM', tom(), .95),
           ('CRASH', crash(), .98), ('ZAP', zap(), .45), ('STAB', stab(), .75),
           ('BOOM', boom(.62, .17, 2600, 2.2), .95), ('BIGBOOM', boom(1.15, .34, 2000, 2.6), 1),
           ('CLANG', clang(), .85), ('WARP', warp(), .7)]
here = os.path.dirname(os.path.abspath(__file__)) + '/../src/'
data, at = bytearray(), [0]
for name, x, level in samples:
    x = norm(x)
    n = len(x)
    fade = 200                          # to silence: no click at the end
    x = [v * min(1, (n - 1 - i) / fade) for i, v in enumerate(x)]
    data += bytes((round(v * level * 127) & 255) for v in x)
    if len(data) & 1:
        data.append(0)                  # the DMA reads words
    at.append(len(data))
open(here + 'samples.bin', 'wb').write(data)
with open(here + 'samples.h', 'w') as f:
    f.write('/* made by tools/mksmp.py */\n')
    f.write('enum { ' + ', '.join('SMP_' + s[0] for s in samples) + ', NSMP };\n')
    f.write('static const u32 sample_at[NSMP + 1] = {\n    ' +
            ', '.join(map(str, at)) + ' };\n')
print(len(data), 'bytes')
