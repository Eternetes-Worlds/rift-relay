"""Blender texture bake. Periodic 1K height fields, albedo and tangent normals."""
from pathlib import Path
import bpy
import numpy as np

OUT=Path(__file__).resolve().parents[1]/'Saved'/'Caldera'
OUT.mkdir(exist_ok=True,parents=True)
N=1024
Y,X=np.indices((N,N),dtype='f')/N
rng=np.random.default_rng(57221)


def field(n,m=None):
    m=m or n
    grid=rng.standard_normal((m,n)).astype('f')
    u,v=X*n,Y*m
    i,j=u.astype(int),v.astype(int)
    a,b=u-i,v-j
    a,b=a*a*(3-2*a),b*b*(3-2*b)
    r,s=(i+1)%n,(j+1)%m
    return (grid[j,i]*(1-a)*(1-b)+grid[j,r]*a*(1-b)+grid[s,i]*(1-a)*b+grid[s,r]*a*b).astype('f')


def save(name,col):
    img=bpy.data.images.new('T_'+name,N,N,alpha=False)
    if name.endswith('_N'):
        img.colorspace_settings.name='Non-Color'
    data=np.ones((N,N,4),dtype='f')
    data[:,:,:3]=np.clip(col,0,1)
    img.pixels.foreach_set(data.ravel())
    img.file_format='PNG'
    img.filepath_raw=str(OUT/(img.name+'.png'))
    img.save()
    img.pack()
    print('RIFT',img.name,flush=True)


def maps(label,col,h):
    n=np.stack([np.roll(h,1,1)-np.roll(h,-1,1),np.roll(h,1,0)-np.roll(h,-1,0),np.ones_like(h)],axis=-1)
    save(label,col)
    save(label+'_N',.5+.5*n/np.linalg.norm(n,axis=-1,keepdims=True))


def smooth(x):
    x=np.clip(x,0,1)
    return x*x*(3-2*x)


def cellular(x,y,n):
    # Distance to two closest seeds. Their difference tracks cooling joints.
    offsets=rng.uniform(.09,.91,(n,n,2)).astype('f')
    u,v=x*n,y*n
    i,j=np.floor(u).astype(int),np.floor(v).astype(int)
    a,b=u-i,v-j
    first=second=5.
    for s in (-1,0,1):
        for t in (-1,0,1):
            p=offsets[(j+t)%n,(i+s)%n]
            d=(s+p[:,:,0]-a)**2+(t+p[:,:,1]-b)**2
            second=np.minimum(second,np.maximum(first,d))
            first=np.minimum(first,d)
    return np.sqrt(first),np.sqrt(second)-np.sqrt(first)


def bake():
    grit=rng.standard_normal(X.shape).astype('f')
    oxide=.55*field(8)+.3*field(34)+.18*field(160)
    noise=grit*.52+field(360)*.38
    scratches=smooth((field(7,780)-1.4)*1.6)+smooth((field(690,12)-2.15)*2.1)
    steel=.57+.055*oxide+.025*noise+.04*field(6,940)+.11*scratches
    maps('Alloy',steel[:,:,None]*[.95,.99,1.04],.046*noise+.063*scratches+.02*oxide)

    # A two by two assembly of clipped plate panels, fasteners, drains and slots.
    u,v=np.abs(X*2%1-.5),np.abs(Y*2%1-.5)
    d=np.minimum(.493-np.maximum(u,v),(.911-u-v)*.707)
    bevel=smooth(d*90)
    recess=smooth((.011-np.abs(d-.043))*210)
    bolt=np.hypot(u-.399,v-.399)
    screw=smooth((.023-bolt)*220)
    cap=smooth((.015-bolt)*320)
    slot=smooth((.005-np.abs(v-.399))*420)*cap
    indent=smooth((.006-abs(np.maximum(u-.215,v-.339)))*310)
    vent=smooth((.377-v)*180)*smooth((v-.309)*190)*smooth((.17-u)*200)
    fins=smooth((.009-abs((u+.016)% .032-.016))*250)*vent
    edgewear=smooth((.005-abs(d-.011))*300)*smooth(noise+oxide+.32)
    grip=smooth((.26-v)*100)*smooth((.327-u)*70)*smooth((.0025-abs((u+v)% .027-.0135))*560)
    h=1.2*bevel-.58*recess-.62*screw+.49*cap-.32*slot-.6*indent-.87*fins+.13*grip+.03*noise
    lum=.21+.32*bevel-.21*recess-.22*screw+.36*cap-.28*slot-.16*indent-.26*fins+.035*grip+.24*edgewear
    col=lum+.05*oxide+.027*noise+.044*scratches
    maps('Deck',col[:,:,None]*[.88,.96,1.04],h)

    warp=lambda: .035*field(5)+.011*field(12)+.004*field(28)+.0017*field(66)+.00072*noise
    a,b=X+warp(),Y+warp()
    _,joint=cellular(a,b,6)
    pores,_=cellular(X+.002*field(36),Y+.002*field(56),42)
    pits=1-smooth((pores-.08+.055*noise+.084*oxide)*4.7)
    ridge=smooth(joint*8)
    basalt=field(13)+.6*field(47)+.4*field(130)
    h=.95*ridge+.36*basalt-.82*pits+.19*noise
    lum=.265+.062*basalt+.047*noise+.084*ridge-.19*pits
    maps('Scoria',lum[:,:,None]*[1.04,.97,.94],h)
    _,vein=cellular(b,a,16)
    heat=1-smooth(joint*2.35)
    small=1-smooth(vein*6.8)
    melt=np.clip(heat+.17*basalt+small*.43+.073*noise,0,1)
    save('Magma',np.stack([melt,smooth(.5+oxide*.36+.19*basalt),
                           np.clip(.46+.32*noise+.2*small,0,1)],axis=-1))


if __name__=='__main__':
    bake()
