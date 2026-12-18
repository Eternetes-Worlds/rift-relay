"""Vesper Keep. Original 48-bar electronic passacaglia in D minor, 128 BPM."""
from functools import lru_cache
import numpy as np
from Score import Score, TAU, hz, time, gate, noise, decay


@lru_cache(None)
def stop(kind, note, duration):
    f=hz(note)
    t=time(duration+(.42 if kind=='quill' else 1.15))
    w=TAU*f*t
    if kind=='quill':
        # Two courses, plucked off centre, with a lightly inharmonic bridge.
        x=.08*noise(t,2400,9800)*decay(t,140)
        for k in range(1,min(19,int(14800/f))):
            a=w*k*(1+.000018*k*k)
            x+=(np.sin(a)+.69*np.sin(a*1.0029))*np.sin(.41*k)/k**.94*np.exp(-(2.5+.86*k)*t)
        return x*gate(t,duration,.0013,.052)
    if kind=='pipes':
        x=sum(level*np.sin(w*ratio+.05*np.sin(t*21)) for ratio,level in
              [(1,.84),(2,.51),(3,.24),(4.009,.12),(6,.13),(8,.043)])
        return (x+.033*noise(t,1600,4900))*gate(t,duration,.084,.18)
    if kind=='bronze':
        return sum(a*np.sin(w*r)*decay(t,b,.004) for r,a,b in
                   [(.5,.36,.85),(1,.54,1.3),(1.2,.29,2.1),(2.01,.36,1.65),(2.78,.24,2.94),(4.14,.28,4.7)])
    if kind=='bass':
        x=sum((np.sin(w*k)+np.sin(w*k*.988))*(np.exp(-k*t*1.5)/k)
              for k in range(1,12))
        return np.tanh(.94*x)*gate(t,duration,.006,.029)
    raise ValueError(kind)


def compose():
    s=Score(128,48)

    def note(at,kind,key,length,gain,pan=0,send=.42):
        s.put(at,stop(kind,key,length*s.beat),gain,pan,send)

    # A descending ground supports two variations and an antiphonal middle eight.
    chords=[(38,57,62,65),(36,55,60,64),(34,53,58,62),(33,52,57,61),
            (31,55,58,62),(34,53,58,65),(36,55,60,64),(33,57,61,64)]
    lines=[
        [(0,74,1), (1.25,69,.65), (2,72,.5), (2.75,77,1.1)],
        [(0,76,1.1),(1.5,72,.38),(2,67,1.53)],
        [(.25,65,.66),(1,70,.87),(2,74,.68),(3,72,.73)],
        [(0,73,1.74),(2.25,69,.47),(3,64,.28),(3.5,67,.4)],
        [(0,70,.95),(1,69,.43),(1.5,67,.42),(2.25,62,1.2)],
        [(0,65,.4),(.5,70,1.1),(2,77,1.74)],
        [(0,76,.47),(.75,72,.65),(1.5,67,.43),(2.25,69,.55),(3,72,.66)],
        [(0,73,1.25),(1.5,76,.48),(2,69,.94),(3.25,73,.54)]]
    for b in range(s.bars):
        start,j=b*4,b%8
        root,low,mid,high=chords[j]
        voices=(root+12,low,mid,high,mid+12)
        full=8<=b<24 or 32<=b<46
        calm=b<4 or 24<=b<28 or b>=46
        if b in (0,8,24,32,40):
            note(start,'bronze',62,4,.205,-.29,.87)
        if b in (8,16,32,40):
            s.hit(start,'crash',.08,.22)
        for i,k in enumerate((low,mid,high)):
            shift=12 if 24<=b<32 and i==2 else 0
            note(start+.028*i,'pipes',k+shift,3.8,.047 if full else .072,(i-1)*.52,.62)
            if b>=16:
                s.play(start+.03*i,'strings',k-12,3.36,.071,(1-i)*.51,.49)
        seq=(0,2,1,3,2,1,2,3) if j%2==0 else (0,1,3,4,3,2,1,2)
        for i,idx in enumerate(seq):
            if 24<=b<28 and i%2:
                continue
            at=start+i*.5
            note(at,'quill',voices[idx],.43,.17 if i%2==0 else .109,(-.31,.27)[i%2])
            if (i+j)%4==2 and b<46:
                note(at+.25,'quill',voices[(idx+1)%5],.18,.084,.49)
        if not (8<=b<16 or b>=46):
            for at,pitch,length in lines[j]:
                note(start+at,'quill',pitch,length,.237,.08,.54)
                if 16<=b<32 or b>=40:
                    s.play(start+at,'strings',pitch,length,.117,-.16,.52)
                if b>=32:
                    s.play(start+at,'lead',pitch-12,length,.122,.31,.38)
        if calm:
            s.play(start,'sub',root,3.2,.174,send=0)
            s.hit(start,'dum',.181,-.1,.38)
            continue
        for i in range(4):
            t=start+i
            s.hit(t,'kick',.518,send=0)
            s.hit(t+.5,'open',.057,-.22)
            if i%2:
                s.hit(t,'snare',.259,.05,.164)
            if full:
                s.play(t+.238,'sub',root,.66,.23,send=0)
                note(t+.42,'bass',root+12,.392,.136,.035,.038)
                for k in range(4):
                    s.hit(t+k*.25+.016*(k%2),'hat',(.019,.032,.011,.036)[k],.23)
            else:
                s.play(t+.2,'sub',root,.63,.183,send=0)
        if j==7 or b==45:
            for i in range(8):
                s.hit(start+3+i/8,'snare',.038+.024*i,(i-4)*.105,.27)
        if b in (7,15,31,39):
            t=time(s.beat*4)
            s.put(start,noise(t,1700,12300)*(t/t[-1])**3,.088,.2,.44)
    s.finish('VesperKeep')


if __name__=='__main__':
    compose()
