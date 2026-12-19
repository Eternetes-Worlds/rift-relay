"""Pressure Vessel, 48 bars in F Phrygian. All sounds synthesised locally."""
from functools import lru_cache
import numpy as np
from Score import Score, TAU, hz, time, gate, noise, decay, filt


@lru_cache(None)
def voice(kind,key,beats):
    length=beats*60/125
    t=time(length+.43)
    f=hz(key)
    w=TAU*f*t
    if kind=='piston':
        # Rapid pitch fall into a sub tail, with a much shorter steel impact.
        body=np.sin(TAU*(46*t-3.4*np.exp(-38*t)-.54*np.exp(-370*t)))
        click=.29*noise(t,1600,7900)*decay(t,89)
        return np.tanh(body*3.1)*decay(t,8.8,.0006)+click
    if kind=='hammer':
        steel=sum(np.sin(w*k)*decay(t,b) for k,b in [(1,9),(1.49,14),(3.13,16),(5.4,11)])
        return np.tanh(.51*steel)+.2*noise(t,440,7380)*decay(t,21)
    if kind=='furnace':
        carrier=np.sin(w+.86*np.sin(2*w)+.47*np.sin(3.008*w))
        grit=np.tanh(4*carrier+np.sin(2.013*w))+.74*np.sin(w*.995)
        return filt(grit,870)*gate(t,length,.006,.02)
    if kind=='arc':
        mod=np.sin(1.502*w)*np.exp(-5*t)*4+np.sin(.5*w)*1.12
        return np.tanh(1.76*(np.sin(w+mod)+np.sin(w*1.011)))*gate(t,length,.009,.071)
    if kind=='iron':
        return np.tanh(sum(np.sin(w*k+1.35*np.sin(2.01*w))*np.exp(-t*k)*.83/k
                           for k in (1,1.008,2,3,5,7,9)))*gate(t,length,.026,.13)
    if kind=='seam':
        return (noise(t,54,170)*.37+noise(t,640,2740)*.05)*gate(t,length,.52,.09)
    if kind=='vent':
        return np.tanh(noise(t,810,7500))*np.minimum(t/length,1)**2*gate(t,length,.03,.076)
    raise ValueError(kind)


def compose():
    s=Score(125,48)
    def line(at,kind,key,dur,gain,pan=0,send=.1):
        s.put(at,voice(kind,key,dur),gain,pan,send)

    # Offset the bass against the kick. Break down at the halfway point,
    # then answer the original three-note call one octave higher.
    roots=(29,29,30,29,25,25,27,30)
    calls=(((0,12,1.36),(1.75,19,.4),(2.5,13,.83)),
           ((.5,12,.28),(1,12,1.75),(3.5,10,.37)),
           ((0,8,.75),(1.5,13,.72),(2.75,15,.71)),
           ((0,12,2.4),(3.25,7,.42)))
    for b in range(48):
        start=b*4
        low=roots[b%8]
        quiet=b<4 or 24<=b<28 or b>=46
        drive=12<=b<24 or 32<=b<46
        line(start,'seam',0,3.98,.14,(-.29,.29)[b%2],.24)
        if b%2==0:
            line(start,'iron',low+12,6.6,.135,-.25,.4)
            line(start+.03,'iron',low+19,5.9,.105,.36,.4)
        if b%8==0:
            line(start,'hammer',43,1,.26,.1,.76)
            s.hit(start,'crash',.073,-.26,.38)
        if b%8==7 or b in (3,27,45):
            line(start+2,'vent',0,1.88,.18,.24,.49)
        if quiet:
            line(start,'furnace',low,3.25,.189)
            for i,k in enumerate([0,7,13,12]):
                line(start+i*.75,'hammer',k+53,.66,.102,(-.43,.39)[i%2],.86)
            continue
        kicks=(0,1,2,3) if drive else (0,1.5,2.75)
        for t in kicks:
            line(start+t,'piston',0,.52,.61,0,.019)
        for i in [1,3]:
            s.hit(start+i,'snare',.249,0,.13)
            line(start+i+.012,'hammer',51,.67,.092,.18,.44)
        for i in range(8):
            s.hit(start+i*.5,'open' if i%2 else 'hat',.067 if i%2 else .031,(-.35,.32)[i%2])
            if drive:
                s.hit(start+i*.5+.261,'hat',.028,(i%3-1)*.52)
        seq=(0,0,12,0,1,0,7) if b%2==0 else (0,0,-2,0,0,7,1)
        for i,t in enumerate((.33,.75,1.35,1.79,2.36,2.75,3.4)):
            if not drive and i in (2,4): continue
            line(start+t,'furnace',low+seq[i],.29 if i%2 else .4,.219,0,.023)
        if 8<=b<20 or 28<=b<44:
            for t,k,d in calls[b%4]:
                line(start+t,'arc',41+k,d,.142,-.12,.47)
                if b>=32:
                    line(start+t+.025,'iron',53+k,d*.8,.069,.28,.59)
        if drive and b%2:
            for i,key in enumerate((53,60,54,53)):
                line(start+2+i*.5,'hammer',key,.26,.068,.47-i*.29,.44)
        if b%8==7:
            for i in range(6):
                s.hit(start+3+i/6,'snare',.045+.02*i,.3-i*.1)
    s.finish('PressureVessel')


if __name__=='__main__':
    compose()
