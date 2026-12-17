"""Blender 5.3 • Rift Relay armory. Run in background, -- build export render.
Coordinates in the tables are gameplay space (+X forward, +Y right, Z up).
A collection is a kit. Its origin is the pivot shared by all moving pieces.
"""
import bpy
import bmesh
import math
import sys
from math import sin, cos, pi, radians
from mathutils import Vector as V, Euler, Matrix
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'Saved/Armory'
OUT.mkdir(exist_ok=True, parents=True)
FILE = ROOT / 'Art/Armory.blend'
ARGS = sys.argv[sys.argv.index('--')+1:]
TAU = 2*pi
# 0 elastomer, 1 satin alloy, 2 polished trim, 3 ceramic, 4 emitter
PALETTE = {
    'coal': ('0c1422',0), 'grip': ('222e42',0), 'slate': ('394b68',1),
    'blued': ('172440',1), 'titan': ('7087a1',1), 'steel': ('b3cbde',1),
    'silver': ('d7e6f4',1), 'neck': ('f0f8ff',2), 'snow': ('edf4ff',3),
    'gold': ('ffaf36',1), 'copper': ('c05b1d',1), 'ice': ('52fcff',4),
    'lamp': ('fff4c9',4), 'aqua': ('00c7db',3), 'royal': ('15359a',3),
    'blue': ('216dff',3), 'sky': ('57bcff',4), 'orange': ('ff820d',3),
    'amber': ('ffbc21',3), 'honey': ('ffce42',4), 'ruby': ('ac1835',3),
    'red': ('fb3924',3), 'fire': ('ff5a14',4), 'pink': ('ff2856',4),
    'lime': ('50ffa5',4), 'jade': ('00946c',3), 'deep': ('045167',3),
    'purple': ('652ab4',3), 'violet': ('db53ff',4), 'berry': ('ce0745',3)
}


def materials():
    for key,(hexcode,k) in PALETTE.items():
        rgb = tuple(((int(hexcode[j:j+2],16)/255+.055)/1.055)**2.4 for j in (0,2,4))
        m=bpy.data.materials.new(key)
        m['finish']=k
        m.diffuse_color=(*rgb,1)
        m.use_nodes=True
        bs=m.node_tree.nodes.get('Principled BSDF').inputs
        bs['Base Color'].default_value=m.diffuse_color
        bs['Metallic'].default_value=[.08,.68,.76,.25,.16][k]
        bs['Roughness'].default_value=[.63,.32,.18,.31,.26][k]
        if k==3:
            bs['Coat Weight'].default_value=.44
        if k==4:
            bs['Emission Color'].default_value=m.diffuse_color
            bs['Emission Strength'].default_value=2.2


def kit(name):
    global collection
    collection=bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)


verts, faces, shades = [], [], []


def finish(name):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata([(x,-y,z) for x,y,z in verts],[],faces)
    mesh.update()
    keys=list(dict.fromkeys(shades))
    for k in keys:
        mesh.materials.append(bpy.data.materials[k])
    for f,k in zip(mesh.polygons,shades):
        f.material_index=keys.index(k)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bmesh.ops.triangulate(bm,faces=list(bm.faces),quad_method='BEAUTY',ngon_method='BEAUTY')
    bm.to_mesh(mesh)
    bm.free()
    for f in mesh.polygons:
        f.use_smooth=True
    mesh.set_sharp_from_angle(angle=radians(34))
    obj=bpy.data.objects.new(name,mesh)
    collection.objects.link(obj)
    print('ARMORY',name,len(mesh.polygons),'triangles')
    verts.clear()
    shades.clear()
    faces.clear()


def skin(k,rows,cap=True):
    n=len(rows[0])
    base=len(verts)
    def face(ids):
        faces.append(ids)
        shades.append(k)
    if cap:
        face(list(range(base+n-1,base-1,-1)))
    for i,row in enumerate(rows):
        assert len(row)==n
        a=len(verts)
        if i:
            for j in range(n):
                b=(j+1)%n
                face((a+j-n,a+b-n,a+b,a+j))
        verts.extend(row)
    if cap:
        face(list(range(a,a+n)))


def rot(x=0,y=0,z=0):
    return Euler(tuple(map(radians,(x,y,z)))).to_matrix()


def chamfer(a,b,c):
    c=min(a*.92,b*.92,c)
    return [(a,b-c),(a-c,b),(-a+c,b),(-a,b-c),(-a,-b+c),(-a+c,-b),(a-c,-b),(a,-b+c)]


def box(k,p,size,b=.14,pitch=0,roll=0,yaw=0):
    a,d,h=[s*.5 for s in size]
    e=min(b,a*.63,d*.63,h*.63)
    m=rot(roll,-pitch,yaw)
    skin(k,[[V(p)+m@V((x,y,z)) for x,y in chamfer(a-t,d-t,max(.01,b-t*.55))]
            for z,t in [(-h,e),(-h+e,0),(h-e,0),(h,e)]])


def hull(k,sections):
    # Stations along the barrel. Each gives x, half-width, bottom, top and chamfer.
    skin(k,[[(x,y,z+(low+high)*.5) for y,z in chamfer(w,(high-low)*.5,b)]
            for x,w,low,high,b in sections])


def plate(k,path,y,width,b=.1):
    # Variable bevel on the outer face of an extruded silhouette.
    mx=sum(x for x,z in path)/len(path)
    mz=sum(z for x,z in path)/len(path)
    a=width*.5
    e=min(a*.7,b)
    sx=min(.22,b/max(abs(x-mx) for x,z in path))
    sz=min(.22,b/max(abs(z-mz) for x,z in path))
    skin(k,[[(x+(mx-x)*sx*t,y+dy,z+(mz-z)*sz*t) for x,z in path]
            for dy,t in [(-a,1),(-a+e,0),(a-e,0),(a,1)]])


def lathe(k,p,stations,axis='x',n=24,turn=0,cap=True):
    m={'x':rot(0,90),'y':rot(-90),'z':rot()}[axis]
    angles=[TAU*i/n+radians(turn) for i in range(n)]
    skin(k,[[V(p)+m@V((cos(t)*r,sin(t)*r,d)) for t in angles] for d,r in stations],cap)


def drum(k,p,r,h,axis='x',n=24,b=.12,turn=0):
    a=h*.5
    e=min(b,a*.7,r*.48)
    lathe(k,p,[(-a,r-e),(-a+e,r),(a-e,r),(a,r-e)],axis,n,turn)


def ring(k,p,r,w,h,axis='x',n=28,b=.12):
    a=h*.5
    e=min(b,a*.5,w*.38)
    i=r-w
    profile=[(-a,i+e),(-a,r-e),(-a+e,r),(a-e,r),(a,r-e),(a,i+e),(a-e,i),(-a+e,i)]
    lathe(k,p,profile+[profile[0]],axis,n,cap=False)


def screw(x,y,z,r=.32):
    side=1 if y>0 else -1
    drum('coal',(x,y,z),r,.12,'y',10,.03)
    drum('steel',(x,y+.065*side,z),r*.73,.08,'y',6,.02)
    drum('blued',(x,y+.108*side,z),r*.34,.034,'y',6,.008)


def badge(x,y,z,r,k):
    for j,c in enumerate(('coal','gold','blued',k)):
        t=r*[1,.85,.66,.42][j]
        plate(c,[(x-t*.72,z),(x,z+t),(x+t*.72,z),(x,z-t)],y+math.copysign(.07*j,y),.13,.04)


def slots(k,at,count,step,size,pitch=0):
    for i in range(count):
        box(k,V(at)+V(step)*i,size,.055,pitch)


def muzzle(x,y,z,r,glow):
    p=(x,y,z)
    ring('slate',p,r,r*.39,r*1.55,n=12)
    ring('steel',(x+.66*r,y,z),r*1.03,r*.28,r*.23,n=12)
    ring('coal',(x+.47*r,y,z),r*.76,r*.2,r*.66)
    ring(glow,(x+.78*r,y,z),r*.68,r*.055,.08)
    drum('coal',(x-.15*r,y,z),r*.72,.2)


def eagle():
    kit('Eagle')
    # Slab-sided frame, swept beavertail, bowed guard and recessed trigger.
    plate('steel',[(-10,1.15),(-7,1.28),(9.8,1.28),(9.4,-1.23),(5.5,-1.75),
                   (3.7,-1.72),(-3,-1.25),(-6.8,-1.15),(-7.8,-.4),(-10.2,.12)],0,3.8,.19)
    plate('silver',[(-2.2,-1),(4.6,-1.3),(4.6,-2.8),(3.8,-4.2),(2.6,-4.9),
                    (-2.2,-4.9),(-2.2,-4.34),(2.6,-4.34),(3.35,-3.95),(3.91,-2.6),
                    (3.5,-1.8),(-2.2,-1.6)],0,1.38,.11)
    plate('blued',[(-.5,-1.3),(1,-1.4),(.45,-2.85),(1.2,-3.95),(.6,-3.9),(-.26,-3)],0,.88,.1)
    plate('blued',[(-7.1,-.4),(-2.4,-.92),(-1.3,-4.6),(-3.9,-12.4),(-10,-12.4),
                   (-9.8,-11.2),(-7.5,-3.3),(-8.2,-1.6)],0,4,.34)
    for s in (-1,1):
        plate('grip',[(-7.2,-1.65),(-3.5,-1.98),(-2.4,-4.4),(-4.5,-11.98),
                      (-9.55,-11.98),(-9.45,-10.65),(-7.37,-3.6)],s*1.94,.76,.33)
        for j in range(12):
            z=-5.15-j*.52
            box('coal',(-5+(z+5)*.298,2.32*s,z),(3.95,.13,.18),.06,-6)
        badge(-5.6,s*2.39,-7,1.26,'gold')
        screw(-7,2.34*s,-10.69,.42)
        drum('slate',(-2,2.08*s,-2.88),.51,.44,'y',20)
        box('titan',(-3,1.97*s,-.17),(4,.28,.7),.12)
        slots('grip',(-4.66,s*2.14,-.17),6,(.36,0,0),(.16,.09,.55),-13)
        box('blued',(4.92,1.94*s,-.3),(1.43,.31,.92))
        screw(4.96,s*2.07,-.29,.37)
    # Fixed faceted barrel and continuous top rib.
    hull('silver',[(2.82,1.85,.94,5.08,.74),(3.26,2.05,.94,5.05,.85),
                   (5.4,2.02,.9,4.87,1.05),(16.66,1.78,-.44,4.89,.84),(17,1.59,-.3,4.7,.76)])
    hull('steel',[(2.76,1.1,4.6,5.23,.13),(16.95,1.1,4.55,5.23,.13)])
    for i in range(9):
        box('silver',(3.53+i*1.45,0,5.31),(1.1,2.35,.42),.095)
    box('blued',(16,0,5.74),(1.76,.51,1.06),.11)
    box('ice',(15.1,0,5.93),(.06,.25,.32),.02)
    drum('slate',(16.99,0,2.38),1.31,.1)
    ring('neck',(17.07,0,2.38),1.21,.26,.12)
    drum('coal',(17.09,0,2.38),.99,.16)
    for s in (-1,1):
        box('titan',(12.91,s*1.79,1.36),(6.7,.19,.32),.08,-4)
        slots('gold',(14.81,s*1.91,2.38),3,(.51,0,0),(.23,.1,.79),-24)
    plate('blued',[(-9,2),(-10.11,4.1),(-11.44,4.35),(-11.42,3.4),(-10.1,1.9),(-9.5,1.3)],0,1,.12)
    slots('titan',(-11.32,0,4.28),4,(.27,0,0),(.14,1.04,.21))
    finish('Eagle')
    hull('silver',[(-9.38,1.82,1.24,4.93,.7),(-8.66,2.19,1.19,5.28,.71),
                   (-.65,2.19,1.19,5.28,.71),(2.74,2.06,1.19,5.1,.66)])
    box('titan',(-.34,0,5.24),(4.19,2.51,.18),.085)
    box('blued',(-1.9,0,5.33),(.21,2.46,.06),.03)
    for s in (-1,1):
        slots('slate',(-7.91,2.19*s,2.61),9,(.59,0,0),(.25,.095,2.35),-14)
        box('titan',(-7.51,s*2.29,3.58),(2.34,.5,.75),.19,-21)
        drum('blued',(-8.26,s*2.48,3.82),.54,.39,'y',14)
        drum('gold',(-8.26,s*2.69,3.82),.35,.09,'y',12)
        box('slate',(-.36,s*2.17,2.88),(4.6,.12,1.17),.09)
        slots('steel',(-2.19,s*2.25,2.87),3,(.58,0,0),(.32,.08,.64),-24)
        box('gold',(1.12,s*2.25,2.88),(1.59,.08,.25),.025)
    drum('blued',(-9.4,0,2.85),1.17,.25)
    drum('titan',(-9.56,0,2.85),.83,.23)
    box('blued',(-8.57,0,5.34),(1.65,3.71,.55),.15)
    for s in (-1,1):
        box('grip',(-8.97,s*1.17,5.83),(1.32,1.33,.91),.13)
        drum('ice',(-9.66,s*1.15,5.86),.24,.11,n=12,b=.03)
    finish('EagleSlide')
    plate('slate',[(-5,-1.9),(-2.33,-2.2),(-5.25,-12.86),(-8.88,-12.86)],0,2.71,.18)
    for s in (-1,1):
        for i in range(5):
            drum('coal',(-4.3-.51*i,s*1.35,-3.91-1.74*i),.27,.1,'y',10,.02)
    box('blued',(-7.11,0,-12.81),(6.44,4.24,1.1),.31)
    box('gold',(-7.17,0,-12.69),(6.54,4.28,.22),.09)
    finish('EagleMag')

def edge():
    kit('Edge')
    # A swept tanto with a shallow recurve. The spine and edge meet at a single ridge.
    drum('blued',(0,0,0),2.02,16,n=10,b=.4)
    for i in range(-4,5):
        drum('grip',(1.46*i,0,0),2.21,1.28,n=10,b=.26)
    for x in (-7.68,6.88):
        drum('gold',(x,0,0),2.36,1.12,n=10)
        drum('ice',(x-.4,0,0),2.42,.19,n=10)
    ring('slate',(-9.64,0,0),2.47,1.06,2.38,'y',18,.21)
    plate('silver',[(5.7,4.2),(7.13,4.9),(8.64,2),(8.28,-2.16),(10.16,-5.51),(8.72,-5.37),
                    (6.63,-3.37),(6,-1.9)],0,3.98,.37)
    path=[(7.81,2.67),(13,3.11),(14,2.64),(21,2.66),(26,3.33),(35.5,4.1),(26,-2.22),
          (17.2,-2.92),(11,-2.07),(10.38,-2.82),(7.8,-2.48)]
    plate('neck',path,0,1.11,.38)
    for s in (-1,1):
        plate('blued',[(7.93,2.49),(13,2.9),(14,2.39),(21,2.45),(26,3.09),(34.71,3.87),
                       (24,-.22),(17,-1),(8,-1.38)],s*.52,.24,.14)
        plate('aqua',[(10,1.41),(21,1.49),(30.58,3.12),(23.16,.62),(14.41,.03),(10,.43)],s*.66,.14,.08)
        plate('ice',[(11,1.36),(21,1.4),(30.34,3),(22,.99),(11,.86)],s*.74,.08,.04)
        slots('gold',(10.1,.69*s,.25),3,(1.05,0,0),(.38,.17,3.13),-27)
        badge(7,s*2.03,0,1.58,'ice')
    finish('Edge')


def frame(color,light):
    plate('grip',[(-12,0),(-7,0),(-7,-3.75),(-9,-12),(-14,-12),(-14,-10)],0,4.48,.67)
    box('blued',(-11.64,0,-12.1),(5.91,4.84,1.64),.33)
    box('slate',(-4.81,0,-5.45),(6.36,1.41,.72))
    box('slate',(-2.01,0,-3.04),(.78,1.41,5.12),.17,10)
    box('gold',(-5.63,0,-2.74),(.89,1.1,3.58),.16,-17)
    for s in (-1,1):
        slots('coal',(-10.2,2.2*s,-4.74),5,(-.29,0,-1.43),(4.33,.24,.58),-15)
    # Backplate facing the camera. A broken luminous diamond is repeated on armor.
    hull('blued',[(-16.75,2.94,-.43,6.03,.96),(-16,3.6,-1,6.7,1.55),(-13.5,3.6,-1,6.7,1.46)])
    box('slate',(-16.8,0,3.7),(.43,4.99,3.09),.2)
    box('coal',(-17,0,3.7),(.49,4.37,2.64),.19)
    for j in range(3):
        box(light,(-17.27,(j-1)*1.12,3.74),(.09,.66,1.54),.04,0,23)
    for y in (-2.32,2.32):
        drum('titan',(-16.82,y,1.05),.37,.31,n=8)
    for s in (-1,1):
        plate(color,[(-15.84,5.78),(-12.17,6.58),(-10,1.1),(-12,-1),(-15.48,-.64)],s*3.47,.56,.27)
        screw(-14.18,s*3.79,.65,.44)


def pulse():
    kit('Pulse')
    frame('blue','sky')
    # Open triangular shoulder rest with a low comb. No optic.
    hull('slate',[(-29,2.06,1.6,5.44,.59),(-25,2.84,1.6,5.89,.63),(-16,2.67,1.6,5.89,.69)])
    plate('royal',[(-26.66,-3.32),(-23.73,-3.71),(-13.9,.26),(-14.38,1.53)],0,3.57,.28)
    box('grip',(-28.14,0,.62),(3.39,5.2,12.61),.65,-9)
    box('blue',(-26.27,0,.88),(1.6,5.65,11.44),.39,-9)
    hull('blued',[(-14.9,3.29,-1.5,6.47,1.14),(-6,3.63,-1.71,6.75,1.12),
                  (7,3.54,-1.83,6.36,.98),(12,2.61,.14,5.8,1.07)])
    plate('royal',[(-14.9,3.47),(-12.24,6.08),(5.18,6.08),(8.6,1.2),(6,-2.7),(-1,-2.58),(-3,.66),(-11,.54)],0,7.53,.39)
    hull('snow',[(-15.4,2.42,5.96,6.49,.18),(-12.65,3.87,4.19,7.55,.91),(4.04,3.87,4.19,7.55,.91),(7.4,3.45,5.63,7.04,.45)])
    box('blued',(-2,0,7.5),(19,3.98,.47),.18)
    slots('titan',(-10.41,0,7.83),10,(1.78,0,0),(1.23,3.91,.37))
    drum('blued',(17,0,2.92),1.97,24,n=12)
    hull('blue',[(6,3.57,-.2,6.3,1.08),(9,4.03,-.86,7.08,1.09),
                 (19,3.93,-.7,6.72,1.08),(22,3.32,.68,5.71,.91)])
    box('slate',(14,0,6.94),(12.48,3.26,.66))
    slots('blued',(9,0,7.38),7,(1.63,0,0),(1.14,3.41,.57))
    for s in (-1,1):
        plate('blue',[(-12.87,4.63),(2.93,4.57),(5,.29),(2,-1.68),(-.74,-1.69),(-3.1,.77),(-10,.64)],s*3.81,.68,.26)
        box('blued',(-5.73,4.13*s,3.07),(10.52,.38,1.69),.23)
        slots('sky',(-9.55,s*4.34,3.08),3,(1.45,0,0),(.84,.09,1.07),-22)
        box('titan',(-8.51,s*3.9,5.76),(7.47,.21,.53))
        badge(1.11,s*4.19,1.72,1.95,'sky')
        slots('blued',(9.7,4*s,3.23),5,(2.21,0,0),(1.33,.33,4.5),-21)
        slots('sky',(10.11,4.19*s,4.44),5,(2.21,0,0),(.49,.08,1.07),-21)
        box('snow',(14.28,s*4.08,.56),(10.77,.35,.47))
        screw(-9.43,4.21*s,1.14)
        screw(5,3.88*s,3)
        screw(20.3,3.84*s,2.49)
    for i in range(4):
        drum('slate' if i!=2 else 'sky',(22.25+i*.88,0,2.92),2.31,.53,n=12)
    muzzle(30,0,2.92,2.81,'sky')
    finish('Pulse')
    for s in (-1,1):
        box('titan',(-2,4.38*s,3.05),(4.1,.55,1.2))
        box('slate',(-3.48,5*s,3.04),(1.76,1.42,1.51),.31)
        box('ice',(-4.36,5*s,3.04),(.1,1,.48),.04)
    finish('PulseBolt')
    plate('grip',[(.46,-1.38),(6.37,-1.38),(6.58,-7.11),(8.22,-14.11),(2.02,-15.08),(.54,-8.4)],0,5.42,.36)
    for s in (-1,1):
        slots('titan',(1.69,s*2.69,-6.47),3,(1.52,0,0),(.67,.23,7.51),6)
        slots('sky',(2.41,s*2.71,-11.08),3,(1.47,0,0),(.88,.16,1.46),13)
    box('blue',(5.03,0,-14.22),(7.46,6.14,2.21),.34,10)
    box('coal',(5.22,0,-15.31),(7.55,6.27,1.13),.31,10)
    finish('PulseMag')


def prism():
    kit('Prism')
    frame('orange','honey')
    box('blued',(-19.1,0,1.23),(11.64,5.51,7.64),.87,16)
    box('orange',(-19.6,0,2.48),(8.22,5.8,4.49),.59,16)
    box('grip',(-24.6,0,-.55),(3.31,6.14,13.43),.64,-11)
    hull('blued',[(-15,3.3,-1.55,6.5,1.22),(-10,4.52,-2.06,7.36,1.2),
                  (3.99,5.84,-2.79,7.92,1.26),(8,5.41,-1.1,7.41,.72)])
    hull('orange',[(-14.21,3.11,2.1,6.4,1),(-9,4.66,.25,7.68,1.31),
                   (2.31,5.89,-1.1,8.48,1.08),(4.31,5.91,0,8.46,1.22)])
    box('blued',(-2,0,8.16),(13,4.93,1.06))
    slots('slate',(-7.62,0,8.76),6,(2.16,0,0),(1.24,4.34,.5))
    for s in (-1,1):
        y=s*3
        drum('blued',(16,y,4.38),2.93,24,n=24)
        drum('steel',(12,y,4.38),3,10,n=16)
        for j in range(3):
            drum('titan',(17+j*1.98,y,4.38),3.12,.84,n=16)
        drum('orange',(23,y,4.38),3.14,3.79,n=16)
        drum('honey',(24,y,4.38),3.19,.67,n=16)
        muzzle(28,y,4.38,3.31,'honey')
        plate('slate',[(-10,5.91),(1.24,6.07),(2.14,3.21),(-5.66,1.46)],s*5.45,.81,.21)
        slots('honey',(-6.1,s*5.91,4.45),3,(1.69,0,0),(.81,.15,2.12),-28)
        drum('blued',(3.39,s*6.05,3.95),2.39,.92,'y',12)
        ring('gold',(3.39,s*6.58,3.95),1.87,.47,.35,'y',12)
        badge(3.39,s*6.69,3.95,1.18,'honey')
        screw(1.5,6.14*s,.73,.47)
        screw(1.5,6.14*s,7.24,.47)
    box('slate',(6,0,3.96),(3.1,12.66,9.21),.72)
    box('snow',(6,0,4.31),(1.74,12.76,8.8),.42)
    box('amber',(16,0,7.61),(19,1.3,.73),.23)
    drum('blued',(14.66,0,.1),1.72,17)
    finish('Prism')
    hull('orange',[(8.4,4.59,-4.16,.86,.75),(9,5.51,-4.94,1.43,1.41),
                   (19.5,5.5,-4.94,1.43,1.41),(21.64,4.91,-3.27,1.19,.8)])
    slots('grip',(10.1,0,-2.19),5,(2.08,0,0),(.99,11.47,6.29),10)
    box('amber',(20.1,0,-1.31),(1.23,11.6,5.72),.46)
    finish('PrismPump')
    drum('grip',(2,0,-7.13),5.41,9.41,'y',16,b=.47)
    for s in (-1,1):
        drum('slate',(2,s*4.73,-7.13),5.07,.69,'y',16)
        ring('amber',(2,s*5.16,-7.13),4.37,.71,.53,'y',16)
        for j in range(6):
            a=TAU*j/6
            drum('honey',(2+2.6*cos(a),s*5.26,-7.13+2.6*sin(a)),.63,.43,'y',10)
        screw(2,s*5.3,-7.13,.91)
    finish('PrismMag')

def nova():
    kit('Nova')
    frame('red','fire')
    drum('blued',(5,0,0),7.88,36,b=.68)
    drum('slate',(-12,0,0),8.36,3,n=12,b=.41)
    drum('red',(-8,0,0),8.97,6,n=12,b=.43)
    drum('blued',(-13,0,0),7.76,2.38,n=12)
    ring('fire',(-14.21,0,0),6.81,.49,.5,n=24)
    drum('grip',(-14.61,0,0),5.41,.84,n=12)
    drum('red',(13,0,0),9.31,9.41,n=12,b=.47)
    drum('snow',(17.43,0,0),9.24,2.1,n=12)
    for s in (-1,1):
        plate('red',[(-10,-5.51),(-4,-7.22),(15,-7.24),(17,-3.39),(12,-1.85),(-4,-2.14)],s*6,2.5,.51)
        slots('grip',(9.9,9.04*s,0),4,(1.75,0,0),(.93,.68,5.25),-17)
        box('titan',(-3,4.42*s,8.05),(16,2.36,2.48),.35)
        box('grip',(-3,4.45*s,9.34),(14,1.59,.48))
        slots('fire',(-8,4.45*s,9.61),4,(2.81,0,0),(1.72,.97,.19))
    box('blued',(1.83,0,8.14),(12.79,7.3,1.26),.36)
    drum('slate',(1.93,0,8.97),3.49,.6,'z',10)
    ring('gold',(1.93,0,9.3),2.88,.5,.5,'z',10)
    box('fire',(1.93,0,9.46),(2.32,2.32,.41),.14,0,0,45)
    muzzle(26,0,0,8.77,'fire')
    finish('Nova')
    ring('slate',(22,0,0),10.02,1.14,7.73,n=24)
    for j in range(12):
        t=j*30
        for k,r,w,h,x in [('blued',9.76,3.98,2.09,23),('red',10.98,3.44,1.28,23),
                          ('fire',10.07,2.74,1.35,18.48),('gold',11.61,2.76,.49,25.32)]:
            p=(x,-sin(radians(t))*r,cos(radians(t))*r)
            box(k,p,(8.62 if k in ('blued','red') else 1.07,w,h),.24,0,t)
    finish('NovaRotor')
    # A sealed reactor cartridge inserted from the side.
    drum('slate',(1.78,0,0),6.37,18.43,'y',12,b=.49)
    for s in (-1,1):
        y=s*9.16
        drum('red',(1.78,y,0),6.25,1.15,'y',12)
        ring('blued',(1.78,y+s*.68,0),5.54,1.53,.81,'y',12)
        drum('fire',(1.78,y+s*.78,0),3.74,.81,'y')
        ring('gold',(1.78,y+s*1.14,0),3.41,.39,.62,'y',12)
        drum('blued',(1.78,y+s*1.21,0),2.56,.65,'y',8)
        badge(1.78,y+s*1.62,0,1.87,'lamp')
    finish('NovaCell')


def med():
    kit('Med')
    box('blued',(0,0,-4),(80,29,55),6)
    box('grip',(0,0,29),(37,13,8),2.4)
    for s in (-1,1):
        box('grip',(s*16,0,23),(8,12,16),2,12*s)
        box('snow',(0,s*13,-4),(78,11,53),4)
        box('deep',(0,s*18,-4),(45,5,45),4)
        drum('jade',(0,s*21,-4),20,4,'y',12,b=1.3)
        box('lime',(0,s*24,-4),(11,4.4,34),1)
        box('lime',(0,s*24,-4),(34,4,11),1)
        for t in (-1,1):
            box('jade',(t*32,19*s,-4),(11,4,36),1)
            slots('lime',(t*32,21*s,-14),4,(0,0,7),(6,2,4))
            box('gold',(t*26,0,22),(11,38,5),1)
            box('slate',(t*31,s*15,-27),(15,12,12),2)
            screw(t*31,21*s,-27,2.7)
    finish('Med')


def shields(superior):
    name='Aegis' if superior else 'Shield'
    kit(name)
    size=1.66 if superior else 1
    shape=[(0,39),(40,30),(38,-3),(30,-19),(0,-43),(-30,-19),(-38,-3),(-40,30)]
    for k,r,d in [('blued',1,21),('gold' if superior else 'steel',.95,24),('ice',.85,26),('royal',.78,29)]:
        plate(k,[(x*size*r,z*size*r) for x,z in shape],0,d,1.7)
    for s in (-1,1):
        for t in (-1,1):
            plate('gold' if superior else 'snow',[(x*size*t,z*size) for x,z in [(0,36),(38,28),(36,20),(0,29)]],s*13,5,1.1)
            if superior:
                for j in range(3):
                    path=[(56,44-j*21),(115-10*j,70-j*26),(98-11*j,45-j*25),(55,26-j*21)]
                    plate('gold',[(x*t,z) for x,z in path],0,12,2)
                    for f in (-1,1):
                        plate('lamp',[(t*x,z) for x,z in [path[0],(103-10*j,61-j*26),(56,36-j*21)]],f*6,1.83,.5)
        if superior:
            badge(0,s*15,1,39,'ice')
            plate('gold',[(-34,-13),(0,-40),(34,-13),(26,-31),(0,-54),(-26,-31)],s*14.5,4,1)
        else:
            for z in (18,1):
                plate('ice',[(-20,z),(0,z-10),(20,z),(20,z-9),(0,z-20),(-20,z-9)],s*15.3,3.8,.85)
    finish(name)


def heart():
    kit('Heart')
    heartline=[(0,43),(16,56),(34,60),(56,54),(70,36),(72,14),(65,-6),(48,-26),
               (0,-68),(-48,-26),(-65,-6),(-72,14),(-70,36),(-56,54),(-34,60),(-16,56)]
    for k,r,w,b in [('blued',1,33,5),('gold',.96,41,4),('berry',.86,48,3),('pink',.8,53,6)]:
        plate(k,[(x*r,z*r) for x,z in heartline],0,w,b)
    for s in (-1,1):
        drum('berry',(0,27*s,2),33,5,'y',12,b=1.4)
        ring('gold',(0,30*s,2),32,3,3,'y',24,b=.9)
        box('lamp',(0,31*s,2),(47,5,14),2)
        box('lamp',(0,31*s,2),(14,5.4,47),2)
        plate('lamp',[(-45,29),(-36,39),(-22,38),(-34,34),(-42,25)],27*s,2,.75)
    finish('Heart')


def core():
    kit('Core')
    ring('blued',(0,0,0),47,7,10,'y',12,1.5)
    ring('gold',(0,0,0),46,4,12,'y',12,1)
    ring('violet',(0,0,0),40,2,6,'y',12,.7)
    for t in range(0,360,60):
        a=radians(t)
        box('snow',(46*cos(a),0,46*sin(a)),(10,17,17),2,t)
        box('purple',(49*cos(a),0,49*sin(a)),(7,18,11),1,t)
        box('violet',(53*cos(a),0,53*sin(a)),(3,14,7),.7,t)
    lathe('purple',(0,0,0),[(-36,.8),(-5,25),(5,25),(36,.8)],'z',6)
    lathe('violet',(0,0,0),[(-29,.7),(0,28),(29,.7)],'z',6,30)
    for s in (-1,1):
        plate('lamp',[(3,21),(-12,-2),(-2,-2),(-6,-19),(12,4),(1,4)],s*26,3,.8)
    finish('Core')


def pad():
    kit('Pad')
    drum('blued',(0,0,5),116,10,'z',32,2)
    drum('slate',(0,0,10),97,8,'z',32,2)
    drum('grip',(0,0,14),77,4,'z',32,1)
    ring('ice',(0,0,12),96,10,6,'z',32,1)
    ring('aqua',(0,0,16),72,3,2,'z',32,.7)
    for i in range(12):
        a=TAU*i/12
        for k,r,x,y,z in [('titan',104,19,33,11),('ice',105,8,21,15),('aqua',79,12,16,14)]:
            box(k,(r*cos(a),r*sin(a),z),(x,y,4),1,0,0,30*i)
    for off in (-26,0,26):
        for s in (-1,1):
            box('ice',(off,s*21,17),(14,49,3),1,0,0,-s*29)
    finish('Pad')

# Presentation transforms stay on the collection empties, outside the exported meshes.
GALLERY = {
    'Pulse':(-54,0,46,1.63), 'Prism':(-54,0,1,1.68), 'Nova':(-56,0,-43,1.67),
    'Eagle':(52,0,25,2.76), 'Edge':(36,0,-40,1.97),
    'Heart':(136,0,43,.27), 'Aegis':(203,0,43,.279), 'Core':(138,0,-4,.37),
    'Shield':(202,0,-4,.52), 'Med':(138,0,-51,.50), 'Pad':(202,0,-50,.21)
}


def effects():
    # The tips of the flash are separate tapered facets, not a billboard.
    kit('Effects')
    lathe('lamp',(0,0,0),[(-1,.35),(1,3.54),(5,4.03),(13,1.9),(22,.15)],n=10)
    for i in range(7):
        a=TAU*i/7
        length=[12,8,7,10,8,11,7][i]
        path=[(1,1,1.06),(6,3,1.87),(length+1,length,.07)]
        skin('fire' if i%2 else 'honey',[
            [(x,r*cos(a)+w*cos(t*TAU/5),r*sin(a)+w*sin(t*TAU/5)) for t in range(5)]
            for x,r,w in path])
    finish('Flash')
    lathe('fire',(0,0,0),[(-14,1),(-7,7),(-1,9.3),(5,8.1),(10,4.2),(11,.3)],n=12)
    lathe('honey',(0,0,0),[(-26,.2),(-9,6.42),(-5,7.19)],n=12)
    lathe('lamp',(0,0,0),[(-38,.1),(-20,3.1),(-12,5.87)],n=10)
    for j in range(6):
        a=TAU*j/6
        box('ruby',(-3,8.34*cos(a),8.34*sin(a)),(14,2.4,3.3),.66,0,60*j)
        box('fire',(-8,8.34*cos(a),8.34*sin(a)),(5.1,2.7,3.6),.61,0,60*j)
    ring('gold',(1,0,0),9.9,1.67,1.93,n=12)
    finish('NovaBolt')
    collection.hide_render=True
    for name,height in (('NovaBolt',-114),('Flash',-145)):
        root=bpy.data.objects.new(name+' • mount',None)
        collection.objects.link(root)
        collection.objects[name].parent=root
        root.location.z=height


def studio(scene):
    scene.unit_settings.system='METRIC'
    scene.unit_settings.scale_length=.01
    scene.render.engine='CYCLES'
    scene.world=bpy.data.worlds.new('Midnight')
    scene.world.color=(.24,.31,.47)
    scene.view_settings.view_transform='AgX'
    scene.view_settings.look='AgX - Medium High Contrast'
    for title,(x,y,z,scale) in GALLERY.items():
        coll=bpy.data.collections[title]
        root=bpy.data.objects.new(title+' • mount',None)
        for obj in coll.objects:
            obj.parent=root
        coll.objects.link(root)
        root.location=x,y,z
        root.rotation_euler=Euler((radians(59 if title=='Pad' else 12),radians(-10 if x<100 else 0),radians(-20 if x<100 else -13)))
        root.scale=(scale,)*3
    kit('Studio')
    box('blued',(55,-45,0),(510,4,270),1)
    finish('Backdrop')
    data=bpy.data.cameras.new('Catalog')
    cam=bpy.data.objects.new('Catalog',data)
    collection.objects.link(cam)
    cam.location=(60,-550,0)
    cam.rotation_euler.x=pi/2
    data.type='ORTHO'
    data.ortho_scale=376
    scene.camera=cam
    for i,(p,power,size,color) in enumerate([
        ((-74,-127,133),7100,142,(1,.89,.76)),((122,-143,84),5900,115,(.86,.94,1)),
        ((247,-42,70),2100,76,(.82,.94,1)),((-65,24,113),5500,107,(.31,.69,1)),
        ((-135,-57,-64),1800,92,(.44,.68,1)),((168,19,-102),3200,120,(.29,.58,1))]):
        light=bpy.data.lights.new('Softbox %d'%i,'AREA')
        light.energy=power*62
        light.size=size
        light.color=color
        obj=bpy.data.objects.new(light.name,light)
        collection.objects.link(obj)
        obj.location=p
        obj.rotation_euler=(V((p[0]*.71,0,p[2]*.13))-V(p)).to_track_quat('-Z','Y').to_euler()
    scene.render.resolution_x=2688
    scene.render.resolution_y=1120
    scene.render.resolution_percentage=100
    scene.cycles.samples=40
    scene.cycles.use_denoising=True
    scene.cycles.max_bounces=4
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                space=area.spaces.active
                space.overlay.show_overlays=False
                space.shading.color_type='MATERIAL'
                space.shading.show_cavity=True
                space.region_3d.view_distance=341
                space.region_3d.view_location=(60,0,0)
                space.region_3d.view_rotation=Euler((pi/2,0,0)).to_quaternion()
                space.region_3d.view_perspective='ORTHO'


def export(src):
    # UV0 carries object-space grain, UV1 and UV2 store finish and linear colour.
    bpy.ops.object.select_all(action='DESELECT')
    data=src.data.copy()
    obj=bpy.data.objects.new('SM_'+src.name,data)
    bpy.context.scene.collection.objects.link(obj)
    data.transform(src.matrix_local)
    data.update()
    while data.uv_layers:
        data.uv_layers.remove(data.uv_layers[0])
    for key in ('Grain','RG','Finish'):
        data.uv_layers.new(name=key)
    uv,rg,bf=data.uv_layers
    for f in data.polygons:
        mat=data.materials[f.material_index]
        r,g,b=mat.diffuse_color[:3]
        normal=f.normal
        axis=max(range(3),key=lambda j:abs(normal[j]))
        for j in f.loop_indices:
            x,y,z=data.vertices[data.loops[j].vertex_index].co
            uv.data[j].uv=((y if axis==0 else x)*.05,(y if axis==2 else z)*.05)
            rg.data[j].uv=(r,1-g)
            bf.data[j].uv=(b,1-mat['finish']/8)
    data.materials.clear()
    data.materials.append(bpy.data.materials.get('RelayPaint') or bpy.data.materials.new('RelayPaint'))
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(filepath=str(OUT/(obj.name+'.fbx')),use_selection=True,
        object_types={'MESH'},apply_unit_scale=True,axis_forward='-Y',axis_up='Z',
        bake_anim=False,mesh_smooth_type='FACE',use_mesh_modifiers=False)
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.meshes.remove(data)


if not bpy.app.background:
    raise RuntimeError('Use a separate Blender background process.')
if 'build' in ARGS:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials()
    eagle()
    edge()
    pulse()
    prism()
    nova()
    med()
    shields(False)
    shields(True)
    heart()
    core()
    pad()
    effects()
    studio(bpy.context.scene)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(FILE),compress=True)
else:
    bpy.ops.wm.open_mainfile(filepath=str(FILE))
if 'export' in ARGS:
    for label in [*GALLERY,'Effects']:
        for item in list(bpy.data.collections[label].objects):
            if item.type=='MESH':
                export(item)
if 'render' in ARGS or 'draft' in ARGS:
    scene=bpy.context.scene
    prefs=bpy.context.preferences.addons['cycles'].preferences
    try:
        prefs.compute_device_type='OPTIX'
        devices=prefs.get_devices_for_type('OPTIX')
        for d in devices:
            d.use=d.type=='OPTIX'
        if any(d.use for d in devices):
            scene.cycles.device='GPU'
    except (TypeError,RuntimeError):
        pass
    if 'draft' in ARGS:
        scene.cycles.samples=4
        scene.render.resolution_percentage=54
    scene.render.filepath=str(OUT/'Armory.png')
    bpy.ops.render.render(write_still=True)
