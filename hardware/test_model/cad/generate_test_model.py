# BrailleVerse test model: one actuator at ~6.7x scale, built from hardware-store parts + 3 printed parts.
import cadquery as cq, os, sys, json
OUT=sys.argv[1] if len(sys.argv)>1 else 'out'; UP=len(sys.argv)>2 and sys.argv[2]=='up'
os.makedirs(OUT+"/print",exist_ok=True); os.makedirs(OUT+"/parts",exist_ok=True)
def cyl(d,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(d/2).extrude(h)
def ring(do,di,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(do/2).circle(di/2).extrude(h)
# ---- dimensions (mm)
mag_d=10; mag_h=3; mag_hole=3        # ring magnet 10 x 3, 3 mm hole (N35 or N52)
pole_d=9; pole_h=0.8; pole_n=4       # DIN 9021 M3 steel washers, 4 stacked per pole = 3.2 mm
nmag=4; npole=3; nut_h=2.4; nut_af=5.5 # M3 nylon nuts at both ends
tau=mag_h+pole_n*pole_h; w=tau/2; ncoil=8; rib=0.6
bore=10.6; tube_od=12.0; rib_od=22.0; floor_t=1.5
lw_d=10; lw_t=1.0; lw_hole=5.3      # latch washers: M5 DIN 125 (10 OD, 5.3 hole, 1.0)
sp_b=5.0; sp_t=5.0; stroke=2.5; cap_t=2.0; cap_hole=4.0
L_mov=nmag*mag_h+npole*pole_h*pole_n+2*nut_h
z_lwb=floor_t; z_spb=z_lwb+lw_t; z_mov=z_spb+sp_b
z_spt=z_mov+L_mov+stroke; z_lwt=z_spt+sp_t; z_top=z_lwt+lw_t
stack0=z_mov+nut_h; Lstack=nmag*mag_h+npole*pole_n*pole_h
zc0=stack0+Lstack/2+stroke/2-ncoil*w/2
shift=stroke if UP else 0.0
parts={}; prints={}
def add(n,wp,c,desc,printed=False):
    parts[n]=(wp,c,desc)
    if printed: prints[n]=wp
# printed bobbin: tube + 9 ribs + floor + square foot with 4 x M3 holes
bob=ring(tube_od,bore,z_top-floor_t,floor_t).union(cyl(tube_od,floor_t,0))
for k in range(ncoil+1):
    bob=bob.union(ring(rib_od,tube_od-0.2,rib,zc0+k*w-rib/2))
foot=cq.Workplane("XY").rect(32,32).extrude(floor_t).faces(">Z").workplane().pushPoints([(-12,-12),(12,-12),(-12,12),(12,12)]).hole(3.2)
bob=bob.union(foot)
# wire slot through the ribs for crossovers and leads
bob=bob.cut(cq.Workplane("XY").center(0,(rib_od+tube_od)/4+0.5).rect(1.6,(rib_od-tube_od)/2).extrude(z_top).translate((0,0,0)).intersect(cq.Workplane("XY").workplane(offset=zc0-1).circle(rib_od/2+1).circle(tube_od/2).extrude(ncoil*w+2)))
add("bobbin",bob,(0.95,0.95,0.95),"Printed bobbin (PETG/PLA, 0.2 layers): 10.6 bore, 8 coil slots 2.5 wide",True)
add("bottom_latch_washer",ring(lw_d,lw_hole,lw_t,z_lwb),(0.5,0.5,0.55),"M5 steel washer DIN 125 (10 x 5.3 x 1.0), down latch")
add("bottom_spacer",ring(10.3,4.0,sp_b,z_spb),(0.95,0.8,0.2),"Printed spacer, 5 mm (sets the down latch; swap for thinner ones to tune)",True)
add("top_spacer",ring(10.3,4.0,sp_t,z_spt),(0.95,0.8,0.2),"Printed spacer, 5 mm (sets the up latch; swap for thinner ones to tune)",True)
add("top_latch_washer",ring(lw_d,lw_hole,lw_t,z_lwt),(0.5,0.5,0.55),"M5 steel washer DIN 125, up latch")
cap=cyl(rib_od,cap_t,z_top).cut(cyl(cap_hole,cap_t,z_top))
add("top_cap",cap,(0.85,0.85,0.85),"Printed cap, tape or glue on",True)
# mover
z=z_mov+shift
mov=[]
mov.append(("nut_bottom",ring(nut_af,3,nut_h,z),(1,1,0.9),"M3 nylon nut")); z+=nut_h
for i in range(nmag):
    mov.append((f"magnet_{i+1}",ring(mag_d,mag_hole,mag_h,z),(0.85,0.15,0.15) if i%2==0 else (0.15,0.3,0.85),"Ring magnet 10 x 3, 3 hole, alternately flipped (N-N, S-S)")); z+=mag_h
    if i<npole:
        mov.append((f"pole_{i+1}",ring(pole_d,3.2,pole_n*pole_h,z),(0.5,0.5,0.55),"4 x M3 DIN 9021 steel washers (9 x 3.2 x 0.8)")); z+=pole_n*pole_h
mov.append(("nut_top",ring(nut_af,3,nut_h,z),(1,1,0.9),"M3 nylon nut")); z+=nut_h
rod_top=z_top+cap_t+6
mov.append(("rod",cyl(3,rod_top-(z_mov)+0,z_mov+shift),(0.85,0.65,0.2),"M3 brass threaded rod (the 'pin'), 6 mm above the cap when down"))
for n,wp,c,d in mov: parts[n]=(wp,c,d)
coils=[]
for k in range(ncoil):
    ph=['A','B','A','B'][k%4]; sg='+' if k%4<2 else '-'
    coils.append((k,ph,sg))
    col={'A+':(0.85,0.35,0.2),'A-':(0.6,0.2,0.1),'B+':(0.25,0.45,0.85),'B-':(0.12,0.25,0.55)}[ph+sg]
    add(f"coil_{k+1}_{ph}{'p' if sg=='+' else 'm'}",ring(rib_od-0.4,tube_od,w-rib,zc0+k*w+rib/2),col,f"Coil {k+1}: phase {ph}, {'forward' if sg=='+' else 'reverse'}")
asm=cq.Assembly(name="test_actuator")
for n,(wp,c,d) in parts.items(): asm.add(wp,name=n,color=cq.Color(*c))
asm.save(f"{OUT}/test_actuator{'_up' if UP else ''}.step")
if not UP:
    for n,wp in prints.items():
        cq.exporters.export(wp,f"{OUT}/print/{n}.stl"); cq.exporters.export(wp,f"{OUT}/print/{n}.step")
    # extra spacer set
    for t in (0.5,1.0,2.0,3.0,4.0):
        cq.exporters.export(ring(10.3,4.0,t),f"{OUT}/print/spacer_{t}mm.stl")
    json.dump(dict(tau=tau,w=w,zc0=zc0,z_mov=z_mov,L_mov=L_mov,z_top=z_top,stack0=stack0,z_spt=z_spt,z_lwt=z_lwt,rod_top=rod_top,coils=coils),open(f"{OUT}/geom.json","w"),indent=1)
print("height",z_top+cap_t,"bore len",z_top-floor_t,"coil zone",zc0,zc0+ncoil*w,"mover",z_mov,z_mov+L_mov)
