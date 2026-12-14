# BrailleVerse v4 (2S battery): vertical 2-phase tubular moving-magnet linear motor, one directly under each braille dot.
import cadquery as cq, os, sys, json
OUT=sys.argv[1]; UP=len(sys.argv)>2 and sys.argv[2]=='up'
os.makedirs(OUT+"/parts",exist_ok=True)
def cyl(d,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(d/2).extrude(h)
def ring(do,di,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(do/2).circle(di/2).extrude(h)
col={"iron":(0.55,0.55,0.6),"shim":(0.95,0.85,0.2),"tube":(0.95,0.55,0.1),"house":(0.85,0.85,0.85),"A":(0.85,0.35,0.2),"Am":(0.6,0.2,0.1),
     "B":(0.25,0.45,0.85),"Bm":(0.12,0.25,0.55),"magN":(0.85,0.15,0.15),"magS":(0.15,0.3,0.85),"pin":(0.3,0.7,0.35),"frame":(0.85,0.75,0.6)}
C=lambda n: cq.Color(*col[n])
# ---- dimensions (mm), from 'Linear motor' row L1
Rm=0.75; tm=0.5; tfe=1.2; npole=7; stroke=0.7
tube_id=1.6; tube_od=1.7; coil_od=2.3; house_od=2.4
w=(tm+tfe)/2; ncoil=16
bw_t=0.3; bshim=0.3; tshim=0.15; tw_t=0.3; hole=0.9; stem=0.8; head=1.3
z_mov0=bw_t+bshim                                   # mover bottom, dot down
Lmov=npole*(tm+tfe)+tm
z_ts=z_mov0+Lmov+stroke                             # top shim bottom
z_tw=z_ts+tshim; L_act=z_tw+tw_t                    # actuator top
mid=z_mov0+Lmov/2+stroke/2; z_coil0=mid-ncoil*w/2
shift=stroke if UP else 0.0
parts={}
def add(name,wp,c,desc): parts[name]=(wp,c,desc)
add("bottom_washer",cyl(tube_id-0.02,bw_t,0),"iron","Soft iron disc 1.58 x 0.3 inside the tube, down-state latch")
add("bottom_shim",cyl(tube_id-0.02,bshim,bw_t),"shim","Kapton shim 0.3 (weak down latch)")
add("guide_tube",ring(tube_od,tube_id,L_act,0),"tube","Guide tube 1.7 OD / 1.6 ID (polyimide, or Kapton-lined bore)")
add("top_shim",ring(tube_id-0.02,hole,tshim,z_ts),"shim","Kapton shim 0.15 (sets ~20 g hold)")
add("top_washer",ring(tube_id-0.02,hole,tw_t,z_tw),"iron","Soft iron washer 1.58 OD / 0.9 hole x 0.3 inside the tube, up-state latch")
add("housing",ring(house_od,coil_od,L_act,0),"house","0.05 mm Kapton wrap / potting skin")
coils=[]
for k in range(ncoil):
    ph="A" if k%2==0 else "B"; sign="+" if (k//2)%2==0 else "-"
    coils.append((k,ph,sign))
    add(f"coil_{k+1:02d}_{ph}{'p' if sign=='+' else 'm'}",ring(coil_od,tube_od,w*0.98,z_coil0+k*w+0.005*w*2/2),ph if sign=='+' else ph+"m",
        f"Coil {k+1}: phase {ph}, wound {'forward' if sign=='+' else 'reverse'}")
mover=[]
z=z_mov0
for i in range(npole+1):
    pol="magN" if i%2==0 else "magS"   # magnet i points N up if even; neighbours face like poles
    mover.append((f"magnet_{i+1:02d}",cyl(2*Rm,tm,z),pol,f"N52 1.5 x 0.5, {'N up' if i%2==0 else 'N down'}")); z+=tm
    if i<npole: mover.append((f"iron_pole_{i+1}",cyl(2*Rm,tfe,z),"iron","Soft iron (EN1A) pole 1.5 x 1.2")); z+=tfe
z_top_mov=z
head_z0=L_act+0.05; plate_z0=L_act+0.1; plate_t=2.5; surf=plate_z0+plate_t
pin=cyl(stem,head_z0-z_top_mov,z_top_mov).union(cyl(head,surf-head_z0,head_z0).faces(">Z").edges().fillet(0.3))
mover.append(("pin",pin,"pin","Pin: 0.8 stem, 1.3 head, glued into the top iron pole"))
for n,wp,c,dsc in mover: parts[n]=(wp,c,dsc)
MOVER=[m[0] for m in mover]
# export one of each part
done=set()
for n,(wp,c,d) in parts.items():
    key=n.split('_')[0] if n.startswith(('coil','magnet','iron')) else n
    if key in done: continue
    done.add(key); cq.exporters.export(wp,f"{OUT}/parts/{key if key!='iron' else 'iron_pole'}.step")
def actuator():
    a=cq.Assembly(name="linear_actuator")
    for n,(wp,c,d) in parts.items():
        a.add(wp,name=n,color=C(c),loc=cq.Location((0,0,shift)) if n in MOVER else cq.Location())
    return a
if not UP: actuator().save(f"{OUT}/actuator_assembly.step")
# ---- cell
pitch=2.5; cellp=6.0
X=[0.0,2.5]; Y=[0.0,-2.5,-5.0,-7.5]
dotmap={(0,0):1,(0,1):2,(0,2):3,(0,3):7,(1,0):4,(1,1):5,(1,2):6,(1,3):8}
x0,x1=1.25-cellp/2,1.25+cellp/2; y0,y1=-7.5-1.7,1.7
cell=cq.Assembly(name="braille_cell")
for ci,x in enumerate(X):
    for ri,y in enumerate(Y):
        cell.add(actuator(),name=f"actuator_dot{dotmap[(ci,ri)]}",loc=cq.Location((x,y,0)))
tp=cq.Workplane("XY").box(x1-x0,y1-y0,plate_t,centered=False).translate((x0,y0,plate_z0))
for x in X:
    for y in Y: tp=tp.cut(cyl(1.4,plate_t+1,plate_z0-0.5).translate((x,y,0)))
frame=cq.Workplane("XY").box(x1-x0,y1-y0,1.0,centered=False).translate((x0,y0,-1.0))
wall=0.4
for (ax0,ax1,ay0,ay1) in [(x0,x0+wall,y0,y1),(x1-wall,x1,y0,y1),(x0,x1,y0,y0+wall),(x0,x1,y1-wall,y1)]:
    frame=frame.union(cq.Workplane("XY").box(ax1-ax0,ay1-ay0,plate_z0,centered=False).translate((ax0,ay0,0)))
for x in X:
    for y in Y:
        for dx,dy in [(-0.6,-0.6),(0.6,-0.6),(-0.6,0.6),(0.6,0.6)]:
            frame=frame.cut(cyl(0.3,1.2,-1.1).translate((x+dx,y+dy,0)))   # 4 lead holes per actuator (A+, A-, B+, B-)
cell.add(tp,name="top_plate",color=C("frame")); cell.add(frame,name="cell_frame",color=C("frame"))
if not UP:
    cq.exporters.export(tp,f"{OUT}/parts/top_plate.step"); cq.exporters.export(frame,f"{OUT}/parts/cell_frame.step")
cell.save(f"{OUT}/braille_cell_assembly{'_all_dots_up' if UP else ''}.step")
json.dump(dict(L_act=L_act,Lmov=Lmov,z_coil0=z_coil0,w=w,surface=surf,head_z0=head_z0,coils=coils),open(f"{OUT}/geom.json","w"),indent=1)
print("actuator length",round(L_act,2),"surface z",round(surf,2),"coil start",round(z_coil0,3),"mover top",round(z_top_mov,2))
# ---- 10-cell line (one frame per cell, 6.0 mm cell pitch)
if not UP:
    line=cq.Assembly(name="braille_line_10_cells")
    for i in range(10):
        line.add(cell,name=f"cell_{i+1:02d}",loc=cq.Location((i*cellp,0,0)))
    line.save(f"{OUT}/braille_line_10_cells.step")
