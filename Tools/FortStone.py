"""Run in Blender. Periodic masonry and flagstones, including tangent normals."""
import bpy
import numpy as np
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / 'Saved' / 'Fort'
OUT.mkdir(exist_ok=True, parents=True)
N = 1024
rng = np.random.default_rng(6259)
Y, X = np.indices((N, N), dtype='f')/N


def noise(n):
    field = rng.standard_normal((n, n)).astype('f')
    px, py = X*n, Y*n
    x, y = px.astype(int), py.astype(int)
    a, b = px-x, py-y
    a, b = a*a*(3-2*a), b*b*(3-2*b)
    i, j = (x+1)%n, (y+1)%n
    return ((field[y,x]*(1-a)+field[y,i]*a)*(1-b)+(field[j,x]*(1-a)+field[j,i]*a)*b).astype('f')


def save(name, rgb, linear):
    img = bpy.data.images.new(name, N, N, alpha=False, float_buffer=False)
    img.colorspace_settings.name = 'Non-Color' if linear else 'sRGB'
    pixels = np.ones((N,N,4),dtype='f')
    pixels[:,:,:3] = np.clip(rgb,0,1)
    img.pixels.foreach_set(pixels.ravel())
    img.file_format = 'PNG'
    img.filepath_raw = str(OUT/(name+'.png'))
    img.save()
    img.pack()


def bake(paving):
    # Independent course height and stone width. Warp both edges in the same
    # periodic domain so the sides match even after normal reconstruction.
    name = 'T_Flagstone' if paving else 'T_Rubble'
    rows, cols = (8,7) if paving else (20,10)
    fine = noise(512)
    sand = rng.standard_normal((N,N)).astype('f')
    vein = noise(9)+.55*noise(22)+.38*noise(45)+.25*noise(92)
    rock = .44*noise(49)+.35*noise(96)+.25*noise(192)+.18*fine+.15*sand
    jitter = .55 if paving else 1.
    v = (Y+jitter*(noise(24)*.0014+noise(90)*.0009+rock*.0012))%1
    edges = np.linspace(0,1,rows+1)
    edges[1:-1] += rng.uniform(-.135,.135,rows-1)/rows
    r = np.searchsorted(edges,v,side='right')-1
    dy = np.minimum(v-edges[r],edges[r+1]-v)
    u = (X+rng.uniform(size=rows)[r]+jitter*(noise(39)*.0019+noise(161)*.0007))%1
    cuts = np.tile(np.linspace(0,1,cols+1),(rows,1))
    cuts[:,1:-1] += rng.uniform(-.27,.27,(rows,cols-1))/cols
    c = sum((u>=cuts[r,k]).astype('i') for k in range(1,cols))
    dx = np.minimum(u-cuts[r,c],cuts[r,c+1]-u)
    d = ((dx+1.e-7)**-4 + (dy+1.e-7)**-4)**(-.25)*N
    pocks = np.maximum(0,-rock-1.)
    dist = d - jitter*np.maximum(0,noise(88)*2.1+rock*2.7) - 1.65
    joint = np.clip(dist/2.,0,1)
    edge = np.clip(dist/9.,0,1)
    relief = 1-(1-edge)**2
    variation = rng.uniform(-1,1,(rows,cols))[r,c]
    surface = (1.55*relief + .7*joint + .42*variation*joint +
               .29*vein+.35*rock-.64*pocks+.076*sand)
    gradient = [(np.roll(surface,1,k)-np.roll(surface,-1,k))*.59 for k in (1,0)]
    normal = np.stack([*gradient,np.ones_like(d)],axis=-1)
    normal /= np.linalg.norm(normal,axis=-1,keepdims=True)
    save(name+'_N',normal*.5+.5,True)
    base = np.array([.50,.495,.485] if paving else [.47,.444,.419])
    value = (.115*variation+.034*vein+.085*rock+.021*sand-.14*pocks)*joint
    tint = (base+value[:,:,None])*(.45+.29*joint+.26*relief)[:,:,None]
    tint += (noise(7)*.035+variation*.033)[:,:,None]*[1,.3,-1]
    moss = np.clip(.47*noise(6)+.19*noise(34)+.18*fine-.63+.39*(1-relief),0,.84)
    tint = tint*(1-moss[:,:,None])+np.array([.24,.29,.135])*moss[:,:,None]
    save(name,tint,False)
    print("FORT baked",name, flush=True)



def bake_court():
    """Seamless sixteen-metre pavement. Both marbles share worn edges and dirt."""
    global rng
    rng = np.random.default_rng(945)
    cell = N//16
    grit = noise(640)*.43 + noise(480)*.35 + rng.standard_normal((N,N)).astype('f')*.28
    sediment = noise(7)*.64 + noise(14)*.37 + noise(35)*.19 + noise(130)*.12
    rough = noise(190)*.29 + noise(91)*.43 + grit*.65
    u = (X*16 + .009*rough + .006*noise(36))%16
    v = (Y*16 + .007*rough + .008*noise(31))%16
    a,b = u.astype('i'),v.astype('i')
    dx,dy = .5-abs(u-a-.5),.5-abs(v-b-.5)
    dist = np.minimum(dx,dy)*cell - np.maximum(0,rough*1.6-.41)
    edge = np.clip((dist-.75)/3,0,1)
    bevel = edge*(2-edge)
    pale = (a+b)%2
    fade = rng.uniform(-.027,.027,(16,16))[b,a]
    phase = (u+v*1.74)*.35 + sediment*.22 + rough*.025 + rng.random((16,16))[b,a]
    vein = np.maximum(1.-np.abs(np.sin(phase*6.28318))*9.,0)
    surface = 1.07*bevel + .28*rough + .11*grit + .25*sediment + 3.9*fade*bevel
    slopes = [(np.roll(surface,1,k)-np.roll(surface,-1,k))*.51 for k in (1,0)]
    normal = np.stack([*slopes,np.ones_like(u)],axis=-1)
    normal /= np.linalg.norm(normal,axis=-1,keepdims=True)
    save('T_Court_N',normal*.5+.5,True)
    base = np.array([.406,.426,.451])+pale[:,:,None]*[.126,.091,.057]
    value = fade + .026*sediment + .053*rough + .026*grit + .038*vein
    tint = (base + value[:,:,None])*(.61+.28*bevel+.11*edge)[:,:,None]
    save('T_Court',tint,False)
    print("FORT baked T_Court", flush=True)


def bake_all():
    bake(False)
    bake(True)
    bake_court()
    bake_wilds()
    bake_undercroft()


def relief(name, colour, height, strength):
    slopes = [(np.roll(height,1,k)-np.roll(height,-1,k))*strength for k in (1,0)]
    n = np.stack([*slopes, np.ones_like(height)],axis=-1)
    save('T_'+name+'_N', .5+.5*n/np.linalg.norm(n,axis=-1,keepdims=True), True)
    save('T_'+name, colour, False)


def bake_wilds():
    # Damp earth under rolling cushions of moss, broken up by fallen needles.
    global rng
    rng = np.random.default_rng(1284)
    grit = noise(512)*.45 + rng.standard_normal(X.shape).astype('f')*.39
    hummocks = noise(6)*.68+noise(17)*.43+noise(42)*.26+noise(105)*.22
    fibre = noise(231)*.56+grit
    moss = np.clip(.84+.68*hummocks+.24*fibre,0,1)
    colour = np.array([.258,.172,.105])+moss[:,:,None]*[.062,.236,.065]
    colour += (.059*hummocks+.058*fibre+.028*noise(95))[:,:,None]
    colour += noise(13)[:,:,None]*[.035,.014,-.017]
    height = 1.24*hummocks+.45*fibre+.15*grit
    for i in range(1650):
        x,y = rng.integers(0,N,2)
        t = rng.uniform(0,2*np.pi)
        u = np.arange(0,rng.uniform(6,23),.65)
        ix,iy = (x+u*np.cos(t)).astype(int)%N,(y+u*np.sin(t)+.008*u*u).astype(int)%N
        colour[iy,ix] = np.array([.58,.377,.155])*rng.uniform(.52,1.22)
        height[iy,ix] += .35
    relief('Moss',colour,height,.36)
    # Split longitudinal fibres. Warp periodically before carving the seams.
    u = X+.008*noise(5)+.003*noise(23)+.0016*noise(52)
    ridge = np.zeros_like(X)
    for i,j,amplitude in [(19,4,.65),(46,12,.54),(120,16,.21),(231,49,.16)]:
        field = rng.standard_normal((j,i)).astype('f')
        x,y = (u%1)*i,Y*j
        a,b = x.astype(int)%i,y.astype(int)%j
        v,w = x%1,y%1
        w = w*w*(3-2*w)
        f = (1-v)*((1-w)*field[b,a]+w*field[(b+1)%j,a])
        ridge += amplitude*(f+v*((1-w)*field[b,(a+1)%i]+w*field[(b+1)%j,(a+1)%i]))
    clefts = np.clip(-1.6*ridge-.38,0,1)
    bark = np.array([.333,.231,.156])+(.071*ridge-.091*clefts+.043*grit)[:,:,None]
    bark += np.maximum(0,noise(15)+grit*.35-.55)[:,:,None]*[.041,.095,.044]
    relief('Bark',bark,ridge*1.52-1.6*clefts+.29*grit,.47)


def bake_undercroft():
    # Rusty sandstone in pale lime mortar, with narrower levelling courses.
    global rng
    rng = np.random.default_rng(392)
    grit = noise(320)*.47+noise(121)*.46+noise(43)*.38+noise(499)*.22
    seam = noise(6)+noise(19)*.47+.3*grit
    edges = np.cumsum([0,5,8,7,3,6,9,6,4,8,8,7,4,9,6,5,5])/100
    v = (Y+.0025*noise(12)+.0017*grit)%1
    row = np.searchsorted(edges,v,side='right')-1
    u = (X+.003*noise(32)+.002*grit+rng.random(16)[row])%1
    widths = rng.uniform(.44,1.47,(16,8))
    cuts = np.cumsum(np.column_stack((np.zeros(16),widths)),axis=1)/widths.sum(axis=1)[:,None]
    col = sum(u>=cuts[row,i] for i in range(1,8))
    dx = np.minimum(u-cuts[row,col],cuts[row,col+1]-u)
    dy = np.minimum(v-edges[row],edges[row+1]-v)
    d = (np.maximum(dx,0)**.46*np.maximum(dy,0)**.54)*.21+np.minimum(dx,dy)*.79
    rim = np.clip((d*N-3.1+grit*2.35)/6,0,1)
    face = 1-(1-rim)**2
    tint = rng.uniform(-1,1,(16,8))[row,col]
    stone = np.array([.37,.32,.281])+tint[:,:,None]*[.139,.074,.035]
    colour = stone*face[:,:,None]+(1-face[:,:,None])*[.5,.465,.396]
    colour += (.085*grit+.035*seam-.137*rim*(1-rim))[:,:,None]
    relief('Mortar',colour,(2.75+tint*.4)*face+.62*grit+.23*seam,.55)
    # Bevelled octagonal slate with worn copper corner keys.
    x,y = [np.abs(((p*6+.005*grit)%1)-.5) for p in (X,Y)]
    octagon = np.minimum(.5-np.maximum(x,y),(.79-x-y)*.707)
    d = np.maximum(octagon,-octagon-.007)
    face = np.clip((d-.004)*33,0,1)
    patina = np.clip(.32+seam*.51,0,1)
    key = np.array([.64,.41,.177])+patina[:,:,None]*[-.43,-.056,.13]
    tile = np.array([.262,.302,.35])+(.027*noise(14)+.022*seam)[:,:,None]
    colour = np.where((octagon<0)[:,:,None],key,tile)*(.42+.58*face)[:,:,None]
    colour += (.041*grit+.078*np.exp(-abs(seam)*36))[:,:,None]
    relief('Vesper',colour,1.65*face+.22*grit+.19*seam,.6)
