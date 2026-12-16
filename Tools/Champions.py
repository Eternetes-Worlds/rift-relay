"""Blender 5.3. Rebuild the champion workshop, Unreal interchange files and beauty renders.
blender -b --factory-startup -P Tools/Champions.py -- build
blender -b --factory-startup -P Tools/Champions.py -- export render
All dimensions are cm. Design space is (screen-right, forward, up).
"""
import math
import sys
from pathlib import Path
from math import sin, cos, pi, radians
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'Saved' / 'Champions'
OUT.mkdir(parents=True, exist_ok=True)
FILE = ROOT / 'Art' / 'Champions.blend'
NAMES = ['Kite', 'Echo', 'Twin', 'Asher', 'Roll']
args = sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
TAU = 2*pi
V = Vector


def world(p):
    return V((p[0], -p[1], p[2]))


def rgb(code):
    return tuple(((int(code[j:j+2],16)/255+.055)/1.055)**2.4 for j in (0,2,4))


# Each entry has a finish. The marked enamel and piping carry live team/ability colours.
def palette(i):
    m = {
        'seal':('101524',0), 'cloth':('222b42',0), 'suit':('323f57',0),
        'iron':('435574',1), 'edge':('96acbf',1), 'gold':('ffad40',1),
        'sole':('131726',0), 'glass':('0b172b',2), 'chrome':('d9ecf7',1),
        'porcelain':('eff5ff',3), 'hot':('fff6cd',4), 'red':('ff5233',3)
    }
    # shell, shade, secondary, warm trim, powered optics, telemetry panels
    row = [
        ('e7f2fc','86a7c5','ff831c','ffbf39','4afffc','04b8cd'),
        ('eff3ff','9592d6','503784','edbc65','9afff9','ad75fa'),
        ('dbebf3','7382b0','222038','bd5fbc','ff478b','02d6d7'),
        ('3a4259','171b30','a13225','ef8944','ff6021','c74227'),
        ('1bba92','156878','f6b331','ffdb65','aaff43','16c5b9')
    ][i]
    for key, col, kind in zip(('shell','shade','accent','trim','light','team'),row,(3,1,3,1,4,5)):
        m[key]=(col,kind)
    m['signal']=(row[-1],6)
    m['cyan']=('5afaff',4)
    m['ruby']=('fc367b',4)
    result={}
    for name,(col,kind) in m.items():
        color=(*rgb(col),1)
        mat=bpy.data.materials.new(NAMES[i]+' • '+name)
        mat.diffuse_color=color
        mat['finish']=kind
        if not mat.use_nodes:
            mat.use_nodes=True
        bs=mat.node_tree.nodes.get('Principled BSDF')
        bs.inputs['Base Color'].default_value=color
        bs.inputs['Metallic'].default_value=[.08,.72,.68,.32,.28,.3,.2][kind]
        bs.inputs['Roughness'].default_value=[.63,.32,.18,.3,.22,.33,.23][kind]
        if kind in (4,6):
            bs.inputs['Emission Color'].default_value=color
            bs.inputs['Emission Strength'].default_value=2.6 if kind==4 else 1.65
        if kind in (2,3,5):
            bs.inputs['Coat Weight'].default_value=.48
        result[name]=mat
    return result


def group(name, pivot, parent):
    global part
    part=name
    bones[name]=(world(pivot),parent)
    members[name]=[]


def use(name):
    global part
    part=name


def skin(rows, mat, closed=True):
    k=len(verts)
    n=len(rows[0])
    for row in rows:
        assert len(row)==n
        for p in row:
            members[part].append(len(verts))
            verts.append(world(p))
    def face(ids):
        faces.append(ids)
        colors.append(mat)
    if closed:
        face(list(range(k+n-1,k-1,-1)))
    for j in range(len(rows)-1):
        a=k+j*n
        for x in range(n):
            y=(x+1)%n
            face((a+x,a+y,a+n+y,a+n+x))
    if closed:
        a=k+(len(rows)-1)*n
        face(list(range(a,a+n)))


def angle(rot):
    return Euler(tuple(map(radians,rot)),'XYZ').to_matrix()


def power(x,q):
    return math.copysign(abs(x)**q,x)


def rings(p, m, profile, mat, n=16, q=1):
    ring=[(power(cos(TAU*j/n),q),power(sin(TAU*j/n),q)) for j in range(n)]
    skin([[V(p)+m@V((a*x+dx,b*y+dy,z)) for x,y in ring] for z,a,b,dx,dy in profile],mat)


def loft(mat, profile, n=16, q=.78):
    rings((0,0,0),Matrix.Identity(3),[(*r,0,0)[:5] for r in profile],mat,n,q)


def orb(mat, p, size, rot=(0,0,0), q=1, n=14):
    a,b,c=size
    rings(p,angle(rot),[(c*power(sin(t),q),a*power(cos(t),q),b*power(cos(t),q),0,0)
                         for t in [-1.52,-1.23,-.88,-.48,0,.48,.88,1.23,1.52]],mat,n,q)


def beam(mat, start, end, r, r2=None, q=.74,n=10):
    v=V(end)-V(start)
    d=v.length
    r2=r if r2 is None else r2
    rings(start,V((0,0,1)).rotation_difference(v.normalized()).to_matrix(),
          [(0,r*.78,r*.78,0,0),(.1*d,r,r,0,0),(.9*d,r2,r2,0,0),(d,.8*r2,.8*r2,0,0)],mat,n,q)


def disk(mat,p,r,h,rot=(0,0,0),n=20,bevel=.12):
    a=h/2
    rings(p,angle(rot),[(z,b*r,b*r,0,0) for z,b in
          ((-a,1-bevel),(-a*.7,1),(a*.7,1),(a,1-bevel))],mat,n,1)


def hoop(mat,p,r,w,rot=(0,0,0),n=36):
    matx=angle(rot)
    rows=[]
    for j in range(n+1):
        a=TAU*j/n
        rows.append([V(p)+matx@V(((r+w*cos(t))*cos(a),(r+w*cos(t))*sin(a),w*sin(t)))
                     for t in [k*TAU/6 for k in range(6)]])
    skin(rows,mat,False)


def block(mat,p,size,rot=(0,0,0),bevel=.16):
    a,b,c=[s*.5 for s in size]
    chamfer=min(a,b)*bevel
    e=min(chamfer,c*.55)
    outline=[(a,b-chamfer),(a-chamfer,b),(-a+chamfer,b),(-a,b-chamfer),
             (-a,-b+chamfer),(-a+chamfer,-b),(a-chamfer,-b),(a,-b+chamfer)]
    m=angle(rot)
    skin([[V(p)+m@V((x*(1-u/a),y*(1-u/b),z)) for x,y in outline]
          for z,u in [(-c,e),(-c+e,0),(c-e,0),(c,e)]],mat)


def panel(mat,outline,y,h=1.5,slope=0,bevel=.09):
    # A chamfered plate specified by its front silhouette, optionally folded at centre.
    pts=[V((x,y if not callable(y) else y(x,z),z)) for x,z in outline]
    mid=sum(pts,V())/len(pts)
    skin([[p+(mid-p)*s+V((0,dy+slope*(p.z-mid.z),0)) for p in pts]
          for dy,s in [(-h,bevel),(-h*.76,0),(-h*.24,0),(0,bevel)]],mat)


def path(mat,pts,r):
    for a,b in zip(pts,pts[1:]):
        beam(mat,a,b,r,n=7)


def badge(mat,x,y,z,w,h,depth=1):
    panel(mat,[(x-w,z),(x,z+h),(x+w,z),(x,z-h)],y,depth)


def scales(i):
    return [1,.91,.96,1.13,1.14][i]


def chassis(i):
    a=scales(i)
    group('root',(0,0,0),None)
    group('pelvis',(0,0,85),'root')
    loft('seal',[(73,9*a,7),(79,16*a,10),(87,16.5*a,10),(94,14*a,10)])
    loft('iron',[(83,16*a,10),(85,18*a,11),(90,17*a,11),(92,15*a,10)],q=.66)
    for s in (-1,1):
        for j in range(3):
            block('seal' if j!=2 else 'team',(s*(7+j*4.4)*a,10.7-j*1.7,87),
                  (4*a,4,6.6),rot=(0,0,-s*j*15))
        block('cloth',(s*16*a,0,83),(6.4,11,12),rot=(0,-s*12,0))
        block('shade',(s*16.6*a,2,87),(6,9,5),rot=(0,-s*12,0))
    block('trim',(0,11.4,87),(10,4,7),bevel=.36)
    block('glass',(0,13,87),(8,2.4,5),bevel=.38)
    block('light',(0,14.4,87),(4,.6,1.1))
    group('spine',(0,0,91),'pelvis')
    loft('cloth',[(88,13*a,9),(96,13.3*a,9),(108,15*a,11),(121,20*a,13),
                  (131,20*a,11),(137,14*a,9),(140,8,7)])
    for j in range(3):
        z=96+j*6.4
        w=(11+j*1.4)*a
        panel('suit' if j!=2 else 'shade',[(-w,z+5),(0,z+2),(w,z+5),(w*.85,z-.6),(0,z-4),(-w*.85,z-.6)],
              lambda x,t:11+j*1.3-abs(x)*.23,3)
        for s in (-1,1):
            block('iron',(s*(12+j*1.6)*a,2.5,z+2),(4,12,4.7),rot=(16,s*10,-s*8))
    # Smooth bell cuirass, separate sternum inlay, clavicle rails and underarm gussets.
    loft('shade',[(108,12*a,10),(112,16*a,12),(119,20*a,14),
                  (128,22*a,13.8),(134,19*a,11),(137,13*a,9)],q=.84)
    for s in (-1,1):
        m='accent' if i==2 and s<0 else 'shell'
        panel(m,[(s*x,t) for x,t in [(1,131),(12*a,135),(21*a,129),(18*a,117),(10*a,114),(2,118)]],
              lambda x,t:16.5-.017*x*x-.018*(t-124)**2,4)
        panel('team',[(s*3,120),(s*18*a,127),(s*17*a,121),(s*4,116)],
              lambda x,t:17-.017*x*x,2.5)
        panel('signal',[(s*6,120.2),(s*15*a,124),(s*14*a,122.4),(s*6,119)],
              lambda x,t:17.3-.017*x*x,.6)
        beam('trim',(s*5,10,131),(s*17*a,6,134),1.3)
        block('seal',(s*15*a,-9,119),(9,9,27),rot=(0,s*9,0))
        block('team',(s*15.3*a,-13,120),(7,5,21),rot=(0,s*9,0))
        block('signal',(s*15.3*a,-15.5,120),(1.6,1,14),rot=(0,s*9,0))
    loft('seal',[(132,10,9),(138,8,7),(147,7,7),(151,7,7)])
    disk('shade',(0,0,136),12,5)
    disk('light',(0,0,137.4),11.7,1)
    badge('seal',0,17.8,124,5.7,8.5,4)
    badge('trim',0,18.3,124,4,6)
    badge('glass',0,18.8,124,3,4.8)
    badge('light',0,19.1,124,1.8,3.2)
    block('seal',(0,-12,118),(23*a,13,35),bevel=.38)
    block('shell',(0,-18,120),(20*a,6,26),bevel=.34)
    for z in (111,115,119,123):
        block('iron',(0,-21,z),(13*a,2,2))
    badge('team',0,-21,128,6,6,depth=2)
    for s in (-1,1):
        for j in range(3):
            block('iron',(s*8,-11,94+5*j),(7,3.5,3.5))

def legs(i,s):
    a=scales(i)
    b=11*s
    c=13*s
    suffix='L' if s>0 else 'R'
    shell='accent' if i==2 and s<0 else 'shell'
    group('thigh_'+suffix,(b,0,84),'pelvis')
    loft('suit' if i!=3 else 'cloth',[(43,6,6,c,2),(53,8*a,8,c,2),(66,10*a,10,b),
                                      (76,10*a,10.5,b),(83,8,7.5,b),(86,6,6,b)])
    for z in (58,72):
        block('seal',(b+s*.5,0,z),(20*a,19.5,4),rot=(0,0,0),bevel=.57)
    panel('shade',[(b-7*a,77),(b+6*a,74),(c+6,64),(c+4,54),(c-5,56),(b-8*a,66)],
          lambda x,z:11.5-abs(x-b)*.42,3)
    panel(shell,[(b-6*a,76),(b+5*a,73),(c+4,65),(c+3,56),(c-3,57),(b-6*a,66)],
          lambda x,z:12-abs(x-b)*.28,3)
    block('team',(b+s*9.5*a,0,68),(5*a,13,19),rot=(0,-s*5,0),bevel=.5)
    for t in (0,1):
        block('trim',(b+s*10*a,5,71+t*3),(4*a,4,1.3),rot=(0,0,s*12))
    if i in (0,2,3) or s<0:
        block('cloth',(s*20*a,-3,75),(7,13,13),rot=(4,-s*10,0),bevel=.35)
        block('accent',(s*22*a,-3,78),(5,13,5),rot=(4,-s*10,0))
    group('calf_'+suffix,(c,2,46),'thigh_'+suffix)
    orb('seal',(c,2,46),(7.7,7.4,8),q=.86)
    for k in (-1,1):
        disk('iron',(c+k*7,2,46),4.4,2.4,(0,90,0),12)
        disk('trim',(c+k*8,2,46),2.6,1,(0,90,0),10)
    loft('cloth',[(7,5.6,5.4,c),(16,6.6,6,c),(31,8.5*a,8.7*a,c,-1),
                  (38,8*a,7.8*a,c,0),(44,6,6,c,2)])
    loft(shell,[(13,6.1,6.6,c),(18,7.5*a,7.5,c),(31,9.3*a,9*a,c,-.4),
                 (36,9*a,9*a,c),(39,7.7*a,7.6*a,c)],q=.66)
    for k in (0,1):
        block('iron',(c,-8*a,31+k*4),(11*a,3,2.5),rot=(-12,0,0))
    panel('shade',[(c-7*a,37),(c,43),(c+7*a,37),(c+4,18),(c,14),(c-4,18)],
          lambda x,t:10.4-abs(x-c)*.37,3,.13)
    panel('team',[(c-5*a,35),(c,40),(c+5*a,35),(c,17)],10.6,3,.12)
    panel('signal',[(c-1,33),(c,36),(c+1,33),(c,22)],11,1,.12)
    panel('accent' if i!=3 else 'iron',[(c-7*a,49),(c,55),(c+7*a,49),(c+6*a,43),(c,39),(c-6*a,43)],
          lambda x,t:13-abs(x-c)*.45,5)
    badge('trim',c,13.3,47,3,4,1.5)
    disk('seal',(c,0,14),7.4,5,n=12)
    disk('trim',(c,0,15.2),7.5,2,n=12)
    group('foot_'+suffix,(c,0,10),'calf_'+suffix)
    block('sole',(c,4,3),(16,29,6),bevel=.52)
    block('shade',(c,4,5.6),(16.3,28,2.3),bevel=.5)
    orb('cloth',(c,4,9),(7.7,13.7,6),q=.64)
    block(shell,(c,11,8.7),(15,14,7.2),rot=(-12,0,0),bevel=.55)
    block('team',(c,-7,9),(15,7,9),bevel=.38)
    for z in range(3):
        block('iron',(c,4+z*2.7,14-z*.79),(11,1.9,1.7),rot=(-22,0,0))
    block('light',(c,17.9,7),(8,.7,1.2))


def arms(i,s):
    a=scales(i)
    x=s*22*a
    y=x+s*7
    z=y+s*3
    suffix='L' if s>0 else 'R'
    m='accent' if i==2 and s<0 else 'shell'
    group('arm_'+suffix,(x,0,128),'spine')
    beam('cloth',(x,0,128),(y,-2,99),8*a,6.4*a)
    orb('suit',(x+s*4,0,117),(7.7*a,8*a,10),rot=(0,-s*12,0))
    block('shade',(x+s*6,-.5,110),(13*a,15,7),rot=(0,-s*12,0),bevel=.58)
    block('trim',(x+s*6,0,111),(13.6*a,15.4,1.6),rot=(0,-s*12,0),bevel=.6)
    if i==4:
        # Rounded dice pods with a distinct pip pattern on each face.
        block('seal',(x+s*4,0,125),(23,25,24),rot=(0,-s*10,0),bevel=.55)
        block('shell',(x+s*4,0,128),(23,26,22),rot=(0,-s*10,0),bevel=.5)
        block('glass',(x+s*4,12.7,128),(15,3,16),rot=(0,-s*10,0),bevel=.47)
        for h,v in [(0,0),(-4,-4),(4,4)]+([(-4,4),(4,-4)] if s==1 else []):
            disk('light',(x+s*4+h,14.4,128+v+h*s*.2),1.45,.9,(-90,0,0),10)
        disk('trim',(x+s*15,0,129),7.5,2,(0,90,0),12)
    elif i==3:
        for j in range(3):
            block(['shade','iron','shell'][j],(x+s*(5-j*1.6),0,120+j*6),
                  (19+j*3,24+j*2,11),rot=(0,s*(19-j*5),0),bevel=.48)
            block('trim',(x+s*(5-j*1.6),0,117+j*6),(20+j*3,25+j*2,2),rot=(0,s*(19-j*5),0),bevel=.47)
        panel('accent',[(x-s*9,137),(x+s*16,143),(x+s*9,132),(x-s*3,126)],11,13)
        badge('light',x+s*4,13.6,132,2,4,2)
    else:
        orb(m,(x+s*2,0,127),(10*a,12*a,11*a),rot=(0,-s*18,0),q=.72)
        disk('shade',(x+s*3,0,123),10.8*a,3,(0,-s*16,0),14)
        disk('team',(x+s*3,0,125),11.1*a,4,(0,-s*16,0),14)
        block('trim',(x+s*3,10,129),(7,2,2),rot=(0,-s*16,0))
        if i==0:
            panel('accent',[(x-s*4,132),(x+s*14,139),(x+s*10,128),(x,126)],8,15)
        if i==1:
            orb('trim',(x+s*10,0,126),(3,7,7))
            orb('light',(x+s*12,0,126),(2,5,5))
    group('fore_'+suffix,(y,-2,99),'arm_'+suffix)
    orb('seal',(y,-2,99),(6.8,7,7))
    disk('edge',(y+s*6,-2,99),4,2,(0,90,0),12)
    beam('seal',(y,-2,99),(z,4,75),6.2,5)
    f=1.36 if i==4 else a
    loft(m,[(76,5.3*f,5.7*f,z,4),(79,6.7*f,6.8*f,z,3),(88,8.2*f,8*f,y+2*s,1),
            (94,8*f,8*f,y+s,-.4),(96,6*f,6*f,y+s,-1)],q=.65)
    panel('team',[(y-s*5,95),(y+s*8,99),(z+s*6,84),(z,79),(z-s*6,84)],
          lambda p,t:10*f-abs(p-z)*.37,4,-.23)
    block('glass',(z,9.8*f,88),(6,2.7,11),rot=(14,-s*7,0),bevel=.4)
    for j in range(3):
        block('light',(z+(j-1)*s*.36,11.3*f+(j-1)*.66,91-3*j),(3.8,1,1.3),rot=(14,-s*7,0))
    disk('trim',(z,4,77.5),6.6*f,3,(12,0,0),12)
    group('hand_'+suffix,(z,4,76),'fore_'+suffix)
    orb('seal',(z,5,70),(5,6.3,7),q=.66)
    block('shade',(z+s*3.4,5,71),(4,11,8),bevel=.43)
    for j in range(4):
        block('cloth',(z,9-j*3,65.6+abs(j-1)),(8.7-j*.25,2.75,5.9),rot=(0,-s*12,0),bevel=.5)
        block('iron',(z+s*3.7,9-j*3,67.6+abs(j-1)),(2,2.6,3.8),bevel=.4)
    orb('suit',(z-s*3.8,9,70),(2.6,3,5),rot=(-18,s*18,0),q=.7)

def shroud(i):
    # Floating mantle panels split above the hip so that the knees travel freely.
    for s in (-1,1):
        col='accent' if i==1 or s<0 else 'shell'
        tail=44 if i==1 else 58
        points=[(s*x,z) for x,z in [(6,100),(17,99),(24,75),(28,tail),(15,tail+7),(9,75)]]
        panel(col,points,-9,4,.34)
        panel('trim',[(s*19,tail+9),(s*26,tail+2),(s*23,73)],-7.9,1.8,.34)
        panel('signal',[(s*17,tail+11),(s*25,tail+5),(s*22,tail+12)],-12,2)
    for j in range(3):
        orb('accent' if i==1 or j!=1 else 'shade',(0,-1,136+j*3),(17+j,13+j,6),
            (5+j*4,(-1)**j*12,0),q=.76)
    badge('trim',0,14.8,137,3.8,5.3,3)
    badge('light',0,15,137,2,3,2)


def signature(i):
    if i==0:
        for j in (0,1):
            orb('accent' if not j else 'trim',(0,1,136+j*3),(15,13,5.5),(7,12-j*22,0),q=.69)
        for s in (-1,1):
            # Swept outriggers and a forked vertical turbine on the back of the suit.
            blade=[(s*x,z) for x,z in [(9,120),(18,145),(45,164),(32,136),(23,129),(15,112)]]
            panel('shade',blade,-17,6,-.26)
            panel('shell',[(s*x,z) for x,z in [(13,126),(20,144),(44,163),(29,138)]],-15,5,-.26)
            panel('accent',[(s*21,144),(s*45,164),(s*39,151)],-19,4,-.20)
            panel('signal',[(s*22,136),(s*37,152),(s*28,138)],-16,3,-.24)
            beam('seal',(s*12,-18,99),(s*17,-20,139),5.2,6)
            beam('team',(s*12,-18,103),(s*17,-20,130),5.6,6.6)
            disk('light',(s*12,-18,99),4.6,3)
            block('trim',(s*16,-24,133),(6,3,4))
    if i==1:
        shroud(i)
        for r,w,m in [(31,1.6,'trim'),(28,.7,'light')]:
            hoop(m,(0,-19,153),r,w,(90,0,0),56)
        for t in range(12):
            x=31*sin(t*pi/6)
            z=153+31*cos(t*pi/6)
            block('accent',(x,-19,z),(4,5,6),rot=(0,t*30,0))
            disk('light',(x,-16,z),1.2,1,(90,0,0))
        for s in (-1,1):
            panel('shell',[(s*11,131),(s*23,111),(s*19,92),(s*12,107)],-15,7)
            badge('trim',s*16,-22,113,4,10,2)
    if i==2:
        shroud(i)
        for s in (-1,1):
            m='cyan' if s>0 else 'ruby'
            for j in (0,1):
                panel('accent' if s<0 else 'shell',[(s*5,120),(s*(34+7*j),149-16*j),
                      (s*(29+5*j),134-16*j),(s*8,111)],-19,3,-.35)
            disk('glass',(s*7,-21,119),7,5,(90,0,0))
            hoop(m,(s*7,-24,119),5.2,1,(90,0,0))
            disk(m,(s*7,-24,119),2.1,1,(90,0,0))
            badge(m,s*8,16,126,1.4,4,1.3)
    if i==3:
        for s in (-1,1):
            panel('accent',[(s*10,138),(s*22,134),(s*29,68),(s*11,53)],-18,5,.24)
            panel('trim',[(s*11,94),(s*22,66),(s*13,57)],-28,2,.24)
            panel('shade',[(s*5,124),(s*20,156),(s*24,155),(s*21,128)],-4,9,-.55)
            panel('trim',[(s*8,129),(s*21,155),(s*17,137)],-3,4,-.51)
            for k in (0,1,2):
                block('light',(s*11,-22,115+k*6),(13,3,2),rot=(0,-s*28,0))
        for j in range(2):
            orb('accent',(0,-3,134+4*j),(21,15,5.6),(10,9-20*j,0),q=.65)
        badge('trim',0,14,135,6,6.6,4)
        badge('seal',0,15,135,4,4,2)
        badge('light',0,15.5,135,2.4,2.4)
    if i==4:
        orb('shade',(0,0,108),(20,14.5,17),q=.76)
        for y,r,m in [(14,9,'trim'),(15,7,'seal'),(16,5.7,'team')]:
            disk(m,(0,y,106),r,3,(90,0,0),16)
        for x,z in [(0,0),(-2.7,-2.7),(2.7,2.7),(-2.7,2.7),(2.7,-2.7)]:
            disk('light',(x,18,106+z),1.15,1,(90,0,0),10)
        for r,w,m in [(26,4,'shade'),(26,2,'trim'),(21,1,'signal')]:
            hoop(m,(0,-20 if m=='shade' else -23.8,126),r,w,(90,0,0))
        block('seal',(0,-21,124),(33,14,33),rot=(0,45,0),bevel=.35)
        block('team',(0,-27,124),(29,6,29),rot=(0,45,0),bevel=.36)
        for x,z in [(0,0),(-11,0),(11,0),(0,11),(0,-11)]:
            disk('light',(x,-30,124+z),3,2,(90,0,0),14)


def helmet(i):
    group('head',(0,0,142),'spine')
    # A chamfered skull with a forward-set jaw and visor seal.
    m='shade' if i==3 else 'shell'
    loft(m,[(141,6,7,0,3),(145,10,11,0,3),(153,14,14,0,1),
            (162,14.8,15),(168,13,13,0,-1),(172,8,9,0,-2),(173,4,5,0,-2)],20)
    if i==0:
        # Speed skater • a folded visor, swept vanes and an orange crown stripe.
        orb('glass',(0,7,157),(14.6,10.6,9.4),q=.74,n=24)
        panel('accent',[(-5,172),(0,174),(5,172),(4,165),(0,161),(-4,165)],14,9,-.64)
        for s in (-1,1):
            panel('shell',[(s*1,162),(s*7,170),(s*15,166),(s*9,164),(s*4,161)],14,6,-.41)
            panel('light',[(0,155),(s*5,159),(s*14,161),(s*8,156),(s*3,154)],
                  lambda x,z:18.3-.028*x*x,1.6)
            panel('shell',[(s*6,151),(s*15,157),(s*12,147),(s*5,143)],12,10,.25)
            panel('shade',[(0,150),(s*10,152),(s*6,144),(0,142)],15.7,4,.19)
            for j in range(3):
                block('seal',(s*(3+1.6*j),15.6,147+.45*j),(1,1.3,3),rot=(0,s*21,0))
            disk('iron',(s*14,0,157),7.8,5,(0,90,0),16)
            disk('team',(s*16,0,157),6,3,(0,90,0),16)
            disk('light',(s*17.6,0,157),3.7,1,(0,90,0),12)
            beam('shell',(s*15,2,157),(s*23,-17,174),3.3,.55,q=.54)
            beam('trim',(s*17,1,158),(s*24,-16,173),1.4,.28)
        badge('accent',0,17.4,151,3.2,4,3)
    if i==1:
        # Moon hood, framed ovoid lens, floating clock marks.
        orb('accent',(0,-5,157),(17.2,15,18.4),(-14,0,0),q=.85,n=22)
        panel('accent',[(-17,151),(-16,167),(0,178),(16,167),(17,151),(11,139),(-11,139)],9,15)
        orb('trim',(0,8.4,157),(14.8,8.5,16),q=.89,n=24)
        orb('glass',(0,9.7,157),(13.7,9,15.2),q=.93,n=24)
        for s in (-1,1):
            orb('light',(s*5.5,18.1,157),(1.6,.9,4.1),(0,s*11,0),q=.73)
            disk('shell',(s*16,0,157),9.2,4,(0,90,0),20)
            disk('team',(s*18,0,157),7.2,2,(0,90,0))
            hoop('light',(s*19,0,157),5.3,.65,(0,90,0))
            panel('shell',[(s*10,148),(s*14,163),(s*20,140),(s*17,130)],10,6,.22)
            badge('trim',s*15,13,145,2,4)
        badge('trim',0,18,168,3,5,2)
        badge('light',0,18.6,168,1.8,3,1)
        for t in (-1,0,1):
            orb('team',(t*2.7,17,149+abs(t)),(.75,1,.75),n=8)
    if i==2:
        orb('glass',(0,7.2,156),(14,10,13.3),q=.72,n=22)
        for s in (-1,1):
            shell='accent' if s<0 else 'porcelain'
            light='ruby' if s<0 else 'cyan'
            panel(shell,[(0,172),(s*12,169),(s*16,160),(s*8,163),(0,159)],15.5,14,-.38)
            panel(shell,[(s*.4,152),(s*9,154),(s*15,158),(s*11,146),(s*1,141)],16.4,11,.33)
            panel(light,[(s*2,155),(s*4,158),(s*13,160),(s*8,156)],lambda x,z:18-.027*x*x,2.2)
            panel('shade',[(s*1,149),(s*10,152),(s*4,147)],17.4,2.5)
            panel(shell,[(s*7,166),(s*17,181),(s*16,160),(s*11,152)],5,9,.07)
            beam(light,(s*12,6,164),(s*16,6.5,176),1,.25)
            disk('seal',(s*15,0,153),6,3,(0,90,0))
            disk(light,(s*16.5,0,153),3.4,1,(0,90,0))
        badge('trim',0,18,159,1.7,4.3,2)
    if i==3:
        orb('seal',(0,6,157),(15.5,11,14),q=.69)
        for s in (-1,1):
            panel('iron',[(0,174),(s*11,171),(s*16,162),(s*5,159),(0,156)],
                  lambda x,z:18-abs(x)*.25,10,-.31)
            panel('light',[(s*1,155),(s*15,161),(s*11,155),(s*3,153)],
                  lambda x,z:18.4-abs(x)*.19,3)
            panel('shell',[(0,153),(s*15,155),(s*14,144),(s*6,140),(0,142)],
                  lambda x,z:18.5-abs(x)*.2,7,.2)
            for j in range(3):
                block('seal',(s*(3+3*j),18.6-j*.53,148+.5*j),(2,2,8-j),rot=(0,s*15,0))
                block('light',(s*(3+3*j),19.6-j*.53,148+.5*j),(.7,.5,5-j),rot=(0,s*15,0))
            panel('trim',[(s*10,155),(s*22,163),(s*24,180),(s*18,169),(s*12,166)],5,9,-.34)
            panel('shade',[(s*10,156),(s*20,163),(s*23,177),(s*18,168),(s*11,165)],6,5,-.34)
            disk('trim',(s*14,-2,156),7,4,(0,90,0),8)
        badge('trim',0,18,165,3.6,12,5)
        badge('light',0,18.5,165,1.3,7,2)
    if i==4:
        orb('accent',(0,-2,158),(17.5,16,17),q=.7,n=22)
        orb('glass',(0,8,157),(17.1,12,12.7),q=.72,n=22)
        block('shell',(0,10,168),(33,19,4.6),rot=(9,0,0),bevel=.48)
        for s in (-1,1):
            for m,y,r in [('team',17,7.2),('trim',18.5,6.4),('seal',20,5.4)]:
                disk(m,(s*7.7,y,157),r,4,(-90,0,-s*8),18)
            disk('light',(s*7.7,22,157),3,1.8,(-90,0,-s*8),16)
            orb('hot',(s*7.7+1,23,158),(1,.5,1),n=8)
            disk('shade',(s*17,0,156),8.7,5,(0,90,0))
            disk('team',(s*19,0,156),6.4,3,(0,90,0))
            disk('trim',(s*21,0,156),4,2,(0,90,0),8)
            path('trim',[(0,19,147),(s*4,18.5,147.4),(s*6,17.5,149)],.75)
        beam('seal',(11,-4,168),(16,-6,180),1.2,1)
        orb('light',(16,-6,180),(2.7,2.7,2.7))
        badge('trim',0,20,167,4,3)


def kit(i,s):
    """Silhouette and insignia below the breastplate, bound to moving segments."""
    side='L' if s>0 else 'R'
    x=s*13
    use('calf_'+side)
    if i==0:
        # Venturi spurs and split racing stripes.
        for j in (0,1):
            t=22+j*6
            beam('shade',(x+s*6,-4,t),(x+s*10,-14-j*4,t+8),2.65,.8,q=.5)
            beam('accent',(x+s*7,-4,t+1.6),(x+s*10,-14-j*4,t+9),1.25,.4)
        use('thigh_'+side)
        for k in (0,1):
            block('accent',(s*12,11,63+k*3),(9,1,1.5),rot=(0,-s*20,0))
        use('foot_'+side)
        block('trim',(x+s*7.6,6,6),(1.6,16,2),rot=(6,0,0))
    elif i==1:
        # Ceremonial calf rings and a divided silk overskirt.
        for z in (16,20,36):
            hoop('trim',(x,0,z),8.65 if z!=16 else 7.7,.84,(8*s,0,0),24)
        use('thigh_'+side)
        panel('accent',[(s*14,84),(s*20,84),(s*25,53),(s*22,41),(s*16,51)],
              lambda p,t:10-.38*(abs(p)-14),3,-.09)
        panel('trim',[(s*15,83),(s*17,82),(s*22,43),(s*19,49)],10.6,1,-.09)
        badge('trim',s*16,11,76,3,7,2)
        badge('light',s*16,11.6,76,1.6,4)
        use('fore_'+side)
        for z in (80,84):
            hoop('trim',(s*30,2,z),8,.7,(14,-s*8,0),20)
    elif i==2:
        # Opposed facets, with a different optical signature on either side.
        col='cyan' if s>0 else 'ruby'
        panel(col,[(x-1,36),(x+1,36),(x,21)],11.4,.75,.12)
        for z in (26,31):
            block('accent' if s>0 else 'shade',(x,-6,z),(17,6,2.4),rot=(0,s*16,0))
        use('thigh_'+side)
        block('seal',(s*12,0,64),(21,23,5),rot=(0,s*18,0),bevel=.55)
        block(col,(s*12,11.6,64),(12,1.2,1.4),rot=(0,s*18,0))
        panel('accent' if s>0 else 'shell',[(s*3,84),(s*9,85),(s*12,67),(s*6,72)],13,3)
        use('hand_'+side)
        block(col,(s*35.8,5,71),(1,7,2))
    elif i==3:
        # Layered faulds and engraved greaves.
        for j in range(3):
            block('iron',(x,0,22+j*5),(20,21,6),rot=(0,s*7,0),bevel=.48)
            block('trim',(x,0,20+j*5),(20.3,21.4,1.1),rot=(0,s*7,0),bevel=.47)
        panel('shade',[(x-7,37),(x+7,37),(x,14)],13,3,.14)
        panel('accent',[(x-4,38),(x+4,38),(x,19)],13.6,2,.14)
        use('thigh_'+side)
        for j in range(3):
            h=66+j*6
            panel('iron' if j==2 else 'shell',[(s*12,h+4),(s*23,h+8),(s*27,h-4),(s*17,h-2)],10,15)
            block('trim',(s*21,10,h-2.2),(11,1.4,1.3),rot=(0,s*12,0))
        use('foot_'+side)
        block('iron',(x,13,10),(18,15,7),rot=(-12,0,0),bevel=.27)
        block('trim',(x,18.3,8.5),(14,2.5,2))
    else:
        for j in (0,1):
            disk('shade',(x,0,19+j*15),12,5,n=12)
            disk('trim',(x,0,20+j*15),12.2,1.5,n=12)
        disk('seal',(x,11,28),6.6,4,(-90,0,0),8)
        disk('accent',(x,13,28),5.6,2,(-90,0,0),8)
        badge('light',x,14.4,28,2.5,3.8,1)
        use('foot_'+side)
        block('shade',(x,4,4),(20,31,7),bevel=.52)
        block('accent',(x,18,6),(15,4,4),bevel=.4)

def build(i):
    global verts,faces,colors,bones,members
    verts,faces,colors,bones,members=[],[],[],{},{}
    chassis(i)
    for s in (-1,1):
        legs(i,s)
        arms(i,s)
        kit(i,s)
    use('spine')
    signature(i)
    helmet(i)
    name=NAMES[i]
    group_collection=bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(group_collection)
    rig=bpy.data.objects.new('Rig_'+name,bpy.data.armatures.new(name+' • joints'))
    group_collection.objects.link(rig)
    rig.data.display_type='STICK'
    rig.hide_render=True
    bpy.context.view_layer.objects.active=rig
    bpy.ops.object.mode_set(mode='EDIT')
    for key,(p,parent) in bones.items():
        bone=rig.data.edit_bones.new(key)
        bone.head=p
        bone.tail=p+V((0,0,6))
        if parent:
            bone.parent=rig.data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    data=bpy.data.meshes.new(name+' • armour')
    data.from_pydata(verts,[],faces)
    data.update()
    palette_map=palette(i)
    for mat in palette_map.values():
        data.materials.append(mat)
    indices={key:idx for idx,key in enumerate(palette_map)}
    for poly,col in zip(data.polygons,colors):
        poly.material_index=indices[col]
    # Reorient all islands after the handedness change. Split normals at machined creases.
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bmesh.ops.triangulate(bm,faces=list(bm.faces),quad_method='BEAUTY',ngon_method='BEAUTY')
    bm.to_mesh(data)
    bm.free()
    for poly in data.polygons:
        poly.use_smooth=True
    data.set_sharp_from_angle(angle=radians(43))
    obj=bpy.data.objects.new(name,data)
    group_collection.objects.link(obj)
    for key,ids in members.items():
        if ids:
            obj.vertex_groups.new(name=key).add(ids,1,'REPLACE')
    obj.parent=rig
    obj.modifiers.new('Relay • articulated shell','ARMATURE').object=rig
    rig.location.x=(i-2)*128
    print(name,len(verts),'vertices',len(data.polygons),'triangles')


def export(name):
    # Bake per-face colour and finish into two constant UV pairs. FBX flips V in Unreal.
    # This keeps the character in a single draw section with no atlas seams or mip bleed.
    bpy.ops.object.select_all(action='DESELECT')
    src=bpy.data.objects[name]
    rig=src.parent
    saved=rig.matrix_world.copy()
    old_name=rig.name
    rig.name='Armature'
    rig.matrix_world=Matrix.Identity(4)
    obj=src.copy()
    obj.data=src.data.copy()
    bpy.context.scene.collection.objects.link(obj)
    data=obj.data
    coords=[data.uv_layers.new(name=k) for k in ('RG','Finish')]
    mats=[(*m.diffuse_color[:3],m['finish']) for m in data.materials]
    for poly in data.polygons:
        r,g,b,kind=mats[poly.material_index]
        for j in poly.loop_indices:
            coords[0].data[j].uv=(r,1-g)
            coords[1].data[j].uv=(b,1-kind/8)
    data.materials.clear()
    data.materials.append(bpy.data.materials.get('RelayPaint') or bpy.data.materials.new('RelayPaint'))
    obj.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(filepath=str(OUT/('SK_'+name+'.fbx')),use_selection=True,
        object_types={'ARMATURE','MESH'},apply_unit_scale=True,axis_forward='-Y',axis_up='Z',
        bake_anim=False,add_leaf_bones=False,mesh_smooth_type='FACE',use_mesh_modifiers=False)
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.meshes.remove(data)
    rig.matrix_world=saved
    rig.name=old_name
    rig.select_set(False)


def studio(scene):
    scene.unit_settings.system='METRIC'
    scene.unit_settings.scale_length=.01
    scene.render.engine='CYCLES'
    scene.render.film_transparent=True
    scene.render.image_settings.file_format='PNG'
    scene.render.image_settings.color_mode='RGBA'
    scene.view_settings.view_transform='AgX'
    scene.view_settings.look='AgX - Medium High Contrast'
    scene.world=bpy.data.worlds.new('Daylight')
    scene.world.color=(.32,.42,.6)
    d=bpy.data.cameras.new('Portrait')
    cam=bpy.data.objects.new('Portrait',d)
    scene.collection.objects.link(cam)
    scene.camera=cam
    d.type='ORTHO'
    d.ortho_scale=206
    d.clip_end=5000
    d.clip_start=.5
    cam.location=(235,-520,157)
    cam.rotation_euler=(V((0,0,91))-cam.location).to_track_quat('-Z','Y').to_euler()
    for name,p,power,col,size in [
        ('Silk',(-180,-200,340),1900000,(1,.84,.72),200),
        ('Window',(170,-140,190),920000,(.56,.8,1),145),
        ('Edge',(90,140,246),2200000,(.23,.85,1),105),
        ('Halo',(-144,64,160),1190000,(1,.47,.23),95),
        ('Low',(0,-225,28),220000,(.67,.76,1),130)]:
        light=bpy.data.lights.new(name,'AREA')
        light.energy=power
        light.color=col
        light.shape='DISK'
        light.size=size
        ob=bpy.data.objects.new(name,light)
        scene.collection.objects.link(ob)
        ob.location=p
        ob.rotation_euler=(V((0,0,100))-V(p)).to_track_quat('-Z','Y').to_euler()


def portrait(scene,i):
    for j,key in enumerate(NAMES):
        bpy.data.objects[key].hide_render=j!=i
    name=NAMES[i]
    rig=bpy.data.objects['Rig_'+name]
    rig.location.x= -6 if i==0 else 0
    rig.rotation_euler.z=radians([7,3,11,5,9][i])
    def pose(b,x=0,y=0,z=0):
        bone=rig.pose.bones[b]
        bone.rotation_mode='XYZ'
        bone.rotation_euler=tuple(map(radians,(x,y,z)))
    pose('head',-4,2,18)
    pose('spine',-3,1,-7)
    pose('thigh_L',7,-6,9)
    pose('foot_L',-7,6,6)
    pose('thigh_R',-5,6,-13)
    pose('foot_R',5,-6,-5)
    pose('arm_L',-8,-4,12)
    pose('arm_R',9,7,-13)
    pose('fore_L',-14,4,-10)
    pose('fore_R',-31,-10,5)
    if i==0:
        pose('spine',-9,6,-14)
        pose('head',-3,-4,20)
        pose('arm_R',-38,16,-14)
        pose('fore_R',-68,-12,6)
        pose('arm_L',38,-6,20)
        pose('thigh_R',-20,8,-12)
        pose('calf_R',31,0,0)
        pose('foot_R',-14,-8,-4)
    if i==1:
        pose('thigh_R',-12,-1,-10)
        pose('calf_R',15,0,0)
        pose('head',-2,-7,14)
        pose('arm_L',2,-24,25)
        pose('fore_L',-91,-16,10)
    if i==2:
        pose('spine',-6,-4,18)
        pose('head',-9,3,-12)
        pose('arm_R',-33,11,-14)
        pose('fore_R',-61,-10,49)
        pose('arm_L',10,-14,0)
        pose('fore_L',-43,0,5)
        pose('thigh_L',14,-11,11)
        pose('calf_L',-8,0,0)
    if i==3:
        pose('spine',-3,0,-13)
        pose('head',-10,0,13)
        pose('thigh_R',-5,11,-18)
        pose('arm_L',-10,-9,4)
        pose('arm_R',0,8,-12)
        pose('fore_R',-11,-4,4)
    if i==4:
        pose('arm_L',-9,-14,10)
        pose('fore_L',-96,14,-26)
    scene.render.filepath=str((ROOT/'Content/UI' if 'render' in args else OUT)/(name+'.png'))
    bpy.ops.render.render(write_still=True)
    rig.location.x=(i-2)*128


if 'build' in args:
    if not bpy.app.background:
        raise RuntimeError('Run in a separate Blender background process.')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    studio(bpy.context.scene)
    for k in range(5):
        build(k)
    bpy.ops.object.select_all(action='DESELECT')
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                space=area.spaces.active
                space.overlay.show_overlays=False
                space.shading.color_type='MATERIAL'
                space.shading.show_cavity=True
                space.region_3d.view_distance=624
                space.region_3d.view_location=(0,0,94)
                space.region_3d.view_rotation=Euler((radians(87),0,radians(13))).to_quaternion()
                space.region_3d.view_perspective='ORTHO'
    FILE.parent.mkdir(exist_ok=True)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(FILE),compress=True)
else:
    bpy.ops.wm.open_mainfile(filepath=str(FILE))
if 'export' in args:
    for name in NAMES:
        export(name)
if 'render' in args or 'draft' in args:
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
    scene.cycles.use_denoising=True
    scene.cycles.samples=48 if 'render' in args else 6
    scene.cycles.max_bounces=4
    scene.render.resolution_x=896 if 'render' in args else 448
    scene.render.resolution_y=1408 if 'render' in args else 704
    scene.render.resolution_percentage=100
    for i in range(5):
        if not any(n in args for n in NAMES) or NAMES[i] in args:
            portrait(scene,i)
