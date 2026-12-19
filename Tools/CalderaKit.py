"""Blender 5.3. Rebuild Art/Caldera.blend and the modular Unreal kit in Saved/Caldera."""
import sys
import bpy
import bmesh
from math import sin, cos, pi, sqrt
from pathlib import Path
from random import Random

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'Saved'/'Caldera'
sys.path.insert(0,str(ROOT/'Tools'))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
scene = bpy.context.scene
scene.unit_settings.system='METRIC'
scene.unit_settings.scale_length=.01
from mathutils import Vector
import CalderaStone

textures=['Alloy','Deck','Scoria']
names=[n+s for n in textures for s in ('','_N')]+['Magma']
if any(not (OUT/('T_'+n+'.png')).exists() for n in names):
    CalderaStone.bake()
else:
    for label in names:
        tex=bpy.data.images.load(str(OUT/('T_'+label+'.png')))
        if label.endswith('_N'):
            tex.colorspace_settings.name='Non-Color'
        tex.pack()


def paint(name,rgb,kind=0):
    m=bpy.data.materials.new(name)
    m.diffuse_color=(*rgb,1)
    m['finish']=kind
    m.use_nodes=True
    nodes=m.node_tree.nodes
    bs=nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=m.diffuse_color
    bs.inputs['Metallic'].default_value=.64 if kind==0 else .19
    bs.inputs['Roughness'].default_value=.43 if kind==0 else .71
    if kind<3:
        normal=nodes.new('ShaderNodeNormalMap')
        normal.location=(-400,-230)
        for i in [0,1]:
            im=nodes.new('ShaderNodeTexImage')
            im.image=bpy.data.images['T_'+textures[kind]+('_N' if i else '')+'.png']
            im.location=(-800,-320*i)
            if i or kind!=0:
                m.node_tree.links.new(im.outputs['Color'],normal.inputs['Color'] if i else bs.inputs['Base Color'])
        m.node_tree.links.new(normal.outputs['Normal'],bs.inputs['Normal'])
    else:
        bs.inputs['Emission Color'].default_value=m.diffuse_color
        bs.inputs['Emission Strength'].default_value=2.2
    return m


alloy=paint('Nickel',(.36,.421,.49))
black=paint('Graphite',(.049,.071,.104))
dark=paint('Anodised',(.122,.179,.251))
pale=paint('Titanium',(.73,.777,.768))
yellow=paint('Ochre',(.96,.333,.028))
orange=paint('Vermilion',(.76,.079,.016))
aqua=paint('Teal',(.019,.317,.32))
deck=paint('Landing',(.89,.94,.98),1)
basalt=paint('Volcanic breccia',(.64,.62,.68),2)
rust=paint('Scorched basalt',(.481,.238,.194),2)
cyan=paint('Coolant',(.014,.58,.85),3)
amber=paint('Heat',(.99,.16,.008),3)
red=paint('Alarm',(.97,.021,.005),3)
white=paint('Task light',(.62,.85,.96),3)
glass=paint('Ionised',(.004,.118,.181),3)
# Preview the same packed heat map in Blender. In-game the Unreal materials
# animate its three channels and the particle field independently.
lava=paint('Molten rock',(.99,.16,.008),3)
nodes=lava.node_tree.nodes
links=lava.node_tree.links
source=nodes.new('ShaderNodeTexImage')
source.image=bpy.data.images['T_Magma.png']
source.location=(-1060,-130)
split=nodes.new('ShaderNodeSeparateColor')
split.location=(-720,-130)
links.new(source.outputs['Color'],split.inputs['Color'])
ramp=nodes.new('ShaderNodeValToRGB')
ramp.location=(-465,-120)
links.new(split.outputs['Red'],ramp.inputs['Fac'])
ramp.color_ramp.elements[0].color=(.025,.007,.012,1)
ramp.color_ramp.elements[1].color=(1.,.61,.045,1)
ramp.color_ramp.elements.new(.29).color=(.5,.018,.002,1)
ramp.color_ramp.elements.new(.64).color=(1.,.17,.003,1)
links.new(ramp.outputs['Color'],nodes.get('Principled BSDF').inputs['Emission Color'])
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


def shaft(a,b,r,s,mat,n=10):
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    u=axis.orthogonal().normalized()
    v=axis.cross(u)
    def loop(p,r):
        return [tuple(p+r*(u*cos(i*2*pi/n)+v*sin(i*2*pi/n))) for i in range(n)]
    solid(loop(a,r),loop(b,s),mat)

def panel(x,y,z,w,h,corner,depth,m):
    r,s=w/2,h/2
    slab(x,[(y+i,z+j) for i,j in [(-r,-s+corner),(-r+corner,-s),(r-corner,-s),(r,-s+corner),
          (r,s-corner),(r-corner,s),(-r+corner,s),(-r,s-corner)]],depth,m)


def hoop(z,r,w,h,m,n=32):
    for i in range(n):
        def loop(v):
            return [(d*cos(a),d*sin(a),v) for d,a in [(r,i*2*pi/n),(r,(i+1)*2*pi/n),
                    (r-w,(i+1)*2*pi/n),(r-w,i*2*pi/n)]]
        solid(loop(z),loop(z+h),m)


def beam(a,b,w,m):
    shaft(a,b,w,w,m,8)


def finish(label, bevel=1.4, seeds=None):
    name='SM_Rift'+label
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
        # Keep narrow light guides sharp.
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
            scale=(600 if mat['finish']==1 else 1120 if mat['finish']==2 else 440)
            uv.data[j].uv=((y if axis==0 else x)/scale,(y if axis==2 else z)/scale)
            if seeds is not None:
                uv.data[j].uv=seeds[mesh.loops[j].vertex_index//8]
            rg.data[j].uv=(r,1-g)
            bf.data[j].uv=(b,1-mat['finish']/8)
    export=mesh.copy()
    export.materials.clear()
    export.materials.append(alloy)
    temp=bpy.data.objects.new('Export',export)
    scene.collection.objects.link(temp)
    temp.select_set(True)
    bpy.context.view_layer.objects.active=temp
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')),use_selection=True,
        object_types={'MESH'},apply_unit_scale=True,axis_forward='-Y',axis_up='Z',
        bake_anim=False,mesh_smooth_type='FACE',use_mesh_modifiers=False)
    bpy.data.objects.remove(temp,do_unlink=True)
    bpy.data.meshes.remove(export)
    index=len(scene.objects)-1
    obj.location=(index%6*1940,index//6*2210,0)
    print('RIFT',label,len(mesh.polygons),flush=True)


# Bulkhead floor, recessed light channels on the underside.
block(0,0,-40,1000,1000,64,black)
block(0,0,-4,1000,1000,8,deck)
for i in (-1,1):
    block(0,482*i,-40,998,34,41,dark)
    block(482*i,0,-40,34,998,41,dark)
    block(237*i,0,-72,454,943,5,dark)
    block(457*i,0,-76,13,765,6,alloy)
    block(457*i,0,-79,6,420,2,white)
finish('Deck',0)

# Service wall, origin on the inner surface, facing -X.
block(65,0,264,114,1000,528,dark)
for z,w,h,m in [(31,49,62,black),(68,36,13,yellow),(405,31,34,black),(497,53,61,alloy)]:
    block(11,0,z,w,1000,h,m)
for i in range(4):
    y=-375+i*250
    panel(0,y,233,243,310,25,26,pale if i in (0,3) else alloy)
    panel(-15,y,244,214,220,15,7,dark)
    panel(-20,y,244,207,212,15,5,alloy if i in (0,3) else pale)
    block(-25,y,196,7,213,11,black)
    block(-25,y-48,307,5,80,11,black)
    for k in range(5):
        block(-27,y+62,229+10*k,7,47,5,dark)
    for k in range(3):
        block(-30,y-74+k*20,307,4,12,5,cyan if k else amber)
for z,r,m in [(451,16,black),(435,9,orange)]:
    beam((-16,-500,z),(-16,500,z),r,m)
for y in (-473,0,473):
    panel(-25,y,270,49,504,12,48,black)
    block(-53,y,254,12,21,304,dark)
    block(-54,y,404,13,13,89,cyan)
block(-20,0,494,16,586,14,white)
finish('Wall',1.45)

# Hatches at both ends of a pressure lock. Clear aperture is 5.6 m.
for s in (-1,1):
    block(0,s*440,264,88,320,528,dark)
    for side in (-1,1):
        panel(46*side,s*446,255,262,440,39,23,pale)
        panel(62*side,s*438,237,192,362,26,16,black)
        panel(72*side,s*438,237,166,337,20,13,alloy)
        for k in range(8):
            block(83*side,s*438,143+k*21,8,127,11,black)
        block(84*side,s*438,344,9,114,14,amber)
        for k in range(4):
            block(84*side,s*(385+k*32),89,12,19,14,cyan)
    block(0,s*290,169,167,47,338,black)
    block(0,s*274,172,171,13,317,yellow)
    block(0,s*278,173,175,8,226,white)
    slab(0,[(s*281,312),(s*281,445),(s*144,445)],156,black)
    for side in (-1,1):
        x=side*81
        beam((x,s*272,324),(x,s*178,418),8,white)
block(0,0,477,113,585,102,black)
block(0,0,455,145,388,52,dark)
block(0,0,450,148,270,11,cyan)
finish('Gate',1.6)

# Armoured glass specimen vessel. The contents are a luminous opaque insert.
for z,r,h,m,t in [(0,132,27,black,132),(27,128,26,alloy,109),(53,112,13,cyan,112),
                 (66,121,43,dark,110),(109,104,235,glass,104),(344,122,56,pale,122),
                 (400,117,11,cyan,117),(411,120,33,black,101),(444,83,78,alloy,83)]:
    post(0,0,z,r,h,m,t,24)
for i in range(16):
    a=2*pi*i/16
    x,y=106*cos(a),106*sin(a)
    if i%4==2:
        post(x,y,54,18,376,alloy,None,8)
    else:
        post(x,y,114,3,226,cyan if i%4==0 else aqua,None,6)
    post(x,y,359,17,29,dark,None,8)
for i in range(48):
    a=pi*i/12
    beam((108*cos(a),108*sin(a),122+4.4*i),(108*cos(a+pi/12),108*sin(a+pi/12),126.4+4.4*i),3,cyan)
for z in [111,327]:
    hoop(z,117,15,13,alloy)
finish('Vessel',0)

# Floor console, diagnostic map, vent bank and status LEDs.
block(0,0,64,129,344,128,black)
for y in (-112,0,112):
    panel(-65,y,68,103,114,13,19,alloy)
    panel(-78,y,64,81,52,10,9,dark)
    for i in (-1,0,1):
        block(-83,y,64+10*i,6,61,6,black)
block(-20,0,132,195,366,14,pale)
panel(32,0,218,343,164,18,37,black)
for s in (-1,1):
    y=80*s
    panel(11,y,218,151,121,10,6,glass)
    for j in range(11):
        h=34+19*sin(4*j+s)
        block(6,y-54+j*10,184+h/2,4,5,h,amber if j==6 else cyan)
    for j in range(5):
        block(7,y-42+j*18,256,5,13,5,white)
    for j in range(6):
        block(-62,y+12*j,140,21,8,4,cyan if j%3 else yellow)
for s in (-1,1):
    block(21,s*168,213,44,12,181,dark)
finish('Console',1.3)

# Cargo boxes and the structural legs of upper levels.
block(0,0,104,280,370,208,black)
for s in (-1,1):
    panel(s*136,0,105,343,164,23,31,orange)
    panel(s*155,0,105,215,119,19,14,dark)
    for i in range(4):
        block(s*164,-69+i*45,105,11,21,73,alloy)
    for y in (-151,151):
        block(s*141,y,107,48,45,208,black)
        block(s*167,y,171,7,26,19,amber)
    block(0,s*184,110,220,23,140,yellow)
for z in (12,205):
    block(0,0,z,322,391,29,alloy)
block(0,0,222,266,340,9,dark)
finish('Case',2.2)
block(0,0,264,200,200,528,dark)
for z,r,h,m in [(25,262,50,black),(60,242,24,yellow),(440,229,24,alloy),(490,266,76,black)]:
    block(0,0,z,r,r,h,m)
for i in (-1,1):
    for j in (-1,1):
        post(91*i,91*j,61,25,382,alloy,None,8)
    block(101*i,0,250,20,100,359,orange)
    block(115*i,0,310,8,18,168,white)
    block(0,108*i,292,54,25,234,pale)
    block(0,124*i,307,13,8,105,cyan)
finish('Pier',1.8)

# Gantry lips run along local Y. Uprights, cable trays and painted danger tape.
block(0,0,-37,55,1000,76,black)
for s in (-1,1):
    block(28*s,0,-28,6,997,32,yellow)
    block(32*s,0,-52,7,994,8,amber)
    for k in range(14):
        y=-492+70*k
        slab(33*s,[(y,-44),(y+32,-44),(y+51,-12),(y+19,-12)],5,black)
for i in range(14):
    y=-492+70*i
    block(0,y+29,2,55,34,2,yellow)
finish('Lip',0)

for i in range(30):
    x=1400*(i+.5)/30-700
    z=i*20
    block(x,0,z-26,47,572,90,black)
    block(x-1,0,z+13,47,568,13,alloy)
    block(x-20,0,z+19,10,551,3,deck)
    for s in (-1,1):
        block(x,269*s,z+20,47,32,8,yellow)
        if i%3==0:
            block(x-25,s*216,z+11,4,94,9,cyan)
for y in (-206,206):
    beam((-700,y,-76),(700,y,524),48,dark)
finish('Stair',.7)

# Truss braces, maintenance hatch, air intake fans.
for s in (-1,1):
    block(0,0,s*79,117,1000,34,alloy)
    block(0,0,s*60,82,1000,9,black)
    block(0,0,s*95,72,920,9,amber)
for j in range(10):
    y=-500+100*j
    z=72*(-1)**j
    beam((0,y,z),(0,y+100,-z),18,dark)
finish('Truss',1.)
block(0,0,0,24,477,441,black)
ring(-20,0,0,211,21,34,alloy,32)
ring(-38,0,0,187,6,15,amber,32)
for i in range(12):
    a=pi*i/6
    slab(-24,[(r*cos(a+b),r*sin(a+b)) for r,b in [(29,0),(170,.23),(171,.61),(40,.45)]],12,dark)
for k in range(-5,6):
    block(-49,k*31,0,14,9,2*sqrt(181**2-(k*31)**2),black)
ring(-52,0,0,51,50,24,yellow,12)
finish('Turbine',0)

# Oversized two-digit sector glyphs. Local -X is the viewing side.
for digit in (1,2,3):
    panel(0,0,0,352,236,36,23,black)
    panel(-15,0,0,333,216,31,9,dark)
    for y,segments in [(-64,'abcdef'),(64,{1:'bc',2:'abged',3:'abgcd'}[digit])]:
        for seg in segments:
            if seg in 'agd':
                block(-22,y,{'a':77,'g':0,'d':-77}[seg],6,73,11,white)
            else:
                block(-22,y+(41 if seg in 'bc' else -41),39 if seg in 'bf' else -39,6,11,66,white)
    for j in range(digit):
        block(-23,144,-72+55*j,8,12,42,(amber,cyan,red)[digit-1])
    block(-21,-145,0,7,12,169,(amber,cyan,red)[digit-1])
    finish('Mark'+str(digit),0)

# Central geothermal tap. Nested induction coils hang above the arena.
for z,r,h,t,m in [(0,67,180,167,black),(166,158,42,197,amber),(206,215,87,242,alloy),
                   (289,260,261,231,dark),(548,270,84,334,yellow),(623,331,100,331,black),
                   (722,261,627,261,amber),(1344,309,151,391,alloy),(1493,432,108,432,black),
                   (1601,395,102,395,orange),(1702,442,61,420,dark),(1762,301,238,269,alloy)]:
    post(0,0,z,r,h,m,t,32)
for i in range(16):
    a=i*2*pi/16
    def column(radius,z,r,h,m):
        post(radius*cos(a),radius*sin(a),z,r,h,m,None,8)
    column(275,759,27,576,black)
    column(245,320,22,242,amber if i%2 else alloy)
    column(375,1428,46,367,dark)
    column(408,1531,19,159,white)
    if i%2:
        column(348,624,42,817,alloy)
        column(348,732,50,98,black)
        column(348,1270,48,66,orange)
        column(379,856,11,367,cyan)
        beam((121*cos(a),121*sin(a),67),(288*cos(a),288*sin(a),425),29,alloy)
for i in range(6):
    hoop(760+99*i,328,79,35,black)
    hoop(761+99*i,336,21,13,yellow)
for z,r,m in [(40,97,amber),(276,268,amber),(453,286,alloy),(671,356,cyan),(1406,399,amber),(1689,450,amber),(1940,310,dark)]:
    hoop(z,r,49,22,m)
finish('Drill',0)

# Containment pipes along the curved shaft, flanged in three places.
for j,(z,r,m) in enumerate([(0,57,orange),(95,31,dark),(-78,18,alloy)]):
    beam((0,-500,z),(0,500,z),r,m)
    for y in (-453,0,453):
        beam((0,y-18,z),(0,y+18,z),r+12,black)
        beam((0,y-9,z),(0,y+9,z),r+14,alloy if j else yellow)
finish('Pipe',0)

# Eroded basalt stacks. Independent ribs and horizontal breaks keep the
# silhouette jagged while the scoria maps carry the fine vesicles.
rnd=Random(81)
for j in range(7):
    n=13
    y=j*349-1047
    h=rnd.uniform(3070,5630)
    root=rnd.uniform(-212,215)
    ribs=[rnd.uniform(.73,1.26) for _ in range(n)]
    prev=None
    for level in range(22):
        t=level/21
        v=len(V)
        for i in range(n):
            angle=(i+.49)*2*pi/n
            r=ribs[i]*rnd.uniform(.89,1.15)*(1-.32*t)
            V.append((root+470*r*cos(angle)+780*t*t,y+394*r*sin(angle)+130*sin(t*4+j),
                      h*t-650+rnd.uniform(-98,98)))
        if prev is None:
            polygon(list(range(v,v+n)),rust)
        else:
            for i in range(n):
                e=(i+1)%n
                polygon([prev+i,prev+e,v+e,v+i],rust if level<7 or rnd.random()<.14 else basalt)
        prev=v
    polygon(list(range(v,v+n)),basalt)
finish('Crag',0)

# Thin falling streams are separate from the surrounding rock and floor.
for i in range(4):
    x,y=rnd.uniform(-21,20),i*87-136
    w=rnd.uniform(10,45)
    prev=None
    for j in range(21):
        v=len(V)
        h=3500*j/20
        a=x+28*sin(j*.46)+rnd.uniform(-6,6)+1320*max(0,(j-16)/4)**2
        b=y+14*cos(j*.8)+rnd.uniform(-6,6)
        V.extend([(a,b-w,h),(a-10,b,h),(a,b+w,h)])
        if prev is not None:
            for k in (0,1):
                polygon([prev+k,prev+k+1,v+k+1,v+k],lava)
        prev=v
finish('Cascade',0)
block(0,0,-20,1000,1000,40,lava)
finish('Lake',0)

# Water-cooled lining behind the fractured rock at the waterline.
block(136,0,-336,184,1000,540,basalt)
for i in range(10):
    y=-450+100*i
    h=rnd.uniform(120,356)
    post(55,y,-590,rnd.uniform(56,106),h,rust,rnd.uniform(37,76),7)
    if i%2==0:
        post(45,y,-509,63,101,basalt,37,8)
block(42,0,-175,51,1000,218,black)
for y in (-375,-125,125,375):
    panel(14,y,-165,238,188,23,22,dark)
    for j in range(4):
        block(-1,y,-116-29*j,14,174,11,black)
    block(-13,y,-141,8,161,4,amber)
    block(-9,y+104,-174,48,38,227,alloy)
beam((6,-500,-259),(6,500,-259),27,orange)
finish('Liner',0)

# One draw per emitter. Keep the four-sided particles in the same mesh so the
# vertex shader can lift them without a per-particle game thread update.
seeds=[]
for i in range(194):
    phase,speed=rnd.random(),rnd.random()
    seeds.append((phase,1-speed))
    post(rnd.uniform(-1990,1990),rnd.uniform(-873,873),phase*740,
         rnd.uniform(1.7,4.8),rnd.uniform(5,15),amber,1.5,4)
finish('Embers',0,seeds)

for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type=='VIEW_3D':
            view=area.spaces.active
            view.clip_start=1.
            view.clip_end=90000.
            view.shading.color_type='MATERIAL'
            view.shading.show_cavity=True
            view.region_3d.view_distance=14800.
            view.region_3d.view_location=(4860,3000,1150)
            view.region_3d.view_rotation=Vector((1,.52,-.72)).to_track_quat('-Z','Y')
(ROOT/'Art').mkdir(exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Art'/'Caldera.blend'),compress=True)
print('RIFT saved',len(scene.objects),'modules')
