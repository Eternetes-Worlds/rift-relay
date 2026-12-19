"""Blender 5.3. Rebuild Art/LostFort.blend and the modular Unreal kit in Saved/Fort."""
import sys
import bpy
import bmesh
from math import sin, cos, pi, sqrt
from pathlib import Path
from random import Random

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'Saved'/'Fort'
sys.path.insert(0,str(ROOT/'Tools'))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
scene = bpy.context.scene
scene.unit_settings.system='METRIC'
scene.unit_settings.scale_length=.01
import FortStone
surfaces={0:'Rubble',1:'Flagstone',7:'Court',8:'Bark',9:'Moss',10:'Mortar',11:'Vesper'}
maps=['T_'+v+suffix for v in surfaces.values() for suffix in ('','_N')]
if not all((OUT/(name+'.png')).exists() for name in maps):
    FortStone.bake_all()
else:
    for name in maps:
        tex=bpy.data.images.load(str(OUT/(name+'.png')))
        tex.name=name
        if name.endswith('_N'):
            tex.colorspace_settings.name='Non-Color'
        assert tuple(tex.size)==(1024,1024),name
        tex.pack()

# Finish 0 is masonry, 1 paving, 2 hewn stone, 3 iron, 4 glass, 5 cloth, 6 slate.
def paint(name, value, finish=2):
    m=bpy.data.materials.new(name)
    m.diffuse_color=(*value,1)
    m['finish']=finish
    if not m.use_nodes:
        m.use_nodes=True
    tree=m.node_tree
    bs=tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=m.diffuse_color
    bs.inputs['Roughness'].default_value=.79
    if finish==3:
        bs.inputs['Metallic'].default_value=.62
    if finish==4:
        bs.inputs['Emission Color'].default_value=m.diffuse_color
        bs.inputs['Emission Strength'].default_value=2.
    if finish in surfaces:
        image='T_'+surfaces[finish]
        normal=tree.nodes.new('ShaderNodeNormalMap')
        normal.location=(-470,-290)
        for k in range(2):
            t=tree.nodes.new('ShaderNodeTexImage')
            t.image=bpy.data.images[image+('_N' if k else '')]
            t.location=(-850,-320*k)
            tree.links.new(t.outputs['Color'],normal.inputs['Color'] if k else bs.inputs['Base Color'])
        tree.links.new(normal.outputs['Normal'],bs.inputs['Normal'])
    return m


mortar=paint('Lime and sandstone',(.85,.89,.98),10)
wall=paint('Lichen ashlar',(.90,.95,1.),0)
floor=paint('Worn flags',(.81,.87,.94),1)
trim=paint('Limestone',(.47,.42,.338))
grey=paint('Weathered sill',(.28,.29,.31))
dark=paint('Basalt',(.081,.099,.125))
slate=paint('Raven slate',(.044,.094,.132),6)
iron=paint('Iron',(.039,.042,.052),3)
gold=paint('Aged brass',(.79,.407,.088),3)
honey=paint('Candle',(.99,.33,.041),4)
amber=paint('Amber glass',(.98,.54,.127),4)
azure=paint('Sapphire glass',(.079,.36,.78),4)
ruby=paint('Ruby glass',(.8,.061,.027),4)
blue=paint('Azure standard',(.022,.23,.395),5)
red=paint('Crimson standard',(.44,.015,.037),5)
leaf=paint('Spruce',(.052,.126,.104),5)
V,F,M=[],[],[]


def polygon(indices,mat):
    F.append(indices)
    M.append(mat)


def solid(low,high,mat,cap=True):
    a=len(V)
    n=len(low)
    V.extend(low+high)
    for i in range(n):
        j=(i+1)%n
        polygon([a+i,a+j,a+n+j,a+n+i],mat)
    if cap:
        polygon(list(range(a,a+n)),mat)
        polygon(list(range(a+n,a+2*n)),mat)


def block(x,y,z,w,l,h,mat):
    def ring(v):
        return [(x+i*w/2,y+j*l/2,v) for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]]
    solid(ring(z-h/2),ring(z+h/2),mat)


def slab(x,points,d,mat):
    solid([(x-d/2,y,z) for y,z in points],[(x+d/2,y,z) for y,z in points],mat)


def post(x,y,z,r,h,mat,top=None,n=12):
    def loop(radius,level):
        return [(x+radius*cos(i*2*pi/n+pi/n),y+radius*sin(i*2*pi/n+pi/n),level) for i in range(n)]
    solid(loop(r,z),loop(top if top is not None else r,z+h),mat)


def ring(x,y,z,r,t,d,mat,n=24):
    for i in range(n):
        a,b=i*2*pi/n,(i+1)*2*pi/n
        slab(x,[(y+w*cos(k),z+w*sin(k)) for k,w in [(a,r),(b,r),(b,r-t),(a,r-t)]],d,mat)


def lancet(x,y,z,r,h,t,d,mat,fill=None):
    # Two circular segments meet above the jambs. Voussoirs are individual solids.
    for sign in (-1,1):
        block(x,y+sign*(r+t*.5),z+h*.5,d,t,h,mat)
        def arc(u,width=0):
            a=u*pi/3
            return (y+sign*((2*r+width)*cos(a)-r),z+h+(2*r+width)*sin(a))
        for i in range(9):
            a,b=i/9,(i+1)/9
            slab(x,[arc(a),arc(a,t),arc(b,t),arc(b)],d,mat)
        if fill:
            slab(x+4,[(y,z),(y+sign*r,z)]+[arc(i/9) for i in range(10)],5,fill)
    if fill:
        block(x-4,y,z+h*.5+r*.72,d*.55,t*.43,h+1.44*r,iron)
        for k in range(1,5):
            block(x-4,y,z+(h+r)*k/5,d*.55,r*1.88,3,iron)


def finish(label, bevel=1.4):
    name='SM_Fort'+label
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata([(x,-y,z) for x,y,z in V],[],F)
    mesh.update()
    palette=list(dict.fromkeys(M))
    for mat in palette:
        mesh.materials.append(mat)
    for f,mat in zip(mesh.polygons,M):
        f.material_index=palette.index(mat)
    V.clear()
    F.clear()
    M.clear()
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if bevel:
        # Keep small window tracery sharp while rolling the big exposed edges.
        edges=[e for e in bm.edges if e.is_manifold and e.calc_length()>15 and
               min(k.calc_length() for v in e.verts for k in v.link_edges)>bevel*4]
        bmesh.ops.bevel(bm,geom=edges,offset=bevel,segments=1,affect='EDGES',clamp_overlap=True)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    obj=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(obj)
    for uvname in ('Course','RG','Finish'):
        mesh.uv_layers.new(name=uvname)
    uv,rg,bf=mesh.uv_layers
    for face in mesh.polygons:
        mat=palette[face.material_index]
        r,g,b=mat.diffuse_color[:3]
        axis=max(range(3),key=lambda j:abs(face.normal[j]))
        for j in face.loop_indices:
            x,y,z=mesh.vertices[mesh.loops[j].vertex_index].co
            scale={0:610,1:715,7:1600,8:210,9:395,10:533,11:402}.get(mat['finish'],260)
            uv.data[j].uv=((y if axis==0 else x)/scale,(y if axis==2 else z)/scale)
            rg.data[j].uv=(r,1-g)
            # Each mesh uses one of three material pairs in Unreal.
            k=mat['finish']
            bf.data[j].uv=(b,1-(k%2 if k>=8 else k)/8)
    export=mesh.copy()
    export.materials.clear()
    export.materials.append(wall)
    temp=bpy.data.objects.new('Export',export)
    scene.collection.objects.link(temp)
    temp.select_set(True)
    bpy.context.view_layer.objects.active=temp
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')),use_selection=True,
        object_types={'MESH'},apply_unit_scale=True,axis_forward='-Y',axis_up='Z',
        bake_anim=False,mesh_smooth_type='FACE',use_mesh_modifiers=False)
    bpy.data.objects.remove(temp,do_unlink=True)
    bpy.data.meshes.remove(export)
    print('FORT',label,len(mesh.polygons),flush=True)

# One metre in the scene is 100 game units. All origins sit on the ground
# except the floor slab, whose origin is on its upper surface.
block(0,0,-40,1600,1600,80,floor)
finish('Deck',0)
block(0,0,690,240,1600,1380,wall)
for z,w,h,m in [(72,282,144,dark),(158,287,26,grey),(570,288,42,grey),
                 (628,296,44,trim),(1206,273,66,dark),(1264,294,54,grey)]:
    block(0,0,z,w,1600,h,m)
for i in range(8):
    y=-700+i*200
    block(0,y,1440,244,127,144,wall)
    block(0,y,1512,260,134,25,grey)
    block(-120,y,1375,62,107,96,trim)
finish('Curtain',2)

# A thick pier, plus companions for a gallery edge and sloping stair.
block(0,0,260,236,236,520,mortar)
for z,w,h,m in [(45,284,90,dark),(103,264,26,trim),(415,259,34,trim),(470,281,70,grey),(507,310,26,trim)]:
    block(0,0,z,w,w,h,m)
for i in (-1,1):
    for j in (-1,1):
        post(105*i,105*j,112,29,306,grey,26,8)
finish('Pier',2)
block(0,0,105,322,574,210,mortar)
block(0,0,36,345,598,72,dark)
block(0,0,214,348,600,34,trim)
for i in (-1,1):
    block(0,i*234,244,324,113,60,grey)
    block(0,i*234,279,335,118,16,trim)
    for j in (-1,1):
        block(i*164,j*233,134,25,82,121,grey)
finish('Cover',2)
block(0,0,42,74,600,84,wall)
block(0,0,89,85,600,16,trim)
for sign in (-1,1):
    block(0,sign*228,120,77,132,54,grey)
    block(0,sign*228,150,84,139,14,trim)
finish('Rail',1.8)
for i in range(30):
    x=-700+(i+.5)*1400/30
    block(x,0,10*(i+1),1400/30,640,20*(i+1),wall)
    block(x-1,0,20*i+16,1400/30+2,645,9,grey if i%4 else trim)
    for s in (-1,1):
        block(x,s*304,20*i+24,1400/30,33,12,trim)
finish('Stair',1.2)
lancet(0,0,0,200,138,39,92,trim)
for j in (-1,1):
    for k in (-1,1):
        post(45*j,219*k,0,14,163,grey,14,8)
        block(43*j,219*k,151,35,53,21,grey)
finish('Arch',1.1)

# Elaborate cathedral front. Local -X faces into the courtyard.
def rose(x,z,r):
    for radius,t,m in [(r+62,47,grey),(r+20,22,trim),(r,13,iron),(r*.72,12,gold),(r*.27,17,iron)]:
        ring(x,0,z,radius,t,34,m,36)
    for k in range(12):
        a,b=k*pi/6,(k+1)*pi/6
        slab(x+16,[(0,z),(r*cos(a),z+r*sin(a)),(r*cos(b),z+r*sin(b))],13,azure if k%2 else ruby)
        mid=(a+b)/2
        y,w=r*.59*cos(mid),z+r*.59*sin(mid)
        ring(x-17,y,w,r*.151,9,19,iron,14)
        ring(x-16,y,w,r*.124,r*.123,8,honey,14)
        slab(x-17,[(i*cos(a)+j*sin(a),z+i*sin(a)-j*cos(a)) for i,j in
                   [(0,-6),(r,-11),(r,11),(0,6)]],20,trim)
    ring(x-35,0,z,r*.245,r*.244,17,amber,16)
    ring(x-53,0,z,r*.14,14,11,iron,16)


block(0,0,1240,625,2240,2480,wall)
slab(0,[(-1120,2479),(0,3490),(1120,2479)],634,wall)
for sign in (-1,1):
    slab(-13,[(sign*1250,2380),(0,3515),(0,3630),(sign*1250,2495)],835,slate)
    for y in (628,991):
        block(-369,sign*y,1220,221,158,2440,grey)
        for z in (707,1430,2130,2441):
            block(-369,sign*y,z,254,214,53,trim)
        post(-369,sign*y,2460,126,477,slate,6,8)
    for k in range(3):
        lancet(-358,sign*807,352+k*674,80,338,22,44,trim,amber if k%2 else honey)
    for j in range(18):
        block(-357,sign*(58+j*58),3325-j*52,98,61,75,trim)
for z in [232,1032,2530]:
    block(-372,0,z,130,2200,67,trim)
rose(-380,1870,488)
for i in range(-2,3):
    lancet(-368,i*211,1096,72,125,18,40,grey,honey)
lancet(-423,0,0,323,376,59,145,grey,iron)
for y in range(-275,300,50):
    block(-460,y,256,22,35,500,dark)
for z in (142,425):
    block(-480,0,z,28,602,26,gold)
post(0,0,3460,92,264,grey,53,8)
post(0,0,3724,71,397,slate,3,8)
finish('Minster',1.7)

# Round watchtower with a flared machicolation, individual corbels and slate courses.
post(0,0,0,485,2140,wall,447,16)
for z,r,h,m in [(0,540,184,dark),(172,516,48,grey),(925,487,60,trim),
                (1570,469,55,grey),(2004,511,61,trim),(2065,552,144,wall),
                (2210,563,44,trim),(2500,446,83,dark)]:
    post(0,0,z,r,h,m,None,16)
for i in range(16):
    a=2*pi*i/16
    def radial(r,z,w,l,h,m):
        def loop(v):
            return [((r+s*w)*cos(a)-t*l*sin(a),(r+s*w)*sin(a)+t*l*cos(a),v)
                    for s,t in ((-.5,-.5),(.5,-.5),(.5,.5),(-.5,.5))]
        solid(loop(z-h/2),loop(z+h/2),m)
    radial(482,1940,110,87,167,grey)
    radial(475,2330,125,109,162,wall)
    radial(475,2418,141,123,18,trim)
    if i%2==0:
        for z in (1204,1770):
            radial(456,z,46,99,212,dark)
            radial(483,z,8,36,163,honey)
            radial(458,z-124,80,134,26,trim)
post(0,0,2240,406,309,wall,None,16)
for i in range(12):
    r=470-i*38
    post(0,0,2550+i*98,r,102,slate,r-44,16)
post(0,0,3718,42,77,gold,23,10)
post(0,0,3793,27,263,iron,1,8)
finish('Spire',1.8)

# Recessed chapel window, with a clover light and stone mullions.
block(23,0,350,68,427,700,dark)
for j in (-1,1):
    lancet(-36,80*j,92,61,263,17,37,trim,honey)
    block(-29,j*208,355,95,59,753,grey)
    block(-31,j*208,758,112,84,66,trim)
    post(-31,j*208,791,54,162,slate,2,8)
lancet(-32,0,37,172,327,26,51,grey)
ring(-54,0,523,71,15,29,trim,24)
for i in range(4):
    ring(-59,28*cos(i*pi*.5),523+28*sin(i*pi*.5),24,23,15,amber,10)
block(-49,0,37,120,516,74,trim)
finish('Window',1)

for name,colour in [('West',blue),('East',red)]:
    # Pleated swallowtail with a gilded blade and a three-point crown.
    block(-53,0,532,18,330,17,gold)
    for j in (-1,1):
        block(-22,j*118,530,71,13,28,iron)
        block(-53,j*168,532,33,23,33,gold)
    def wave(y):
        return -63+6*cos(y*.092)
    for i in range(-12,12):
        def edge(j):
            y=j*11
            return [(wave(y),y,abs(y)*.77+5),(wave(y),y,521)]
        a,b=edge(i),edge(i+1)
        quad=[a[0],b[0],b[1],a[1]]
        solid(quad,[(x+6,y,z) for x,y,z in quad],gold if i in (-11,10) else colour)
    slab(-75,[(-10,303),(-10,151),(0,106),(10,151),(10,303)],6,gold)
    block(-75,0,300,9,119,15,gold)
    block(-75,0,329,10,16,63,gold)
    slab(-75,[(-46,379),(-74,448),(-25,412),(0,479),(25,412),(74,448),(46,379)],8,gold)
    finish(name,0)

post(0,0,0,77,32,grey,71,8)
post(0,0,30,51,149,dark,37,8)
post(0,0,172,46,54,iron,86,10)
post(0,0,211,89,21,gold,None,10)
post(0,0,223,56,94,honey,39,10)
post(0,0,317,76,11,gold,None,10)
post(0,0,328,80,89,slate,6,10)
for k in range(10):
    post(55*cos(k*pi/5),55*sin(k*pi/5),220,5,109,iron,None,5)
finish('Beacon',0)
post(0,0,0,32,713,dark,8,7)
for i in range(10):
    r=279-23*i
    post(0,0,169+72*i,r,308-14*i,leaf if i%2 else dark,1,11)
finish('Fir',0)


# The distant range uses asymmetric ridgelines and strata, never collision.
rand=Random(5204)
for x,y,w,h in [(-1200,0,1580,2720),(0,330,1960,3810),(1450,150,1430,2160),(0,-930,1250,1970)]:
    shift=rand.uniform(-.35,.35)
    n=21
    ribs=[rand.uniform(.73,1.22) for i in range(n)]
    prev=None
    for level in range(10):
        frac=level/9
        cur=len(V)
        for i in range(n):
            radius=w*(1-.98*frac)*ribs[i]*rand.uniform(.81,1.25)
            V.append((x+radius*cos(i*2*pi/n)+frac*shift*w,y+radius*sin(i*2*pi/n),
                      h*frac+rand.uniform(-.07,.07)*h*(1.-.86*frac)))
        if prev is not None:
            for i in range(n):
                j=(i+1)%n
                polygon([prev+i,prev+j,cur+j,cur+i],grey if level>7 and rand.random()<.54 else dark)
        else:
            polygon(list(range(cur,cur+n)),dark)
        prev=cur
    polygon(list(range(prev,prev+n)),grey)
finish('Crag',0)

# Inlaid compass, flush with the surrounding floor.
def inlay(points,z,mat):
    solid([(x,y,z-1) for x,y in points],[(x,y,z) for x,y in points],mat)


for radius,thickness,mat in [(563,42,dark),(548,6,gold),(468,22,grey),(435,9,gold),(213,17,dark),(184,7,gold)]:
    for i in range(64):
        a,b=i*pi/32,(i+.974)*pi/32
        inlay([(r*cos(k),r*sin(k)) for r,k in [(radius,a),(radius,b),(radius-thickness,b),(radius-thickness,a)]],1.3,mat)
for i in range(16):
    angle=i*pi/8
    for s in (-1,1):
        inlay([(r*cos(k),r*sin(k)) for r,k in [(110,angle),(275 if i%2 else 410,angle),
               (173,angle+s*.159)]],2,gold if s==1 else dark)
    for j in range(3):
        a=angle+j*pi/24
        inlay([(r*cos(k),r*sin(k)) for r,k in [(477,a),(515,a+.035),(477,a+.07)]],1.3,dark)
finish('Seal',0)

# The origin of each carved doorway is the centre of its threshold.
# Two openings on the sides and a third opening facing the bridge share it.
court=paint('Smoke and ivory marble',(.92,.93,.95),7)
block(0,0,-40,1600,1600,80,court)
finish('Court',0)

for s in (-1,1):
    block(0,s*540,260,82,540,520,wall)
    # A two-centred arch, crossed by a shallow keystone at the crown.
    def archpoint(t,r=0):
        return (s*(270*cos(t*pi/2)+r*(1-.46*t)),213+229*t+r*t*.73)
    for i in range(14):
        a,b=i/14,(i+1)/14
        p,q=archpoint(a),archpoint(b)
        slab(0,[p,q,(q[0],520),(p[0],520)],82,wall)
        slab(0,[p,q,archpoint(b,36),archpoint(a,36)],119,trim if i%3 else grey)
    for z,h,m in [(31,62,dark),(71,16,trim),(489,35,grey),(512,16,gold)]:
        block(0,s*553,z,103,510,h,m)
    for side in (-1,1):
        for y in (305,746):
            post(48*side,s*y,0,31,66,grey,None,8)
            post(48*side,s*y,66,21,339 if y==746 else 130,trim,None,10)
            post(48*side,s*y,401 if y==746 else 196,25,30,grey,37,8)
        x=side*45
        lancet(x,s*534,114,80,140,21,24,trim)
        lancet(x+side*7,s*534,114,67,140,8,22,iron,amber)
        # Outside and inside use the same bronze window leading.
        for z in (163,206,249,292):
            block(x+side*17,s*534,z,9,133 if z<280 else 94,5,iron)
        block(x+side*17,s*534,229,10,7,229,iron)
        block(x,s*534,105,66,247,26,grey)
        block(x+side*19,s*534,109,23,207,6,gold)
block(0,0,505,98,620,30,dark)
for side in (-1,1):
    slab(side*61,[(0,412),(49,459),(0,511),(-49,459)],16,gold)
    slab(side*72,[(0,429),(31,459),(0,490),(-31,459)],9,amber)
finish('Portal',1.)

# Deep altar wall and a ribbed ceiling, local +Y faces the outer curtain.
block(0,810,260,1620,84,520,wall)
block(0,749,49,1620,64,98,dark)
block(0,743,106,1620,78,16,trim)
for x in (-675,-394,394,675):
    post(x,739,78,37,386,trim,None,10)
    post(x,739,402,37,68,grey,64,10)
    post(x,739,60,55,96,grey,32,10)
for x in (-534,534):
    block(x,757,260,171,29,270,dark)
    for i in range(-2,3):
        block(x+i*29,732,253,17,20,167-abs(i)*29,amber)
    block(x,735,142,188,47,19,gold)
for i in range(16):
    a,b=2*pi*i/16,2*pi*(i+1)/16
    def rosette(r,angle):
        return (r*cos(angle),315+r*sin(angle))
    for r,w,m in [(182,23,trim),(157,11,gold),(145,143,dark)]:
        # vertical rose window built in the XZ plane
        pts=[rosette(j,k) for k,j in [(a,r),(b,r),(b,r-w),(a,r-w)]]
        solid([(x,704,z) for x,z in pts],[(x,758,z) for x,z in pts],m)
for i in range(9):
    block(-720+i*180,0,512,177,1540,12,grey)
for s in (-1,1):
    for i in range(8):
        t=i/8
        block(s*(45+90*i),0,488-31*t*t,91,47,40,trim)
        block(0,s*(45+90*i),488-31*t*t,47,91,40,trim)
for z,r,h,m in [(451,85,19,grey),(440,73,14,gold),(417,54,24,honey),(408,36,13,iron)]:
    post(0,0,z,r,h,m,None,12)
for i in range(12):
    a=i*pi/6
    post(51*cos(a),51*sin(a),414,4,36,iron,None,6)
finish('Sanctum',1.2)

for kind in ('Chalice','Crown'):
    def badge(points,y,mat):
        solid([(x,y,315+z) for x,z in points],[(x,y+8,315+z) for x,z in points],mat)
    for s in (-1,1):
        if kind=='Chalice':
            badge([(0,-97),(s*98,5),(s*101,51),(s*70,87),(s*30,83),(0,51)],674,ruby)
        else:
            badge([(0,-108),(s*67,-48),(s*83,60),(0,95)],674,azure)
        badge([(0,62),(s*11,55),(s*11,16),(s*47,16),(s*47,-5),(s*11,-5),(s*11,-46),(0,-58)],662,amber)
    finish(kind,0)

# Upper reliquary lantern roof with crockets and a finial.
block(0,0,42,1740,1740,84,grey)
block(0,0,81,1770,1770,14,gold)
for i in range(9):
    def quad(size,height):
        return [(x*size,y*size,height) for x,y in [(-1,-1),(1,-1),(1,1),(-1,1)]]
    solid(quad(894-83*i,85+i*46),quad(797-83*i,137+i*46),slate)
for s in (-1,1):
    for t in (-1,1):
        post(776*s,776*t,83,92,139,trim,71,8)
        post(776*s,776*t,220,85,231,slate,6,8)
        post(776*s,776*t,445,12,72,gold,2,8)
post(0,0,485,168,55,trim,None,12)
post(0,0,539,126,126,honey,None,12)
for i in range(12):
    a=i*pi/6
    post(125*cos(a),125*sin(a),538,13,133,iron,None,6)
post(0,0,663,165,240,slate,12,12)
post(0,0,889,26,118,gold,2,10)
finish('Canopy',0)

# Vigil of the gate. The knight faces local -X. Superelliptic cross
# sections define the hem, cuisses, gorget, visor and overlapping pauldrons.
from mathutils import Vector
ivory=paint('Veined alabaster',(.56,.534,.467))
shade=paint('Silvered recess',(.225,.236,.249))
bronze=paint('Antique gold',(.474,.273,.089),3)
def form(sections,mat,n=16):
    for a,b in zip(sections,sections[1:]):
        def section(v):
            x,y,z,d,w=v
            return [(x+cos(i*2*pi/n)*d,y+sin(i*2*pi/n)*w,z) for i in range(n)]
        solid(section(a),section(b),mat)
def shaft(a,b,r,s,mat,n=10):
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    u=axis.orthogonal().normalized()
    v=axis.cross(u)
    def loop(p,r):
        return [tuple(p+r*(u*cos(i*2*pi/n)+v*sin(i*2*pi/n))) for i in range(n)]
    solid(loop(a,r),loop(b,s),mat)

for z,r,h,m,t in [(0,189,29,dark,189),(29,182,32,grey,159),(61,159,12,bronze,159),
                 (73,145,97,wall,145),(170,151,19,grey,169),(189,175,19,trim,175),(208,162,9,gold,162)]:
    post(0,0,z,r,h,m,t,8)
for i in range(8):
    a=i*pi/4+pi/8
    post(132*cos(a),132*sin(a),70,15,104,trim,None,8)
for s in (-1,1):
    y=s*55
    form([(-24,y,217,58,27),(-23,y,230,60,28),(2,y,258,32,25)],ivory)
    form([(4,y,249,24,20),(11,y,306,33,26),(0,y,339,29,25),
          (2,s*36,432,49,32)],trim)
    form([(-14,y,310,26,29),(-25,y,336,38,33),(-13,y,357,25,30)],ivory,9)
    post(-1,y,255,28,12,bronze,28)
    # Cloak folds cut deep so the figure reads against the sky.
    for j in range(5):
        shaft((49+13*cos(j*2.7),s*(20*j+3),236+8*j),(47,s*(14*j+4),522),30,19,shade if j%2 else grey)
form([(0,0,350,68,101),(0,0,424,45,65),(0,0,464,53,71),(-8,0,513,71,99),(0,0,546,53,75)],ivory)
for z,r,w in [(352,72,103),(392,60,83),(421,54,76),(539,58,72)]:
    form([(0,0,z,r,w),(0,0,z+12,r-4,w-2)],bronze)
for s in (-1,1):
    for j in range(3):
        y=s*(111-9*j)
        form([(1,y,477+18*j,44,40),(3,y,508+18*j,48,42),
              (2,y,531+17*j,31,20)],ivory if j%2==0 else trim)
        post(1,y,479+18*j,47,5,bronze,None,12)
    shaft((0,s*110,495),(-43,s*112,429),33,26,shade)
    shaft((-51,s*114,427),(-106,s*14,455-20*s),32,24,ivory)
    shaft((-81,s*62,438-10*s),(-93,s*42,450-16*s),34,32,bronze)
    for j in range(4):
        shaft((-133,s*20,459-21*s-7*j),(-128,-s*6,457-21*s-7*j),7,8,trim,7)
# Great helm, swept brow, breathing slots and a gilded crown.
post(0,0,531,46,34,shade,45,12)
form([(0,0,556,51,43),(-9,0,601,58,54),(-6,0,632,55,50),
      (0,0,657,43,38),(0,0,670,8,8)],ivory,14)
for s in (-1,1):
    face=[(-77,0,603),(-28,s*49,610),(-24,s*44,565),(-71,0,548)]
    solid(face,[(x+14,y,z) for x,y,z in face],trim)
    shaft((-78,0,610),(-32,s*48,618),8,7,dark,8)
    shaft((-79,0,621),(-27,s*51,628),5,7,bronze)
    for j in range(3):
        shaft((-74+11*j,s*(8+10*j),565+4*j),(-78+11*j,s*(8+10*j),587+4*j),3,3,dark,6)
    for j in range(5):
        shaft((0,s*47,600+j*7),(24+j*12,s*(90-j*6),661+j*12),13,2,bronze,7)
shaft((-81,0,548),(-80,0,629),6,9,bronze)
# A double-edged blade, fuller, swept quillons and pommel.
for s in (-1,1):
    slab(-116,[(0,216),(s*22,260),(s*22,405),(0,411)],15,ivory if s>0 else shade)
    shaft((-116,0,404),(-116,91*s,392),14,9,bronze)
    post(-116,89*s,378,13,28,gold,None,8)
block(-125,0,335,4,6,150,bronze)
post(-116,0,400,12,98,bronze)
post(-116,0,493,23,23,gold,9,8)
finish('Sentinel',1.)

# Two carved tazzas and a decagonal catch basin. Separate water mesh
# uses the court shader's custom animated companion in Unreal.
def course(z,inner,outer,h,m,n=24):
    for i in range(n):
        def loop(v):
            return [(r*cos(a),r*sin(a),v) for r,a in
                    [(inner,i*2*pi/n),(outer,i*2*pi/n),(outer,(i+1)*2*pi/n),(inner,(i+1)*2*pi/n)]]
        solid(loop(z),loop(z+h),m)
post(0,0,0,272,18,dark,272,16)
post(0,0,18,262,23,grey,246,16)
for z,r,h,m in [(40,246,45,wall),(82,248,14,bronze),(96,262,19,trim)]:
    course(z,212,r,h,m,16)
for i in range(16):
    a=pi*i/8
    post(240*cos(a),240*sin(a),41,18,54,trim,22,8)
for j,(z,r) in enumerate([(94,137),(228,77)]):
    post(0,0,z-57,53-j*18,53,grey,42-j*19,12)
    post(0,0,z-9,43-j*18,46,trim,32-j*16,12)
    post(0,0,z+35,48-j*19,13,gold,None,12)
    post(0,0,z+47,41-j*19,46,ivory,r,24)
    course(z+91,r-16,r+4,18,grey)
    course(z+107,r-13,r+8,9,gold)
    for i in range(12):
        a=pi*i/6
        shaft((22*cos(a),22*sin(a),z+44),(r*cos(a),r*sin(a),z+93),7,12,bronze,7)
post(0,0,311,18,53,bronze,12)
post(0,0,361,18,12,gold,20)
finish('Fountain',1.)
water=paint('Spring water',(.08,.38,.42))
for r,z in [(218,90),(127,203),(69,337)]:
    post(0,0,z-7,r,7,water,None,48)
for j,(r,z,bottom,length,count) in enumerate([(0,370,337,51,6),(62,337,202,52,8),(121,204,89,64,12)]):
    for i in range(count):
        a=2*pi*(i+.33)/count
        def drop(t):
            d=r+length*t
            return (d*cos(a),d*sin(a),z+(bottom-z)*t*t+(242 if not j else 108)*t*(1-t))
        for k in range(12):
            shaft(drop(k/12),drop((k+1)/12),5,5.1,water,7)
        x,y,h=drop(1.)
        post(x,y,h-2,16,6,water,4,8)
finish('Flow',0)

# Alpine silhouettes. Each tier carries asymmetric drooping boughs.
spruce=paint('Deep fir',(.018,.074,.054),5)
tips=paint('Silver fir',(.062,.178,.121),5)
bark=paint('Scots pine bark',(.072,.048,.036))
rand=Random(1702)
post(0,0,0,50,1570,bark,7,9)
for j in range(13):
    n=21
    phase=j*1.73
    r=483-32*j
    z=254+110*j
    for i in range(n):
        a,b=i*2*pi/n+phase,(i+1)*2*pi/n+phase
        def bough(t,rad,h):
            return (rad*cos(t),rad*sin(t),h)
        v=r*rand.uniform(.65,1.29)
        pts=[bough(a,r*.43,z+41),bough(a*.5+b*.5,v,z-rand.uniform(0,154)),bough(b,r*.43,z+41)]
        ix=len(V)
        V.extend([*pts,(0,0,z+min(410,r+195)),(0,0,z+22)])
        for k in range(3):
            polygon([ix+k,ix+(k+1)%3,ix+3],rand.choice((leaf,spruce,tips if j>6 else spruce)))
            polygon([ix+k,ix+4,ix+(k+1)%3],spruce)
finish('Pine',0)

# Ridges are built along X, with a folded cliff face on the near side.
snow=paint('Windblown snow',(.72,.79,.87))
granite=paint('Granite wall',(.158,.191,.237))
ice=paint('Glacial shadow',(.396,.487,.565))
for j in range(2):
    n=114
    rings=[]
    for i in range(n+1):
        u=i/n
        h=3320+710*sin(7*u+1+j)+684*sin(18*u+5+j)+320*sin(39*u)+129*sin(81*u)+rand.uniform(-91,91)
        h*=.36+.64*sin(u*pi)**.54
        rings.append((h,rand.uniform(-147,147),400*sin(43*u)+160*sin(91*u)+rand.uniform(-110,110)))
    base=len(V)
    for k in range(15):
        t=k/14
        for i,(h,dx,dy) in enumerate(rings):
            x=-4850+i*9700/n+dx*.17+720*t+135*sin(7*t+i*.09)
            y=1000*j-2310+3100*t+dy*(1.2-t*.5)+rand.uniform(-67,67)
            z=t*h*(1+.11*j)+rand.uniform(-58,58)
            v=len(V)
            V.append((x,y,z))
            if i and k:
                snowline=3280+150*sin(i*.27)+.6*dy+rand.uniform(-190,190)
                m=(snow if z>snowline else ice if z>snowline-215 else
                   granite if k>4 else dark)
                f=[v-1,v-n-2,v-n-1,v]
                polygon(f,m)
    for i in range(n):
        a=base+14*(n+1)+i
        ix=len(V)
        V.extend([(V[w][0],2900+1200*j,-200) for w in [a,a+1]])
        polygon([a,a+1,ix+1,ix],granite)
finish('Range',0)

# Small wings in the outer curtain. Local X runs away from the courtyard.
vesper=paint('Oxidised corner keys',(.98,.98,.98),11)
bark=paint('Pine bark',(.95,.88,.79),8)
moss=paint('Wood sorrel',(.92,.93,.84),9)
jade=paint('Verdant glass',(.044,.593,.243),4)
lilac=paint('Moonstone',(.19,.095,.64),4)
fern=[paint('Frond %d'%i,c,5) for i,c in enumerate([
    (.036,.112,.049),(.069,.193,.062),(.157,.302,.073),(.36,.433,.072)])]
wax=paint('Beeswax',(.894,.635,.337))


def arch_point(t,s,outer=0):
    return s*(240*cos(t*pi/2)+outer*(1-.41*t)),198+242*t+.71*outer*t


def passage(forest):
    # Three rings of dressed voussoirs around a deep arch. The grille and
    # pendants stop above the playable opening.
    glow=jade if forest else azure
    for s in (-1,1):
        block(155,s*525,260,310,570,520,mortar)
        for i in range(18):
            a,b=i/18,(i+1)/18
            p,q=arch_point(a,s),arch_point(b,s)
            slab(155,[p,q,(q[0],520),(p[0],520)],310,mortar)
            for x in (-5,315):
                for w,t,depth,m in [(0,13,39,dark),(13,45,33,trim if i%2 else grey),(45,52,21,bronze)]:
                    slab(x,[arch_point(a,s,w),arch_point(a,s,t),arch_point(b,s,t),arch_point(b,s,w)],depth,m)
            for x in (41,152,269):
                slab(x,[p,q,arch_point(b,s,-10),arch_point(a,s,-10)],15,grey)
        for x in (-12,321):
            for y in (270,325,661):
                for z,h,r,t,m in [(0,32,41,41,dark),(32,13,40,29,trim),(45,128,24,24,grey),
                                  (173,16,27,42,trim),(189,13,42,42,bronze)]:
                    post(x,s*y,z,r,h,m,t,10)
            block(x,s*512,29,60,492,58,dark)
            block(x,s*512,70,62,491,24,trim)
            block(x,s*517,457,48,493,21,grey)
            block(x,s*510,490,50,584,19,bronze)
        # Recessed paired lancets and hanging lanterns.
        for y in (483,597):
            lancet(-12,s*y,114,42,167,11,30,trim)
            lancet(-15,s*y,114,37,167,5,21,iron,glow)
        for z,r,h,t,m in [(132,11,46,26,iron),(178,34,11,32,bronze),
                          (189,25,78,25,glow),(267,34,12,34,bronze),(279,35,34,5,iron)]:
            post(-60,s*370,z,r,h,m,t,8)
        block(-33,s*370,170,76,15,12,bronze)
        for i in range(6):
            a=i*pi/3
            post(-60+25*cos(a),s*370+25*sin(a),186,3,84,iron,None,6)
    for x in (-34,340):
        slab(x,[(0,403),(54,456),(0,515),(-54,456)],28,bronze)
        slab(x,[(0,422),(32,456),(0,494),(-32,456)],33,glow)
    if forest:
        # Trailing vines grow over the dressed stones without masking the arch.
        vines=Random(615)
        for s in (-1,1):
            for i in range(17):
                y=s*(232+i*32)
                length=vines.randint(5,19)
                for j in range(length):
                    z=526-j*15
                    y+=vines.uniform(-8,8)
                    x=-53-vines.uniform(0,8)
                    shaft((x,y,z),(x,y,z-17),1.8,1.8,fern[0],5)
                    for sign in (-1,1):
                        l=sign*vines.uniform(14,32)
                        slab(x-2,[(y,z),(y+l*.72,z+5),(y+l,z-19),
                                 (y+l*.32,z-11)],2,fern[vines.randint(0,2)])
    finish('WildGate' if forest else 'CryptGate',1.25)


for forest in (False,True):
    passage(forest)

# The nave. Recessed grille bays are separated by bundled half columns.
block(890,0,-40,1780,1620,80,vesper)
block(984,0,555,1352,1600,70,mortar)
block(1715,0,260,130,1620,520,mortar)
for s in (-1,1):
    block(980,s*727,262,1360,148,524,mortar)
    for y,z,w,h,m in [(591,45,117,90,dark),(587,98,126,17,trim),
                      (617,339,78,132,mortar),(546,314,63,29,trim),(523,335,90,16,bronze)]:
        block(980,s*y,z,1340,w,h,m)
    for x in (545,1005,1465):
        block(x,s*639,209,362,14,207,dark)
        for j in range(-5,6):
            post(x+30*j,s*563,100,6,221,iron,None,8)
            post(x+30*j,s*563,203,9,12,bronze,None,8)
        for z in (136,274):
            block(x,s*563,z,345,14,11,bronze)
        for z in (130,206):
            block(x,s*620,z,228,41,64,grey)
            block(x,s*618,z+32,260,61,12,trim)
            block(x,s*594,z,69,9,25,bronze)
    for x in (337,769,1239,1617):
        block(x,s*603,152,127,134,304,mortar)
        for u in (-37,0,37):
            post(x+u,s*551,28,21,248,trim if u else grey,None,10)
        for z,w,h,m in [(24,75,48,dark),(56,73,14,bronze),(257,68,31,grey),(283,85,23,trim)]:
            block(x,s*561,z,w*2,111,h,m)
        for i in range(14):
            a,b=i*pi/28,(i+1)*pi/28
            def vault(t,w):
                return (s*(514+w)*cos(t),281+(214+w)*sin(t))
            slab(x,[vault(a,0),vault(b,0),vault(b,35),vault(a,35)],59,trim if i%3 else grey)
            slab(x,[vault(a,-7),vault(b,-7),vault(b,1),vault(a,1)],22,bronze)
    for x in (540,1002,1430):
        for j in (-1,1):
            def rib(t):
                return x+206*j*(1-t),s*523*(1-t),276+236*(2*t-t*t)
            for i in range(10):
                shaft(rib(i/10),rib((i+1)/10),12,12,grey,8)
        post(x,0,481,22,32,bronze,36)
    # Bronze borders frame the recessed vault and its aisle.
    for y in (204,218):
        block(985,s*y,1,1320,5,2,bronze)
    lancet(1631,s*380,78,74,187,19,43,trim)
    lancet(1620,s*380,78,62,187,6,28,iron,azure)
    for i in range(4):
        block(1604,s*380,123+33*i,11,120,7,bronze)
    post(1574,s*241,0,28,420,trim,None,12)
    post(1574,s*241,0,39,90,grey,None,10)
# Sapphire radial glass, star tracery and suspended brass censer.
for i in range(24):
    a,b=i*pi/12,(i+1)*pi/12
    slab(1622,[(0,283),(157*cos(a),283+157*sin(a)),(157*cos(b),283+157*sin(b))],
         15,azure if i%2 else lilac)
    shaft((1606,0,283),(1606,159*cos(a),283+159*sin(a)),3,6,iron,6)
    if i%2:
        ring(1597,102*cos(a),283+102*sin(a),30,6,14,bronze,16)
for r,t,d,m in [(198,31,42,grey),(170,14,41,trim),(157,7,30,bronze),(65,9,30,iron),(42,11,36,bronze)]:
    ring(1596,0,283,r,t,d,m,48)
ring(1586,0,283,31,30.9,22,amber,16)
for i in range(8):
    a=i*pi/4
    slab(1584,[(x*cos(a)-y*sin(a),283+x*sin(a)+y*cos(a))
               for x,y in [(36,0),(66,12),(136,0),(66,-12)]],11,gold)
for x in (561,1003):
    for i in range(8):
        a,b=i*pi/4,(i+1)*pi/4
        def rim(t,h):
            return x+89*cos(t),89*sin(t),h
        shaft(rim(a,391),rim(b,391),7,7,bronze)
        if i%2:
            shaft((x,0,499),rim(a,392),3,3,iron,6)
        post(*rim(a,397),7,23,wax,None,8)
        post(*rim(a,420),5,17,honey,1,8)
finish('Crypt',.95)

# Sarcophagus of the last warden. Gilded sword on a chamfered lid.
for z,w,l,h,m in [(11,242,418,22,dark),(28,223,399,13,trim),(39,203,388,9,bronze),
                  (72,189,365,59,mortar),(107,212,389,14,bronze),(120,228,409,15,grey)]:
    block(0,0,z,w,l,h,m)
for s in (-1,1):
    for y in range(-150,151,50):
        post(s*96,y,42,8,66,trim,None,8)
    block(s*106,0,73,13,77,52,iron)
    ring(s*116,0,71,22,5,12,gold)
block(0,0,133,200,375,12,trim)
block(0,0,142,146,328,9,dark)
block(0,20,151,18,247,9,ivory)
block(0,-95,158,115,17,13,bronze)
block(0,-122,159,12,56,11,gold)
post(0,-154,155,17,9,azure,None,8)
finish('Tomb',1.65)

random=Random(513)
post(0,0,0,59,15,grey,49,10)
post(0,0,15,45,42,mortar,None,10)
post(0,0,57,51,13,bronze,55,10)
post(0,0,70,53,9,dark,None,10)
for j in range(10):
    a=j*2*pi/9
    x,y=(34*cos(a),34*sin(a)) if j<9 else (0,0)
    h=random.uniform(14,46) if j<9 else 63
    post(x,y,78,8,h,wax,None,9)
    post(x,y,78+h,4,9,amber,6,7)
    post(x,y,87+h,6,16,honey,0.9,7)
finish('Votive',.75)

# Irregular pavers fade into a moss bed at the entrance.
random=Random(746)
block(890,0,-40,1780,1620,80,moss)
path=paint('Path stone',(.178,.174,.144))
for i in range(10):
    for j in range(-1,2):
        if i>=3 and (i,j) in ((3,-1),(6,1),(8,-1),(9,1)):
            continue
        x=60+119*i+random.uniform(-6,6)
        y=j*125+random.uniform(-9,9)+24*sin(i)
        n=8
        w=random.uniform(45,60)
        outline=[(x+w*cos(a*pi/4)*random.uniform(.91,1.08),
                  y+w*sin(a*pi/4)*random.uniform(.93,1.12)) for a in range(n)]
        z=random.uniform(1,4)
        solid([(u,v,-8) for u,v in outline],[(u,v,z) for u,v in outline],path if i%2 else grey)
# Copper-coloured fallen leaves and young grass along both sides of the trail.
leafgold=paint('Fallen beech',(.532,.183,.027),5)
for i in range(324):
    x=random.uniform(10,1664)
    y=random.uniform(-629,629)
    a=random.uniform(0,2*pi)
    size=random.uniform(3,10)
    z=4.75 if abs(y)<191 else 1.1
    outline=[(x+size*cos(t+a),y+size*sin(t+a)) for t in (0,1.04,3.54,4.29)]
    solid([(u,v,z-.6) for u,v in outline],[(u,v,z+random.random()) for u,v in outline],
          random.choice((leafgold,fern[2],fern[3])))
finish('WildFloor',0)


def rock(x,y,z,r,h,mat,n=9):
    pts=[(x+r*cos(a*2*pi/n)*random.uniform(.76,1.15),
          y+r*sin(a*2*pi/n)*random.uniform(.72,1.06)) for a in range(n)]
    def band(s,t):
        return [(x+(u-x)*s,y+(v-y)*s,z+t*h+random.uniform(-.054,.054)*h) for u,v in pts]
    a,b,c,d=band(.82,0),band(1,.38),band(.69,.85),band(.32,1)
    solid(a,b,mat)
    solid(b,c,mat)
    solid(c,d,moss)


for i in range(5):
    rock(-188+93*i,0,-48,random.uniform(95,137),random.uniform(220,332),grey)
for i in range(8):
    rock(random.uniform(-194,194),-82,-20,random.uniform(22,70),random.uniform(48,142),path)
finish('MossBank',0)

# High trunks with buttressed roots, knotted boughs and layered sprays of needles.
def spray(a,b,w,m):
    a,b=Vector(a),Vector(b)
    cross=(b-a).cross(Vector((0,0,1))).normalized()
    mid=a.lerp(b,.47)
    pts=[tuple(a),tuple(mid+cross*w),tuple(b),tuple(mid-cross*w)]
    solid(pts,[tuple(Vector(p)+Vector((0,0,1.5))) for p in pts],m)


form([(0,0,0,124,111),(1,-4,69,69,73),(-7,1,227,52,48),(3,-12,473,41,38),
      (-26,-3,764,24,28),(-10,16,1128,5,4)],bark,17)
for i in range(11):
    t=i*2*pi/11
    l=random.uniform(102,186)
    shaft((42*cos(t),42*sin(t),114),(l*cos(t),l*sin(t),1),24,8,bark)
for i in range(42):
    t=i*2.4
    z=382+i*17
    reach=(1120-z)*.31+66
    base=Vector((-8,0,z))
    out=Vector((cos(t),sin(t),0))
    right=Vector((-sin(t),cos(t),0))
    end=base+out*reach+Vector((0,0,random.uniform(-74,77)))
    shaft(base,end,12,3,bark)
    for k in range(1,8):
        start=base.lerp(end,k/8)
        for s in (-1,1):
            tip=start+out*69+s*right*(96-k*9)+Vector((0,0,random.uniform(-78,14)))
            spray(start,tip,random.uniform(11,24),random.choice([leaf,fern[0],fern[1]]))
            for j in range(3):
                frond=start.lerp(tip,.2*j)
                spread=right*(20-4*j)*(-1 if j%2 else 1)
                spray(frond,frond.lerp(tip,.68)+spread-Vector((0,0,15)),9,leaf if j%2 else fern[0])
finish('Yew',0)

# Paired leaflets, flowers, grass and mushrooms soften the edges of the path.
for j in range(9):
    a=2*pi*j/9
    d=Vector((cos(a),sin(a),0))
    b=Vector((-sin(a),cos(a),0))
    reach=random.uniform(59,115)
    high=random.uniform(34,103)
    def stem(t):
        return d*(reach*t)+Vector((0,0,high*(1.9*t-1.42*t*t)))
    for k in range(8):
        u,v=k/8,(k+1)/8
        shaft(stem(u),stem(v),1.6,1,fern[2],5)
        for s in (-1,1):
            spray(stem(u),stem(v)+s*b*(4+20*sin(pi*v))+d*12+Vector((0,0,7)),6,
                  fern[(j+k)%3+1])
for j in range(100):
    t=random.uniform(0,2*pi)
    r=random.uniform(2,89)
    a=Vector((cos(t)*r,sin(t)*r,-2))
    spray(a,a+Vector((18*cos(t),18*sin(t),random.uniform(24,54))),4,fern[j%3])
caps=paint('Vermilion cap',(.577,.044,.008))
for x,y in [(74,26),(52,54),(-48,27),(-88,-26),(-42,-79)]:
    post(x,y,0,4,18,ivory,3)
    post(x,y,16,13,8,caps,5)
    post(x,y,24,5,1,ivory,5)
for i in range(4):
    x,y=random.uniform(-41,41),random.uniform(-34,34)
    h=random.uniform(65,118)
    shaft((x,y,0),(x+18,y,h),2,.9,fern[1])
    for j in range(6):
        post(x+14+6*cos(j*2.4),y+6*sin(j*2.4),h-j*5,5,7,lilac if i%2 else amber,2,6)
finish('Thicket',0)

# A split stone ring frames a brass tree, distinct from the collectible silhouettes.
for z,r,h,m,t in [(0,171,31,mortar,157),(31,159,12,grey,159),(43,136,35,path,129),
                 (78,139,8,bronze,139),(86,148,22,trim,148),(108,142,8,dark,135)]:
    post(0,0,z,r,h,m,t,12)
for radius,w,depth,m in [(155,27,66,grey),(138,8,71,bronze),(122,4,69,jade)]:
    ring(0,0,252,radius,w,depth,m,40)
for i in range(12):
    a=i*pi/6
    slab(-37,[(r*cos(a+b),252+r*sin(a+b)) for r,b in [(121,0),(144,.073),(170,0),(144,-.073)]],16,gold)
    shaft((-51,144*cos(a),252+144*sin(a)),(-43,144*cos(a),252+144*sin(a)),4,4,jade,6)
for s in (-1,1):
    for j in range(3):
        shaft((-6,0,204),(-6,s*(25+34*j),131),11,3,bronze)
    shaft((-3,0,209),(-3,s*74,278),14,6,bronze)
    for j in range(3):
        shaft((-3,s*(20+j*22),235+j*17),(-3,s*(25+j*28),340-j*9),8,3,bronze)
        ring(-5,s*(25+j*28),340-j*9,13,12.9,19,jade,10)
shaft((0,0,121),(0,0,351),21,5,bronze)
ring(-5,0,351,18,17.9,21,amber,12)
finish('Shrine',1.)

# Give the source kit a usable opening view. FBX files keep their local origins.
from mathutils import Vector
positions={
    'WildGate':(-1180,2300), 'WildFloor':(-1180,2300), 'Yew':(-500,2760),
    'Thicket':(-620,2540), 'Shrine':(250,2300), 'MossBank':(-230,3010),
    'CryptGate':(-1280,-630), 'Crypt':(-1280,-630), 'Tomb':(-105,-630), 'Votive':(-140,-339),
    'Crag':(9450,5550), 'Minster':(8400,240), 'Spire':(7350,-3690),
    'Curtain':(5100,4630), 'Fir':(5270,2820), 'Window':(4980,1030),
    'Arch':(4760,-610), 'Pier':(4520,-1910), 'Stair':(4050,-3770),
    'West':(2230,5140), 'East':(2120,4360), 'Beacon':(1770,3200),
    'Deck':(1300,1550), 'Seal':(900,-520), 'Cover':(630,-1990), 'Rail':(300,-3430),
    'Court':(1500,-5430), 'Portal':(4100,-5630), 'Sanctum':(6890,-6170),
    'Chalice':(2440,-6910), 'Crown':(2440,-7420), 'Canopy':(9340,-5210),
    'Sentinel':(1420,-6930), 'Fountain':(700,-8040), 'Flow':(700,-8040),
    'Pine':(4360,-8080), 'Range':(15960,-2380)
}
for label,(x,y) in positions.items():
    scene.objects['SM_Fort'+label].location=(x,y,0)
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type!='VIEW_3D':
            continue
        space=area.spaces.active
        space.clip_start=1.
        space.clip_end=90000.
        space.overlay.show_floor=False
        space.overlay.show_axis_x=False
        space.overlay.show_axis_y=False
        space.shading.color_type='MATERIAL'
        space.shading.show_cavity=True
        space.region_3d.view_distance=18600.
        space.region_3d.view_location=(7190,-490,1290)
        space.region_3d.view_rotation=Vector((1,.40,-.64)).to_track_quat('-Z','Y')
bpy.context.view_layer.update()
(ROOT/'Art').mkdir(exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Art'/'LostFort.blend'),compress=True)
print('FORT kit saved')
