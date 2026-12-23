"""Waveshare ESP32-S3-Touch-AMOLED-1.43-B (metal case) reference model. Units mm.
Axes: Z=0 is the case rear face, +Z towards the screen, USB-C on -X, buttons on +Y, microSD on -Y.
Usage: python case.py <official bare-board STEP> <output dir>"""
import cadquery as cq, math, sys
from cadquery import Workplane as W, Plane, Vector
src,out=sys.argv[1:3]
R,H,TOP=24.0,11.6,12.3
R_IN=22.0; PLATE=2.1; Z_BOARD=11.2      # Z_BOARD: official board Z=0 in case coordinates
SCREWS=[(x,y) for x in(-11.55,11.55) for y in(-15.75,15.75)]
HDR_Y=16.25
def radial(deg,z,r=0):
    a=math.radians(deg); d=Vector(math.cos(a),math.sin(a),0)
    return Plane(origin=(d.x*r,d.y*r,z),xDir=(-d.y,d.x,0),normal=d)
def cyl(r,z0,z1): return W('XY',origin=(0,0,z0)).circle(r).extrude(z1-z0)
def port(deg,z,w,h,c): return W(radial(deg,z,20)).rect(w,h).extrude(6).edges('|(%f,%f,0)'%(math.cos(math.radians(deg)),math.sin(math.radians(deg)))).fillet(c)
PORTS=[(180,4.43,9.55,3.77,1.6),(180-36.8,4.55,7.76,3.77,.55),(180+36.8,4.55,7.76,3.77,.55),(270,8.77,13.0,1.97,.98)]
outer=cyl(R,0,H).faces('|Z').edges().chamfer(.3)
body=outer.cut(cyl(23.0,0,PLATE)).cut(cyl(R_IN,PLATE,7.2)).cut(cyl(22.85,7.2,11.2)).cut(cyl(23.15,11.2,H))
for p in PORTS: body=body.cut(port(*p))
def on_mouth(e):
    b=e.BoundingBox()
    return b.xlen<16 and b.ylen<16 and all(abs(math.hypot(*e.positionAt(t).toTuple()[:2])-R)<1e-3 for t in(0,.3,.7,1))
mouth=[e for e in body.edges().vals() if on_mouth(e)]
print('mouth edges',len(mouth))
body=body.newObject(mouth).chamfer(.5)
for s in(-1,1):
    body=body.cut(W(radial(180+s*20.5,5.85,20)).circle(.5).extrude(6))       # LED holes
    body=body.cut(W(radial(90+s*23.5,4.99,20)).circle(1.85).extrude(6))      # button holes
buttons=[W(radial(90+s*23.5,4.99,21.7)).circle(1.75).extrude(2.8).faces('>(%f,%f,0)'%(math.cos(math.radians(90+s*23.5)),math.sin(math.radians(90+s*23.5)))).edges().chamfer(.2) for s in(-1,1)]
plate=cyl(22.85,0,PLATE)
plate=plate.cut(W('XY').pushPoints([(0,HDR_Y),(0,-HDR_Y)]).rect(9.58,3.5).extrude(PLATE))
plate=plate.cut(W('XY').pushPoints(SCREWS).circle(1.1).extrude(PLATE)).cut(W('XY').pushPoints(SCREWS).circle(2.0).extrude(1.5))
for x,y in SCREWS: plate=plate.cut(W(obj=cq.Solid.makeCone(2.5,2.0,.5,Vector(x,y,0),Vector(0,0,1))))
def screw(x,y):
    s=W('XY',origin=(x,y,.3)).circle(1.8).extrude(1.2).union(W('XY',origin=(x,y,1.5)).circle(1.0).extrude(3.5))
    return s.cut(W('XY',origin=(x,y,.3)).rect(2.2,.6).extrude(.8)).cut(W('XY',origin=(x,y,.3)).rect(.6,2.2).extrude(.8))
label=W('XY',origin=(0,0,-.05)).rect(28,26).extrude(.05)
S=[s for v in cq.importers.importStep(src).vals() for s in v.Solids()]
pick=lambda i:W(obj=S[i].translate(Vector(0,0,Z_BOARD)))
glass=pick(0); disc=cyl(36.75/2,TOP-.05,TOP); glass=glass.cut(disc)
def C(h): return cq.Color(*[int(h[i:i+2],16)/255 for i in(0,2,4)])
A=cq.Assembly(name='ESP32-S3-Touch-AMOLED-1.43-B')
for n,p,c in [('case_body',body,'3a3b3e'),('rear_plate',plate,'2b2c2f'),('cover_glass',glass,'0c0c10'),('display_view_area',disc,'1c3a5a'),('label',label,'e8e8e8'),
  ('button_RST',buttons[0],'6a6c70'),('button_BOOT',buttons[1],'6a6c70'),
  *[(f'screw_{i+1}',screw(*p),'909296') for i,p in enumerate(SCREWS)],
  ('usb_c',pick(277),'b8bac0'),('sh1.0_socket_UART',pick(278),'e6dcc0'),('sh1.0_socket_I2C',pick(279),'e6dcc0'),
  ('microsd_socket',pick(280),'b8bac0'),('header_2x7_GPIO_5V_BAT_side',pick(282),'18181a'),('header_2x7_3V3_UART_I2C_side',pick(283),'18181a')]:
    assert p.val().isValid(),n; A.add(p,name=n,color=C(c))
A.export(out+'/waveshare-1.43-B-case.step')
env=outer.union(cyl(23,11.2,TOP).intersect(W(obj=S[0].translate(Vector(0,0,Z_BOARD))).union(cyl(22,11.2,11.3))))
for b in buttons: env=env.union(b)
env=env.union(label); print('env solids',env.solids().size(),env.val().isValid())
cq.exporters.export(env,out+'/waveshare-1.43-B-envelope.step')
cq.exporters.export(env,out+'/waveshare-1.43-B-envelope.stl',tolerance=.01,angularTolerance=.1)
b=A.toCompound().BoundingBox(); print('bbox',[round(v,3) for v in(b.xmin,b.xmax,b.ymin,b.ymax,b.zmin,b.zmax)])
if len(sys.argv)>3:
    for i,s in enumerate(S):   # clash check: every official board part vs. case metal
        q=s.translate(Vector(0,0,Z_BOARD))
        for n,m in(('body',body),('plate',plate)):
            v=q.intersect(m.val()).Volume() if q.BoundingBox().DiagonalLength>2 else 0
            if v>.001: print('CLASH',i,n,round(v,3))
