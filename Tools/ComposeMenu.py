"""Render the original 'Afterglow' lobby loop. Requires NumPy, no samples."""
from pathlib import Path
import wave
import numpy as np

rate = 44100
beat = .5
n = rate * 32
rng = np.random.default_rng(73)
mix = np.zeros((n, 2))
keys = np.zeros_like(mix)
tau = 2*np.pi
sin = np.sin
exp = np.exp


def times(seconds):
    return np.arange(round(seconds*rate))/rate


def put(track, when, signal, pan=0):
    # Wrap note tails and delay returns into the downbeat.
    idx = (round(when*beat*rate) + np.arange(len(signal))) % n
    track[idx] += signal[:, None] * np.sqrt([1-pan, 1+pan])


def pitch(note):
    return 440*2**((note-69)/12)


def pluck(when, note, amp, pan):
    t = times(1.55)
    p = tau*pitch(note)*t
    a = (1-exp(-380*t))*exp(-5*t)
    s = sin(p+.64*exp(-13*t)*sin(2*p))+.19*sin(2.005*p)+.08*sin(3.01*p)
    put(keys, when, amp*s*a, pan)


chords = [(30, [54, 57, 61, 68]), (26, [50, 57, 61, 66]),
          (33, [52, 57, 59, 64]), (28, [52, 56, 59, 66])]
melody = [[73, 76, 80, 78], [76, 73, 69, 73], [71, 73, 76, 80], [78, 76, 71, 68]]
for bar in range(16):
    b = bar*4
    root, chord = chords[bar%4]
    sparse = bar in (0, 1, 8, 9, 15)
    t = times(2.58)
    pad = np.minimum(1, t/.17) * np.clip((2.58-t)/.63, 0, 1)
    for i, note in enumerate(chord):
        p = tau*pitch(note)*t
        for k in (-1, 1):
            s = sin(p*(1+k*.002)+i)+.23*sin(p*(2+k*.003))+.11*sin(p*3.)
            put(keys, b, .042*s*pad, k*.72)
    for j in range(8):
        if j in (1, 4, 7) and sparse:
            continue
        note = chord[[0, 2, 1, 3, 0, 1, 2, 1][j]]+12
        pluck(b+j*.5, note, (.09 if j%2 else .052), .49*(-1)**j)
    if bar < 8 or bar >= 10:
        for j, at in enumerate([.0, .75, 1.5, 2.75]):
            note = melody[bar%4][j]
            if bar>=4 and j==3:
                note = [81, 76, 83, 73][bar%4]
            if bar%4==3 and j==1:
                continue
            pluck(b+at, note, .15, (-1)**bar*.11)
    for at, octv, length in [(0,0,.62),(.75,0,.52),(1.5,12,.32),(2,0,.96),(3.5,12,.33)]:
        t = times(length*beat)
        p = tau*pitch(root+octv)*t
        env = (1-exp(-130*t))*np.clip((t[-1]-t)/.041,0,1)
        put(keys,b+at,.24*(sin(p)+.24*sin(2*p)+.12*sin(3*p))*env)
    for j in range(4):
        if bar in (8, 9) or (bar==15 and j>=2):
            continue
        t = times(.43)
        kick = sin(tau*(49*t+2.4*(1-exp(-55*t))))*(1-exp(-900*t))*exp(-11*t)
        put(mix, b+j, .71*kick)
        if j%2:
            t = times(.27)
            air = rng.standard_normal(len(t))
            snap = np.convolve(air, [.4,.45,0,-.45,-.4], 'same')
            put(mix,b+j,.10*snap*exp(-19*t)+.14*sin(tau*176*t)*exp(-27*t))
        if not sparse:
            for at in (.5, .75) if j==3 else (.5,):
                t = times(.18)
                hat = np.diff(rng.standard_normal(len(t)+1))
                put(mix, b+j+at, .032*hat*exp(-36*t), (-1)**j*.4)

phase = times(32) % beat
duck = 1-.42*exp(-9*phase)*(1-exp(-240*phase))
for delay, gain in [(0, 1), (.75,.21), (1.5,.10), (2.25,.05)]:
    echo = keys if delay in (0, 1.5) else keys[:, ::-1]
    mix += gain*np.roll(echo, round(delay*beat*rate), axis=0)*duck[:,None]
mix = np.tanh(mix*1.14)*.86
path = Path(__file__).resolve().parents[1]/'Saved'/'Afterglow.wav'
path.parent.mkdir(exist_ok=True)
with wave.open(str(path), 'wb') as wav:
    wav.setparams((2, 2, rate, n, 'NONE', 'NONE'))
    wav.writeframes((mix*32767).round().astype('<i2').tobytes())
print(path, 'peak', abs(mix).max(), 'rms', np.sqrt(np.mean(mix**2)), 'wrap', abs(mix[0]-mix[-1]))
