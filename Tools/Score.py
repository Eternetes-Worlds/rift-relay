"""Two original seamless cues for Rift Relay. Render with NumPy and SciPy."""
from functools import lru_cache
from pathlib import Path
import wave
import numpy as np
from scipy import signal

OUT = Path(__file__).resolve().parents[1] / 'Saved'
OUT.mkdir(exist_ok=True)
SR = 32000
TAU = np.pi * 2
rng = np.random.default_rng(11621)


def write(name, x):
    samples = (np.clip(x, -.99, .99)*32767).astype('<i2')
    with wave.open(str(OUT / (name+'.wav')), 'wb') as stream:
        stream.setparams((1 if x.ndim == 1 else 2, 2, SR, 0, 'NONE', ''))
        stream.writeframes(samples.tobytes())
    print(name, round(len(x)/SR, 2), 'seconds', round(10*np.log10(np.mean(x*x)), 2), 'dB RMS')


def time(seconds):
    return np.arange(round(seconds*SR))/SR


def filt(x, cutoff, kind='lowpass', order=2):
    return signal.sosfilt(signal.butter(order, cutoff, kind, fs=SR, output='sos'), x, axis=0)


def noise(t, low, high):
    x = filt(rng.normal(size=len(t)), (low, high), 'bandpass')
    return x / x.std()


def decay(t, speed, attack=.001):
    return (1-np.exp(-t/attack))*np.exp(-speed*t)


def gate(t, length, attack, release):
    return (1-np.exp(-t/attack))*np.exp(-np.maximum(t-length, 0)/release)


def hz(note):
    return 440 * 2**((note-69)/12)


@lru_cache(None)
def drum(name):
    t = time(.66)
    if name == 'kick':
        x = np.sin(TAU*(48*t - 2.71*np.exp(-42*t) - .61*np.exp(-340*t)))
        return np.tanh(1.67*x)*decay(t, 9) + .13*noise(t, 2000, 6700)*decay(t, 147)
    if name == 'snare':
        skin = np.sin(TAU*(189*t - .94*np.exp(-57*t))) + .57*np.sin(TAU*329*t)
        rattle = noise(t, 1260, 10700)
        return np.tanh(skin*decay(t, 23)+.69*rattle*(decay(t, 15)+decay(t, 28, .028)))
    if name in ('hat', 'open', 'crash'):
        t = time(2 if name == 'crash' else .5)
        speed = {'hat': 54, 'open': 13, 'crash': 3}[name]
        return noise(t, 6300, 14700)*decay(t, speed)*(.7+.3*np.cos(TAU*25*t))
    if name == 'shaker':
        return noise(t, 4450, 12900)*decay(t, 32, .026)
    # Goblet drum: centre tone, rim and a muted finger tap.
    f = {'dum': 116, 'tek': 341, 'ka': 525}[name]
    phase = TAU*(t*f - .41*np.exp(-100*t))
    membrane = np.sin(phase)+.43*np.sin(phase*1.54)+.22*np.sin(phase*2.19)
    return (membrane*decay(t, f/12)+.51*noise(t, 800, 8800)*decay(t, 85))


@lru_cache(384)
def instrument(name, note, length):
    freq = hz(note)
    t = time(length+(.96 if name in ('pad', 'strings') else .32))
    w = TAU*freq*t
    if name == 'sub':
        x = np.sin(w)+.37*np.sin(w*2.004)+.15*np.sin(w*3)+.09*np.sin(w*4.98)
        return np.tanh(x*1.45)*gate(t, length, .009, .036)
    if name in ('pad', 'strings'):
        v = .13*np.sin(34*t)
        x = sum((np.sin(w*k*.996+v*k)+np.sin(w*k*1.004-v*k)+np.sin(w*k))
                / (3*k**1.25) for k in range(1, 13))
        return x*gate(t, length, .26 if name == 'pad' else .063, .199)
    if name == 'bell':
        x = np.sin(w+2.6*np.sin(w*2.007)*np.exp(-8*t))+.3*np.sin(4.01*w)
        return x*decay(t, 6, .004)*gate(t, length, .001, .075)
    if name == 'lead':
        x = sum((np.sin(w*k+.11*np.sin(32*t))+np.sin(w*k*1.006)+np.sin(w*k*.994))
                * np.exp(-t*k*1.9)/(3*k) for k in range(1, 14))
        return np.tanh(1.6*x)*gate(t, length, .013, .058)
    if name == 'reed':
        # Breath onset, a short upward scoop and late vibrato.
        phase = w+.00082*freq*np.exp(-42*t)+.21*np.sin(32*t)*np.minimum(1, t*3)
        tone = np.sin(phase)+.26*np.sin(2*phase)+.13*np.sin(phase*3)
        air = noise(t, 1010, 5100)*(.052+.21*np.exp(-27*t))
        return (tone+air)*gate(t, length, .034, .071)*(.9+.09*np.sin(30*t))
    # Paired courses with independent decay of the high overtones.
    x = np.zeros_like(w)
    for k in range(1, 12):
        phase = w*k*(1+.000052*k*k)
        x += (np.sin(phase)+.67*np.sin(phase*1.003))*np.sin(.71*k)/k * np.exp(-(3+k)*t)
    return (x+.13*noise(t, 1650, 7100)*np.exp(-93*t))*gate(t, length, .002, .045)


class Score:
    def __init__(self, bpm, bars):
        self.bars = bars
        self.beat = 60/bpm
        self.n = round(self.beat*4*bars*SR)
        self.mix = np.zeros((self.n, 2))
        self.wet = np.zeros_like(self.mix)

    def put(self, beat, x, gain, pan=0, send=0):
        i = round(beat*self.beat*SR) % self.n
        part = x[:, None]*gain*np.sqrt([1-pan, 1+pan])
        for track, level in ((self.mix, 1), (self.wet, send)):
            if not level:
                continue
            n = min(len(part), self.n-i)
            track[i:i+n] += part[:n]*level
            if n < len(part):
                track[:len(part)-n] += part[n:]*level

    def hit(self, beat, kind, level, pan=0, send=.04):
        self.put(beat, drum(kind), level, pan, send)

    def play(self, beat, name, note, dur, level, pan=0, send=.24):
        self.put(beat, instrument(name, note, dur*self.beat), level, pan, send)

    def finish(self, title):
        # Wrap every echo, reverb tail and filter state through the loop point.
        for i, volume in enumerate((.33, .18, .1, .054), 1):
            self.mix += volume*np.roll(self.wet[:, ::-1 if i%2 else 1], round(SR*self.beat*.75*i), axis=0)
        t = time(2.4)
        for channel in (0, 1):
            ir = noise(t, 260, 7300)*decay(t, 3.2, .034)
            ir /= np.linalg.norm(ir)
            v = signal.oaconvolve(self.wet[:, channel], ir)
            self.mix[:, channel] += .49*v[:self.n]
            self.mix[:len(v)-self.n, channel] += .49*v[self.n:]
        x = filt(np.concatenate((self.mix[-SR:], self.mix)), 31, 'highpass')[SR:]
        out = np.tanh(x*.233/np.sqrt(np.mean(x*x)))
        write(title, .91*out/np.max(np.abs(out)))


def menu():
    # Vector Dawn, in F# minor. The motif changes register over the final break.
    s = Score(160, 48)
    harmony = [
        (30, (54, 57, 61, 68)), (26, (54, 57, 62, 64)),
        (33, (52, 57, 61, 71)), (28, (52, 56, 59, 66)),
        (30, (54, 61, 69, 73)), (26, (54, 62, 66, 69)),
        (35, (54, 59, 62, 69)), (28, (52, 59, 64, 68))]
    theme = [
        [(0, 73, .8), (1, 68, .38), (1.5, 69, 1.1), (3, 76, .64)],
        [(.25, 74, 1.3), (2, 69, .6), (2.75, 66, .72)],
        [(0, 64, .48), (.75, 69, .45), (1.5, 73, 1.4), (3.25, 71, .58)],
        [(0, 68, 1.35), (2.5, 66, .38), (3, 64, .6)],
        [(0, 66, 1.22), (1.5, 73, .44), (2, 78, 1.42)],
        [(.25, 76, .45), (1, 74, 1.38), (2.75, 73, .69)],
        [(0, 71, .8), (1, 74, .44), (1.5, 69, .85), (3, 66, .67)],
        [(0, 68, 1.6), (2.5, 64, .4), (3, 68, .35), (3.5, 71, .31)]]
    for b in range(s.bars):
        start, j = 4*b, b%8
        root, chord = harmony[j]
        rest = 24 <= b < 28 or b >= 46
        full = 8 <= b < 24 or 32 <= b < 46
        for k, note in enumerate(chord):
            pan = (-.62, .52, -.29, .75)[k]
            s.play(start, 'pad', note, 3.8, .075 if full else .1, pan, .46)
            if 16 <= b < 24 or 28 <= b < 32 or 40 <= b < 46:
                s.play(start+1.5, 'strings', note, 1.8, .052, -pan, .5)
        for k in range(8):
            idx = (0, 2, 1, 3, 2, 1, 0, 2)[k]
            offset = 12 if k in (3, 6) else 0
            if not rest or k%2 == 0:
                s.play(start+k*.5, 'bell', chord[idx]+offset, .42, .065 if full else .09,
                       -.43 if k%2 else .37, .64)
        if b < 8 or 16 <= b < 24 or 32 <= b < 46:
            for beat, note, length in theme[j]:
                s.play(start+beat, 'lead', note, length, .176, .08, .74)
                if b >= 32:
                    s.play(start+beat, 'strings', note-12, length, .093, -.19, .42)
        if rest:
            s.play(start, 'sub', root, 3.2, .2)
            continue
        pattern = [(0, 0, 1.2), (1.5, 12, .32), (2, 0, .54), (2.75, 0, .6), (3.5, 7, .33)]
        for beat, shift, length in pattern if full else [(0, 0, 2.45), (2.75, 7, .93)]:
            s.play(start+beat+.047, 'sub', root+shift, length, .26 if shift == 0 else .15, send=0)
        if j == 0:
            s.hit(start, 'crash', .09)
        kicks = (0, 1.75, 2.5) if j%2 else (0, 1.5, 2.75)
        for beat in kicks if full else (0, 2.5):
            s.hit(start+beat, 'kick', .49, send=0)
        for beat in (1, 3) if full else (2,):
            s.hit(start+beat, 'snare', .38, send=.18)
            s.hit(start+beat+.031, 'tek', .095, .33)
        for k in range(16):
            if k%2 == 0 or full:
                s.hit(start+k/4+.018*(k%2), 'open' if k%8 == 6 else 'hat',
                      (.046, .021, .073, .027)[k%4], .26 if k%2 else -.19)
        if full:
            for k in (6, 9, 15) if j%2 else (3, 7, 10):
                s.hit(start+k/4+.014, 'snare', .075, -.29)
        if j == 7 or b == 45:
            for k in range(6):
                s.hit(start+3+k/6, 'snare', .043+k*.033, k*.2-.5)
    s.finish('Afterglow')  # Stable in-game asset name for the new menu theme.


def temple():
    # Red Horizon. D, Eb, F#, G, A, Bb, C with a drone and answering phrases.
    s = Score(128, 40)
    answer = [
        [(0, 69, 1.28), (1.5, 70, .29), (2, 69, .68), (3, 66, .8)],
        [(0, 67, 1.1), (1.5, 66, .31), (2, 63, 1.58)],
        [(.5, 62, .63), (1.25, 63, .28), (1.75, 66, 1.44), (3.5, 67, .3)],
        [(0, 66, 1.07), (1.5, 63, .46), (2, 62, 1.9)],
        [(0, 74, 1.35), (1.5, 72, .29), (2, 70, 1.34), (3.5, 69, .3)],
        [(0, 67, .54), (.75, 69, .33), (1.5, 70, .27), (2, 69, 1.48)],
        [(.25, 67, .47), (1, 66, .45), (1.75, 63, 1.45), (3.5, 66, .31)],
        [(0, 62, 2.25), (3, 57, .41), (3.5, 63, .31)]]
    patterns = [
        [50, 57, 62, 63, 66, 57, 62, 57], [51, 58, 63, 67, 66, 63, 58, 55],
        [50, 57, 66, 67, 69, 66, 63, 57], [50, 57, 62, 66, 63, 57, 51, 57],
        [55, 62, 67, 70, 69, 67, 62, 58], [53, 60, 65, 69, 67, 65, 60, 57],
        [51, 58, 63, 67, 63, 58, 55, 51], [50, 57, 66, 62, 57, 51, 50, 45]]
    for b in range(s.bars):
        start, j = b*4, b%8
        notes = patterns[j]
        trance = 8 <= b < 20 or 24 <= b < 36
        sparse = b < 4 or 20 <= b < 24 or b >= 36
        for k, note in enumerate([50, 57, notes[2]]):
            s.play(start, 'pad', note, 3.75, .079, (k-1)*.52, .68)
        for k, note in enumerate(notes):
            if sparse and k in (1, 4, 7):
                continue
            off = start+k*.5+.013*(k%2)
            s.play(off, 'oud', note, .45, (.19, .107, .14)[k%3], -.33, .57)
            if (j+k)%5 == 0 and not sparse:
                s.play(off+.253, 'oud', note+12, .18, .092, .49, .6)
        if b < 8 or 12 <= b < 24 or 28 <= b < 36:
            for beat, note, length in answer[j]:
                if length > 1 and j%2:
                    s.play(start+beat-.096, 'reed', note+1, .077, .105, .19, .63)
                s.play(start+beat, 'reed', note, length, .169, .18, .68)
                if b >= 28:
                    s.play(start+beat, 'lead', note-12, length, .079, -.21, .5)
        if not trance:
            s.play(start, 'sub', notes[0]-12, 3.39, .186, send=0)
        else:
            for k in range(4):
                s.hit(start+k, 'kick', .45, send=0)
                s.play(start+k+.33, 'sub', notes[0]-12, .53, .245, send=0)
                s.hit(start+k+.5, 'open', .059, -.23)
                if k%2:
                    s.hit(start+k, 'snare', .18, .12, .12)
        for k, name in [(0,'dum'), (3,'tek'), (6,'ka'), (8,'dum'), (10,'tek'), (13,'ka'), (14,'tek')]:
            if sparse and k not in (0, 6, 10):
                continue
            pan = {'dum': -.15, 'tek': .42, 'ka': -.52}[name]
            s.hit(start+k/4+.014*(k%2), name, .24 if name == 'dum' else .155, pan, .34)
        for k in range(16 if not sparse else 0):
            s.hit(start+k/4+.027*(k%2), 'shaker', (.048, .025, .078, .041)[k%4], .37)
        if j in (3, 7) and b < 39:
            for k in range(6):
                s.hit(start+3+k/6, ('tek', 'ka')[k%2], .062+.018*k, .31*(-1)**k, .46)
        if b in (8, 24):
            s.hit(start, 'crash', .085, .2)
    s.finish('RedHorizon')


if __name__ == '__main__':
    menu()
    temple()
