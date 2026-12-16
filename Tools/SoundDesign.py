"""Generate the combat cues. No recordings, external samples or TTS."""
import numpy as np
from scipy import signal
from Score import SR, TAU, time, write, noise, filt, decay, rng


def render(name, x, drive, room):
    t = time(.47)
    ir = noise(t, 290, 7600)*decay(t, 11, .049)
    ir[:round(SR*.018)] = 0
    ir /= np.linalg.norm(ir)
    for lag, level in ((.025, .49), (.042, .37), (.085, .22), (.128, .125)):
        ir[round(SR*lag)] += level
    ir *= room
    ir[0] = 1.
    dry = np.tanh(filt(x, 35, 'highpass')*drive)
    y = signal.fftconvolve(dry, ir)
    y[-1600:] *= np.linspace(1., 0., 1600)
    write(name, .94*y/np.max(np.abs(y)))


def knock(t, when, f, length):
    u = np.maximum(0, t-when)
    body = np.sin(TAU*f*u)+.73*np.sin(TAU*2.83*f*u)+.37*np.sin(TAU*4.625*f*u)
    return (body*decay(u, 1/length, .0003)+noise(t, 900, 9200)*decay(u, 2/length, .0003))


def shots():
    # Short metallic attack, low pressure wave, diffused tail. Give each
    # instrument a distinct envelope and keep automatic bursts intelligible.
    for name, f, size, bright in [
            ('PulseShot', 106, .63, .76), ('PrismShot', 66, 1.46, 1.22),
            ('EagleShot', 86, 1.06, 1.32), ('NovaShot', 55, 1.59, .48),
            ('NovaBoom', 47, 2.12, .91)]:
        t = time(.51*size)
        u = t/size
        x = 1.16*noise(t, 1160, 9800)*decay(u, 91, .00022)*bright
        x += 1.11*noise(t, 260, 3310)*decay(u, 28, .0008)
        x += .81*noise(t, 82, 590)*decay(u, 14, .003)
        x += 1.49*np.sin(TAU*(f*t - 1.88*np.exp(-56*u)))*decay(u, 20, .002)
        x += .32*knock(t, .056*size, f*4.37, .013)
        x += .21*knock(t, .086*size, f*7.81, .009)
        if name == 'PrismShot':
            x += .78*noise(t, 214, 2400)*decay(np.maximum(0, t-.033), 18)
        if name == 'NovaShot':
            x += .67*np.sin(TAU*(57*t-37*np.exp(-6*t)))*decay(u, 9)
        if name == 'NovaBoom':
            x += noise(t, 40, 190)*decay(u, 9, .034)
        render(name, x, 1.08, .24 if name == 'PulseShot' else .36)


def foley():
    for close in (False, True):
        t = time(.42)
        clicks = ([(0, 240), (.014, 477), (.094, 189), (.117, 372), (.212, 136), (.224, 372)]
                  if close else [(0, 526), (.023, 313), (.123, 182), (.159, 270), (.185, 713)])
        x = sum(.69*knock(t, lag, f, .014) for lag, f in clicks)
        scrape = noise(t, 1100, 5470) * (.44+.22*np.cos(TAU*(251*t-392*t*t)))
        x += scrape*np.exp(-((t-.085)/.048)**2)
        x += noise(t, 160, 510)*decay(np.maximum(0, t-clicks[-2][0]), 30)
        render('Latch' if close else 'Release', x, 1.36, .165)
    t = time(.34)
    x = .87*noise(t, 1200, 11600)*decay(t, 48, .002)
    x += 1.26*noise(t, 88, 440)*decay(t, 23)
    x += .92*np.sin(TAU*(78*t-1.42*np.exp(-73*t)))*decay(t, 19)
    for i in range(9):
        x += .26*knock(t, .011*i, 270+48*i, .004)
    x += .12*np.sin(TAU*2478*t)*decay(t, 17)
    render('BladeContact', x, 1.52, .15)


def voices():
    # Falling glottal pulse train through a vowel-dependent bank of formants.
    # Noise in the excitation carries the same resonances into the last breath.
    for name, seconds, pitch, formants in [
            ('GroanOh', .93, [105, 149, 115, 91, 62], [492, 850, 2470, 3370]),
            ('GroanAh', .72, [129, 188, 161, 98, 79], [781, 1240, 2640, 3530]),
            ('GroanUh', 1.06, [105, 174, 135, 85, 68], [628, 1050, 2420, 3230])]:
        t = time(seconds)
        u = t/seconds
        f0 = np.interp(u, [0, .11, .26, .62, 1], pitch)
        f0 += 3*np.sin(TAU*6.7*t)+2.4*noise(t, 8, 41)
        phase = np.cumsum(f0/SR)
        throat = .26*noise(t, 23, 137)
        grit = (1+.28*np.sin(np.pi*phase)+throat)
        air = noise(t, 80, 5700)
        source = signal.sawtooth(TAU*phase, width=.83)*grit
        source = np.diff(source, prepend=0)*31
        source *= np.clip(2.-u*3, 0, 1)
        source += air*(.16+.63*u+.81*np.exp(-50*u))
        x = np.zeros_like(t)
        for f, width, gain in zip(formants, [96, 142, 222, 321], [1., .57, .24, .12]):
            # Blend a closing vowel into the exhale.
            for freq, shape in ((f, 1-u), (.82*f, u)):
                b, a = signal.iirpeak(freq, freq/width, fs=SR)
                x += gain*shape*signal.lfilter(b, a, source)
        x += .14*np.sin(TAU*phase)*np.clip(1.-u*1.6, 0, 1)
        env = np.interp(u, [0, .043, .17, .39, .53, .78, 1], [0, .8, 1., .78, .68, .32, 0])
        render(name, x*env, 1.14, .185)


if __name__ == '__main__':
    shots()
    foley()
    voices()
