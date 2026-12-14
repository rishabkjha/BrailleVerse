import cadquery as cq, os, sys, json
OUT=sys.argv[1]; UP=len(sys.argv)>2 and sys.argv[2]=='up'; os.makedirs(OUT+"/parts",exist_ok=True)
def cyl(d,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(d/2).extrude(h)
def ring(do,di,h,z0=0): return cq.Workplane("XY").workplane(offset=z0).circle(do/2).circle(di/2).extrude(h)

# ---------- actuator parts, local frame: axis Z, +Z = towards the pin (dot-up direction)
A=dict(coil_od=2.8, tube_od=2.2, tube_id=2.1, mag_d=2.0, mag_t=1.0, spacer_t=0.8,
       rear_washer_t=0.3, rear_shim_t=0.8, front_shim_t=0.5, front_washer_t=0.3,
       hole_d=1.4, rod_d=1.3, stroke=0.7, coil_len=2.0)
z_rw=0; z_rs=0.3; z_core=z_rs+A['rear_shim_t']             # 1.1
z_core_front=z_core+2*A['mag_t']+A['spacer_t']               # 3.9
z_fs=z_core_front+A['stroke']                                # 4.6
z_fw=z_fs+A['front_shim_t']                                  # 5.1
L_act=z_fw+A['front_washer_t']                               # 5.4
spacer_mid=(z_core+A['mag_t']+A['spacer_t']/2+A['stroke']/2) # 2.85
z_coil=spacer_mid-A['coil_len']/2                            # 1.85
P={}
P['rear_washer']=(cyl(A['coil_od'],A['rear_washer_t'],z_rw),"Soft iron (DT4 / 1010 steel), 2.8 dia x 0.3, rear latch for the down state","gray")
P['rear_shim']=(cyl(A['tube_id']-0.02,A['rear_shim_t'],z_rs),"Non-magnetic shim stack (Kapton/PTFE), sets the weak down-state latch","yellow")
P['guide_tube']=(ring(A['tube_od'],A['tube_id'],z_fw-z_rs,z_rs),"Polyimide tube 2.2 OD x 0.05 wall; core slides inside","orange")
P['rear_sleeve']=(ring(A['coil_od'],A['tube_od'],z_coil-z_rs,z_rs),"Non-magnetic sleeve/bobbin flange (PEEK or brass)","lightgray")
P['coil']=(ring(A['coil_od'],A['tube_od'],A['coil_len'],z_coil),"Coil: 108 turns 42 AWG (4 layers x 27), ~5 ohm, epoxy-potted","copper")
P['front_sleeve']=(ring(A['coil_od'],A['tube_od'],z_fw-(z_coil+A['coil_len']),z_coil+A['coil_len']),"Non-magnetic sleeve/bobbin flange (PEEK or brass)","lightgray")
P['magnet_rear']=(cyl(A['mag_d'],A['mag_t'],z_core),"N52 NdFeB disc 2.0 dia x 1.0, axially magnetised, N face toward spacer","red")
P['iron_spacer']=(cyl(A['mag_d'],A['spacer_t'],z_core+A['mag_t']),"Soft iron flux concentrator 2.0 dia x 0.8","gray")
P['magnet_front']=(cyl(A['mag_d'],A['mag_t'],z_core+A['mag_t']+A['spacer_t']),"N52 NdFeB disc 2.0 dia x 1.0, N face toward spacer (bucking)","blue")
P['front_shim']=(ring(A['tube_id']-0.02,A['hole_d'],A['front_shim_t'],z_fs),"Non-magnetic shim stack 0.5 (tune hold force here)","yellow")
P['front_washer']=(ring(A['coil_od'],A['hole_d'],A['front_washer_t'],z_fw),"Soft iron washer 2.8 OD / 1.4 hole x 0.3, up-state latch","gray")
CORE=['magnet_rear','iron_spacer','magnet_front']
colors={"gray":(0.55,0.55,0.6),"yellow":(0.95,0.85,0.2),"orange":(0.95,0.55,0.1),"lightgray":(0.85,0.85,0.85),"copper":(0.8,0.45,0.2),"red":(0.85,0.15,0.15),"blue":(0.15,0.3,0.85),"white":(0.95,0.95,0.95),"green":(0.3,0.7,0.35),"tan":(0.85,0.75,0.6)}
def C(n): return cq.Color(*colors[n])

for name,(wp,desc,col) in P.items():
    cq.exporters.export(wp,f"{OUT}/parts/{name}.step")

def actuator_asm(core_shift=0.0, stub=True):
    a=cq.Assembly(name="actuator")
    for name,(wp,desc,col) in P.items():
        loc=cq.Location((0,0,core_shift)) if name in CORE else cq.Location()
        a.add(wp,name=name,color=C(col),loc=loc)
    if stub:
        a.add(cyl(A['rod_d'],3.0,z_core_front),name="pushrod_stub",color=C("white"),loc=cq.Location((0,0,core_shift)))
    return a
actuator_asm().save(f"{OUT}/actuator_assembly.step")

# ---------- 2x4 cell. Global: X along the braille line, Y up the page (row 1 at y=0, row 4 at y=-7.5), Z up; top surface z=0.
pitch=2.5; cell=6.4; top_t=2.5; layer=3.3; zoff_right=layer/2
pin_d=1.3; hole=1.4; collar_d=1.8; collar_t=0.3
cols={0:dict(px=0.0, ax=-0.25, z0=-5.0), 1:dict(px=2.5, ax=2.75, z0=-5.0-zoff_right)}
rows=[0.0,-2.5,-5.0,-7.5]
y_front=2.0        # actuator front face (washers) at y=2.0, actuator extends to +y
xmin,xmax=1.25-cell/2,1.25+cell/2
ytop_min=-9.9; ybody_max=y_front+L_act+0.5
z_base=-18.7
cellA=cq.Assembly(name="braille_cell_2x4")
# top plate
tp=cq.Workplane("XY").box(xmax-xmin,ybody_max-ytop_min,top_t,centered=False).translate((xmin,ytop_min,-top_t))
for c in cols.values():
    for y in rows: tp=tp.cut(cyl(hole,top_t+1,-top_t-0.5).translate((c['px'],y,0)))
cq.exporters.export(tp,f"{OUT}/parts/top_plate.step")
cellA.add(tp,name="top_plate",color=C("tan"))
# body: actuator cradle + slider tracks + front wall + base
cr_y0=y_front-0.1
body=cq.Workplane("XY").box(xmax-xmin,ybody_max-cr_y0,(-top_t)-z_base,centered=False).translate((xmin,cr_y0,z_base))
acts=[]
for ci,c in cols.items():
    for k,y in enumerate(rows):
        za=c['z0']-k*layer
        acts.append((ci,k,c,y,za))
        bore=cq.Workplane("XZ").workplane(offset=-cr_y0).center(c['ax'],za).circle(2.9/2).extrude(-(L_act+0.1))  # from y=cr_y0 toward +y
        body=body.cut(bore)
        lead=cq.Workplane("XZ").workplane(offset=-(cr_y0)).center(c['ax'],za).circle(0.4).extrude(-(ybody_max-cr_y0+1))
        body=body.cut(lead)
        # slider track (cantilever) under the wedge path
        wx0=min(c['px'],c['ax'])-0.8; wx1=max(c['px'],c['ax'])+0.8
        ty0=y-1.7
        track=cq.Workplane("XY").box(wx1-wx0,cr_y0-ty0,0.5,centered=False).translate((wx0,ty0,za-0.65-0.5))
        body=body.union(track)
front=cq.Workplane("XY").box(xmax-xmin,0.5,(-top_t)-z_base,centered=False).translate((xmin,ytop_min,z_base))
base=cq.Workplane("XY").box(xmax-xmin,cr_y0-ytop_min,0.5,centered=False).translate((xmin,ytop_min,z_base))
body=body.union(front).union(base)
cq.exporters.export(body,f"{OUT}/parts/cell_body.step")
cellA.add(body,name="cell_body",color=C("tan"))

def slider(c,y,za,k):
    """pushrod + 45-degree wedge for one row. Built in the DOWN state."""
    wx0=min(c['px'],c['ax'])-0.8; wx1=max(c['px'],c['ax'])+0.8
    zb=za-0.65; zl=za+0.2; zh=za+0.9
    yl0=y-0.9; yr0=y+0.28; yr1=y+0.98; yh1=y+1.58   # ramp starts 0.28 past pin axis so the round pin tip is tangent in the down state
    prof=(cq.Workplane("YZ").polyline([(yl0,zb),(yh1,zb),(yh1,zh),(yr1,zh),(yr0,zl),(yl0,zl)]).close().extrude(wx1-wx0).translate((wx0,0,0)))
    core_front_y=y_front+(L_act-z_core_front)
    rod=cq.Workplane("XZ").workplane(offset=-yh1+0.2).center(c['ax'],za).circle(A['rod_d']/2).extrude(-(core_front_y-yh1+0.2))
    return prof.union(rod)
def pin(c,y,za):
    zl=za+0.2; r=pin_d/2
    L=-zl
    p=cq.Workplane("XY").workplane(offset=zl+r).circle(r).extrude(L-2*r).faces(">Z").edges().fillet(0.3)
    p=p.union(cq.Workplane("XY").sphere(r).translate((0,0,zl+r)))
    p=p.union(cyl(collar_d,collar_t,-top_t-0.05-A['stroke']-collar_t))
    return p.translate((c['px'],y,0)), L

info=[]
for ci,k,c,y,za in acts:
    tag=f"c{ci+1}r{k+1}"
    dot=[1,2,3,7,4,5,6,8][ci*4+k]
    # actuator: local +Z -> global -Y ; local z=L_act at y=y_front
    a=actuator_asm(core_shift=A['stroke'] if UP else 0.0, stub=False)
    loc=cq.Location((c['ax'],y_front+L_act,za),(1,0,0),90)
    cellA.add(a,name=f"actuator_dot{dot}",loc=loc)
    s=slider(c,y,za,k); cq.exporters.export(s,f"{OUT}/parts/slider_dot{dot}.step")
    cellA.add(s,name=f"slider_dot{dot}",color=C("white"),loc=cq.Location((0,-A["stroke"] if UP else 0,0)))
    pp,L=pin(c,y,za); cq.exporters.export(pp,f"{OUT}/parts/pin_dot{dot}.step")
    cellA.add(pp,name=f"pin_dot{dot}",color=C("green"),loc=cq.Location((0,0,0.69 if UP else 0)))
    info.append(dict(dot=dot,column=ci+1,row=k+1,actuator_axis_z=round(za,2),pin_length=round(L,2)))
cellA.save(f"{OUT}/braille_cell_assembly{'_all_dots_up' if UP else ''}.step")
json.dump(dict(actuator_length=L_act,info=info),open(f"{OUT}/geom.json","w"),indent=1)
print(L_act, info)
