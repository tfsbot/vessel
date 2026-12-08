# Blender scene: a Vessel panel in a Eurorack case with generic modules and patch cables.
# Run: blender -b -P scene.py -- CONFIG OUT.jpg [SAMPLES] [SHOT]
#   CONFIG = portrait | landscape | orig7
#   SHOT   = hero (close, shallow focus) | wide (whole case)
import bpy, bmesh, math, os, random, sys
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
CONFIG = argv[0] if len(argv) > 0 else "landscape"
OUT = argv[1] if len(argv) > 1 else os.path.join(os.path.dirname(__file__), "out.png")
SAMPLES = int(argv[2]) if len(argv) > 2 else 128
SHOT = argv[3] if len(argv) > 3 else "hero"

HERE = os.path.dirname(os.path.abspath(__file__))
STL = os.path.join(HERE, "..", "..", "stl")

MM = 0.001
HP = 5.08
PANEL_H = 128.5
ROW_PITCH = 133.35
CASE_HP = 104
CASE_W = CASE_HP * HP

rng = random.Random({"portrait": 7, "landscape": 11, "orig7": 23}.get(CONFIG, 1))

# ------------------------------------------------------------------ reset
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.length_unit = "MILLIMETERS"

def link(obj, coll=None):
    (coll or scene.collection).objects.link(obj)
    return obj

# ------------------------------------------------------------------ materials
_mats = {}
def principled(name, color=(0.5, 0.5, 0.5), metallic=0.0, rough=0.5, aniso=0.0, coat=0.0,
               emission=None, strength=0.0, spec=0.5, alpha=1.0):
    if name in _mats:
        return _mats[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    def s(key, val):
        if key in b.inputs:
            b.inputs[key].default_value = val
    s("Base Color", (*color, 1.0))
    s("Metallic", metallic)
    s("Roughness", rough)
    s("Anisotropic", aniso)
    s("Coat Weight", coat)
    s("Specular IOR Level", spec)
    if emission is not None:
        s("Emission Color", (*emission, 1.0))
        s("Emission Strength", strength)
    _mats[name] = m
    return m

def image_screen_material(name, path, strength):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes.get("Principled BSDF")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(path)
    tex.interpolation = "Smart"
    b.inputs["Base Color"].default_value = (0.0, 0.0, 0.0, 1)
    b.inputs["Roughness"].default_value = 0.03
    b.inputs["Coat Weight"].default_value = 1.0
    b.inputs["Coat Roughness"].default_value = 0.02
    nt.links.new(tex.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = strength
    return m

def noisy_material(name, c1, c2, rough, scale, metallic=0.0, bump=0.0, stretch=None):
    """Procedural wood/plaster: two colours mixed by noise (or stretched noise for wood)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes.get("Principled BSDF")
    coord = nt.nodes.new("ShaderNodeTexCoord")
    mapn = nt.nodes.new("ShaderNodeMapping")
    mapn.inputs["Scale"].default_value = stretch or (1, 1, 1)
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 8
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*c1, 1)
    ramp.color_ramp.elements[1].color = (*c2, 1)
    nt.links.new(coord.outputs["Object"], mapn.inputs["Vector"])
    nt.links.new(mapn.outputs["Vector"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metallic
    if bump:
        bn = nt.nodes.new("ShaderNodeBump")
        bn.inputs["Strength"].default_value = bump
        nt.links.new(noise.outputs["Fac"], bn.inputs["Height"])
        nt.links.new(bn.outputs["Normal"], b.inputs["Normal"])
    return m

M = {
    "alu": principled("alu", (0.80, 0.80, 0.82), 1.0, 0.32, aniso=0.5),
    "black_panel": principled("black_panel", (0.018, 0.018, 0.02), 0.5, 0.38),
    "white_panel": principled("white_panel", (0.78, 0.78, 0.75), 0.0, 0.42),
    "grey_panel": principled("grey_panel", (0.12, 0.125, 0.13), 0.6, 0.35),
    "navy_panel": principled("navy_panel", (0.02, 0.035, 0.07), 0.55, 0.36),
    "print_white": principled("print_white", (0.85, 0.85, 0.82), 0.0, 0.5),
    "print_black": principled("print_black", (0.02, 0.02, 0.02), 0.0, 0.5),
    "screw": principled("screw", (0.75, 0.75, 0.75), 1.0, 0.25),
    "screw_black": principled("screw_black", (0.03, 0.03, 0.03), 0.8, 0.3),
    "knob_black": principled("knob_black", (0.015, 0.015, 0.015), 0.0, 0.35, coat=0.2),
    "knob_alu": principled("knob_alu", (0.85, 0.85, 0.86), 1.0, 0.22, aniso=0.6),
    "knob_red": principled("knob_red", (0.55, 0.03, 0.03), 0.0, 0.3),
    "knob_blue": principled("knob_blue", (0.03, 0.12, 0.5), 0.0, 0.3),
    "knob_cream": principled("knob_cream", (0.8, 0.76, 0.66), 0.0, 0.35),
    "jack_nut": principled("jack_nut", (0.7, 0.7, 0.72), 1.0, 0.28),
    "jack_hole": principled("jack_hole", (0.004, 0.004, 0.004), 0.0, 0.6),
    "rail": principled("rail", (0.72, 0.72, 0.74), 1.0, 0.35, aniso=0.4),
    "interior": principled("interior", (0.01, 0.01, 0.01), 0.0, 0.8),
    "pla": principled("pla", (0.025, 0.025, 0.028), 0.0, 0.62),
    "disp_body": principled("disp_body", (0.05, 0.05, 0.055), 0.8, 0.4),
    "glass_black": principled("glass_black", (0.0, 0.0, 0.0), 0.0, 0.03, coat=1.0),
    "wood": noisy_material("walnut", (0.045, 0.022, 0.011), (0.11, 0.055, 0.028), 0.42, 6.0,
                           bump=0.05, stretch=(1, 1, 18)),
    "desk": noisy_material("desk", (0.035, 0.032, 0.03), (0.06, 0.055, 0.05), 0.55, 40.0, bump=0.02),
    "wall": noisy_material("wall", (0.07, 0.072, 0.078), (0.09, 0.092, 0.1), 0.9, 25.0, bump=0.03),
}
LED_COLORS = [(1.0, 0.05, 0.02), (0.05, 1.0, 0.15), (0.1, 0.35, 1.0), (1.0, 0.6, 0.02), (1, 1, 1)]
CABLE_COLORS = [(0.7, 0.05, 0.03), (0.02, 0.15, 0.6), (0.85, 0.55, 0.02), (0.02, 0.4, 0.12),
                (0.75, 0.75, 0.72), (0.02, 0.02, 0.02), (0.45, 0.05, 0.35), (0.9, 0.25, 0.02)]

# ------------------------------------------------------------------ geometry helpers
# Rack frame: X right, Z up, Y into the case. Panel front faces are at y = 0.
def box(name, x0, x1, y0, y1, z0, z1, mat, bevel=0.0):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = (x0 + x1) / 2 + v.co.x * (x1 - x0)
        v.co.y = (y0 + y1) / 2 + v.co.y * (y1 - y0)
        v.co.z = (z0 + z1) / 2 + v.co.z * (z1 - z0)
        v.co *= MM
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(mat)
    if bevel:
        mod = ob.modifiers.new("bevel", "BEVEL")
        mod.width = bevel * MM
        mod.segments = 3
        mod.limit_method = "ANGLE"
        ob.data.shade_smooth() if hasattr(ob.data, "shade_smooth") else None
        for p in ob.data.polygons:
            p.use_smooth = False
    return ob

def cyl(name, x, z, r, y_front, length, mat, verts=32, bevel=0.0, r2=None, y_axis=True):
    """Cylinder along -Y from y_front back to y_front + length (length < 0 sticks out toward the viewer)."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=verts, radius1=r * MM,
                          radius2=(r2 if r2 is not None else r) * MM, depth=abs(length) * MM)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.rotation_euler = (math.radians(90) if length < 0 else math.radians(-90), 0, 0)
    ob.location = (x * MM, (y_front + length / 2) * MM, z * MM)
    ob.data.materials.append(mat)
    for p in ob.data.polygons:
        p.use_smooth = True
    if bevel:
        mod = ob.modifiers.new("bevel", "BEVEL")
        mod.width = bevel * MM
        mod.segments = 3
        mod.limit_method = "ANGLE"
        mod.harden_normals = True
    return ob

def rounded_rect(name, w, h, r, thick, mat, segs=10):
    """Rounded rectangle in the XZ plane, centred at the origin, from y = 0 to y = thick."""
    pts = []
    for cx, cz, a0 in [(w/2 - r, h/2 - r, 0), (-w/2 + r, h/2 - r, 90), (-w/2 + r, -h/2 + r, 180), (w/2 - r, -h/2 + r, 270)]:
        for i in range(segs + 1):
            a = math.radians(a0 + 90 * i / segs)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [bm.verts.new((x * MM, 0, z * MM)) for x, z in pts]
    f = bm.faces.new(vs)
    ext = bmesh.ops.extrude_face_region(bm, geom=[f])
    for v in [e for e in ext["geom"] if isinstance(e, bmesh.types.BMVert)]:
        v.co.y += thick * MM
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(mat)
    return ob

def plane(name, w, h, mat, loc, rot=(0, 0, 0)):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=0.5)
    for v in bm.verts:
        v.co.x *= w * MM
        v.co.y *= h * MM
    uv = bm.loops.layers.uv.new()
    for f in bm.faces:
        for l in f.loops:
            l[uv].uv = (l.vert.co.x / (w * MM) + 0.5, l.vert.co.y / (h * MM) + 0.5)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.rotation_euler = rot
    ob.location = tuple(c * MM for c in loc)
    ob.data.materials.append(mat)
    return ob

# ------------------------------------------------------------------ case
ROWS = 2
row_cz = [PANEL_H / 2 + 4 + r * ROW_PITCH for r in range(ROWS)]   # row centres (z)
case_top = row_cz[-1] + ROW_PITCH / 2 + 2
cheek_t = 16
depth = 130
for sx in (-1, 1):
    x_in = sx * (CASE_W / 2 + 1.0)
    x_out = x_in + sx * cheek_t
    box("cheek", min(x_in, x_out), max(x_in, x_out), -10, depth, 0, case_top + 8, M["wood"], bevel=2.5)
# floor, top and back
box("floor", -CASE_W/2 - 1, CASE_W/2 + 1, -10, depth, 0, 6, M["grey_panel"])
box("top", -CASE_W/2 - 1, CASE_W/2 + 1, -2, depth, case_top + 2, case_top + 8, M["grey_panel"])
box("back", -CASE_W/2 - 1, CASE_W/2 + 1, depth - 4, depth, 0, case_top + 8, M["interior"])
# rails: a bar above and below each row; the panels sit on their front faces
for cz in row_cz:
    for sz in (-1, 1):
        zc = cz + sz * (122.5 / 2)
        box("rail", -CASE_W/2, CASE_W/2, 2.0, 10, zc - 5, zc + 5, M["rail"])
        box("rail_strip", -CASE_W/2, CASE_W/2, 2.0, 2.6, zc - 1.6, zc + 1.6, M["interior"])
box("inside", -CASE_W/2, CASE_W/2, 40, 41, 6, case_top, M["interior"])

# ------------------------------------------------------------------ generic modules
jacks = []   # (x, z) of every jack, for the cables

def panel_base(x0, w, cz, mat):
    box("panel", x0 + 0.15, x0 + w - 0.15, 0, 2.0, cz - PANEL_H/2, cz + PANEL_H/2, mat, bevel=0.4)
    hp = round(w / HP)
    screw_xs = [x0 + 7.5] + ([x0 + 7.5 + (hp - 3) * HP] if hp >= 8 else [])
    smat = M["screw_black"] if rng.random() < 0.4 else M["screw"]
    for i, sx in enumerate(screw_xs):
        for sz in (-1, 1):
            if hp < 8 and ((sz < 0) == (i == 0)) and len(screw_xs) == 1 and rng.random() < 0.5:
                continue
            cyl("screw", sx, cz + sz * (PANEL_H/2 - 3), 2.7, 0, -1.6, smat, verts=24, bevel=0.5)

def knob(x, z, kind):
    if kind == "big":
        r, h, mat = rng.choice([7.5, 8.5, 9.5]), 13, rng.choice([M["knob_black"], M["knob_black"], M["knob_alu"], M["knob_cream"]])
    elif kind == "mid":
        r, h, mat = rng.choice([5, 5.5, 6]), 11, rng.choice([M["knob_black"], M["knob_alu"], M["knob_red"], M["knob_blue"]])
    else:
        r, h, mat = 3.2, 8, rng.choice([M["knob_black"], M["knob_cream"], M["knob_blue"]])
    if kind != "small":
        cyl("skirt", x, z, r + 1.6, 0, -2.0, mat, verts=48, bevel=0.4)
    cyl("knob", x, z, r, -2.0 if kind != "small" else 0, -h, mat, verts=48, bevel=0.8, r2=r * 0.93)
    # pointer line on the top face
    ang = rng.uniform(-2.4, 2.4)
    ln = r * 0.75
    px, pz = x + math.sin(ang) * ln / 2, z + math.cos(ang) * ln / 2
    p = box("pointer", -0.45, 0.45, 0, 0.3, -ln / 2, ln / 2, M["print_white"])
    top = -(h + (2.0 if kind != "small" else 0)) - 0.05
    p.location = (px * MM, top * MM, pz * MM)
    p.rotation_euler = (0, ang, 0)
    # tick marks around the knob, printed on the panel
    if kind == "big":
        for i in range(11):
            a = math.radians(-135 + 27 * i)
            tx, tz = x + math.sin(a) * (r + 4.2), z + math.cos(a) * (r + 4.2)
            t = box("tick", -0.25, 0.25, -0.05, 0, -0.9, 0.9, M["tick"])
            t.location = (tx * MM, 0, tz * MM)
            t.rotation_euler = (0, a, 0)

def jack(x, z):
    cyl("jack_nut", x, z, 3.3, 0, -1.9, M["jack_nut"], verts=6 if rng.random() < 0.5 else 32, bevel=0.3)
    cyl("jack_body", x, z, 2.6, -1.9, -0.8, M["jack_nut"], verts=32)
    cyl("jack_hole", x, z, 1.75, -2.75, -0.02, M["jack_hole"], verts=24)
    jacks.append((x, z))

def led(x, z):
    col = rng.choice(LED_COLORS)
    on = rng.random() < 0.6
    mat = principled(f"led_{col}_{on}", tuple(c * 0.3 for c in col), 0.0, 0.2,
                     emission=col, strength=(25.0 if on else 0.0))
    cyl("led", x, z, 1.5, 0, -1.6, mat, verts=20, bevel=0.6)

def toggle(x, z):
    cyl("tog_nut", x, z, 3.0, 0, -2.0, M["jack_nut"], verts=6, bevel=0.2)
    lv = cyl("tog_lever", x, z, 1.0, -2.0, -9, M["screw"], verts=16, r2=0.8)
    lv.rotation_euler = (math.radians(-90 + rng.choice([-20, 20])), 0, 0)

def button(x, z):
    mat = rng.choice([M["knob_black"], M["knob_red"], M["knob_cream"]])
    box("button", x - 3.5, x + 3.5, -5, 0, z - 3.5, z + 3.5, mat, bevel=0.8)

def silkscreen(x0, w, cz, mat_print):
    # a header block and a few lines, like a printed panel layout without real text
    top = cz + PANEL_H / 2
    bw = min(w - 8, rng.uniform(10, 24))
    box("logo", x0 + w/2 - bw/2, x0 + w/2 + bw/2, -0.05, 0, top - 14, top - 11.5, mat_print)
    for _ in range(rng.randint(0, 3)):
        lz = cz + rng.uniform(-40, 30)
        box("line", x0 + 4, x0 + w - 4, -0.05, 0, lz, lz + 0.35, mat_print)

def module(x0, hp, cz):
    w = hp * HP
    style = rng.random()
    if style < 0.35:
        pm, pr = M["black_panel"], M["print_white"]
    elif style < 0.6:
        pm, pr = M["alu"], M["print_black"]
    elif style < 0.68:
        pm, pr = M["white_panel"], M["print_black"]
    elif style < 0.9:
        pm, pr = M["grey_panel"], M["print_white"]
    else:
        pm, pr = M["navy_panel"], M["print_white"]
    M["tick"] = pr
    panel_base(x0, w, cz, pm)
    silkscreen(x0, w, cz, pr)
    top = cz + PANEL_H / 2 - 22
    bottom = cz - PANEL_H / 2 + 12
    cols = max(1, int((w - 4) // 13))
    colx = [x0 + w * (i + 0.5) / cols for i in range(cols)]
    z = top
    # knob section
    if hp >= 8:
        if rng.random() < 0.7:
            for x in colx[:: 2 if cols >= 4 else 1][: max(1, cols // 2)]:
                cx = x if cols < 4 else x + (w / cols) / 2
                knob(cx, z - 6, "big")
            z -= 28
        for _ in range(rng.randint(1, 2)):
            for x in colx:
                knob(x, z, "mid")
            z -= 19
    else:
        for _ in range(rng.randint(1, 3)):
            knob(x0 + w / 2, z, "mid" if hp >= 6 else "small")
            z -= 18
    # a row of extras
    extra = rng.random()
    if z > bottom + 40:
        for x in colx:
            r = rng.random()
            if extra < 0.35:
                knob(x, z, "small")
            elif extra < 0.6:
                led(x, z + 4)
                toggle(x, z - 6) if r < 0.5 else button(x, z - 6)
            else:
                led(x, z)
        z -= 16
    # jacks at the bottom
    rows = max(1, int((z - bottom) // 12.5))
    rows = min(rows, 4)
    for ri in range(rows):
        jz = bottom + ri * 12.5
        for x in colx:
            jack(x, jz)
        if rng.random() < 0.3 and ri == rows - 1 and hp >= 6:
            led(colx[-1] + min(5, w / cols / 2 - 2), jz + 6.5)

def blank(x0, hp, cz):
    panel_base(x0, hp * HP, cz, M["black_panel"] if rng.random() < 0.5 else M["alu"])

# ------------------------------------------------------------------ the Vessel panel
VESSEL_HP = {"portrait": 24, "landscape": 30, "orig7": 42}[CONFIG]
stl_name = {"portrait": "vessel-panel-portrait.stl", "landscape": "vessel-panel-landscape.stl",
            "orig7": "vessel-panel-7inch.stl"}[CONFIG]
vessel_row = 1
vessel_x0 = -CASE_W / 2 + {"portrait": 40, "landscape": 34, "orig7": 24}[CONFIG] * HP
vcx = vessel_x0 + VESSEL_HP * HP / 2
vcz = row_cz[vessel_row]

bpy.ops.wm.stl_import(filepath=os.path.join(STL, stl_name), global_scale=MM)
vp = bpy.context.selected_objects[0]
# STL: x mirrored (seen from behind), y up, z into the case -> Blender: X = -x, Z = y, Y = z
vp.data.transform(__import__("mathutils").Matrix(((-1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
vp.location = (vcx * MM, 0, vcz * MM)
vp.data.materials.clear()
vp.data.materials.append(M["pla"])
for p in vp.data.polygons:
    p.use_smooth = False
# rail screws for the Vessel panel
for sx in (vessel_x0 + 7.5, vessel_x0 + 7.5 + (VESSEL_HP - 3) * HP):
    for sz in (-1, 1):
        cyl("screw", sx, vcz + sz * (PANEL_H/2 - 3), 2.7, 0, -1.6, M["screw_black"], verts=24, bevel=0.5)

# display
ui = os.path.join(HERE, "ui")
if CONFIG in ("portrait", "landscape"):
    glass = (91.46, 143.4) if CONFIG == "portrait" else (143.4, 91.46)
    active = (62.1, 110.4) if CONFIG == "portrait" else (110.4, 62.1)
    frame = (72.96, 122.74) if CONFIG == "portrait" else (122.74, 72.96)
    glass_front = -10.2
    img = os.path.join(ui, "td2-port.png" if CONFIG == "portrait" else "td2-land.png")
    gcz = vcz
    # body between the glass and the panel, with corner brackets
    box("disp_body", vcx - frame[0]/2, vcx + frame[0]/2, glass_front + 0.7, -3.0, gcz - frame[1]/2, gcz + frame[1]/2, M["disp_body"], bevel=0.5)
    bw, bh = (51, 103.7) if CONFIG == "portrait" else (103.7, 51)
    for sx in (-1, 1):
        for sz in (-1, 1):
            box("bracket", vcx + sx * bw/2 - 4, vcx + sx * bw/2 + 4, -3.0, 0, gcz + sz * bh/2 - 4, gcz + sz * bh/2 + 4, M["disp_body"])
else:
    glass = (192.96, 110.76)
    active = (154.08, 85.92)
    glass_front = -0.7
    img = os.path.join(ui, "orig7.png")
    gcz = vcz + (-PANEL_H/2 + 11 + glass[1]/2)
g = rounded_rect("glass", glass[0], glass[1], 5.0 if CONFIG != "orig7" else 2.0, 0.7, M["glass_black"])
g.location = (vcx * MM, glass_front * MM, gcz * MM)
scr = image_screen_material("screen", img, 1.25)
plane("screen", active[0], active[1], scr, (vcx, glass_front - 0.02, gcz), rot=(math.radians(90), 0, 0))

# ------------------------------------------------------------------ fill the rows
def fill_row(cz, x_start, x_end):
    x = x_start
    while x_end - x >= 4 * HP - 0.01:
        left = round((x_end - x) / HP)
        choices = [hp for hp in (4, 6, 8, 8, 10, 10, 12, 14, 16, 20) if hp <= left]
        hp = rng.choice(choices)
        if left - hp in (1, 2, 3):
            hp = left if left <= 20 else hp - (4 - (left - hp))
        if rng.random() < 0.06 and hp <= 6:
            blank(x, hp, cz)
        else:
            module(x, hp, cz)
        x += hp * HP
    if x_end - x >= HP - 0.01:
        blank(x, round((x_end - x) / HP), cz)

left_edge, right_edge = -CASE_W / 2, CASE_W / 2
fill_row(row_cz[0], left_edge, right_edge)
fill_row(row_cz[1], left_edge, vessel_x0)
fill_row(row_cz[1], vessel_x0 + VESSEL_HP * HP, right_edge)

# ------------------------------------------------------------------ patch cables
def cable(a, b, color):
    mat = principled(f"cable_{color}", color, 0.0, 0.32, coat=0.3)
    plug_mat = principled(f"plug_{color}", tuple(c * 0.8 for c in color), 0.0, 0.25, coat=0.4)
    ends = []
    for (x, z) in (a, b):
        cyl("plug_tip", x, z, 2.2, -2.75, -2.0, M["screw"], verts=24)
        cyl("plug_barrel", x, z, 3.1, -4.75, -11, plug_mat, verts=32, bevel=0.5)
        cyl("plug_relief", x, z, 2.2, -15.75, -9, plug_mat, verts=24, r2=1.6)
        ends.append(Vector((x, -24.0, z)))
    p0, p1 = ends
    dist = (p1 - p0).length
    sag = 20 + dist * rng.uniform(0.25, 0.45)
    out = rng.uniform(25, 55)
    mid = (p0 + p1) / 2 + Vector((rng.uniform(-10, 10), -out, -sag))
    # rest on the desk rather than fall through it
    if mid.z < 14:
        mid.z = 14
        mid.y -= 25
    cu = bpy.data.curves.new("cable", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 1.55 * MM
    cu.bevel_resolution = 4
    cu.resolution_u = 24
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(2)
    pts = [p0, mid, p1]
    for i, bp in enumerate(sp.bezier_points):
        bp.co = pts[i] * MM
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    # leave each plug straight out of the panel, then fall
    for bp, s in ((sp.bezier_points[0], 1), (sp.bezier_points[2], -1)):
        bp.handle_left_type = bp.handle_right_type = "FREE"
        d = Vector((0, -out * 0.6, -sag * 0.25))
        if s > 0:
            bp.handle_right = (Vector(bp.co) / MM + d) * MM
            bp.handle_left = (Vector(bp.co) / MM - d) * MM
        else:
            bp.handle_left = (Vector(bp.co) / MM + d) * MM
            bp.handle_right = (Vector(bp.co) / MM - d) * MM
    ob = link(bpy.data.objects.new("cable", cu))
    ob.data.materials.append(mat)

# keep cables away from the screen: both ends on the same side of the Vessel panel, or in the bottom row
v_lo, v_hi = vessel_x0 - 5, vessel_x0 + VESSEL_HP * HP + 5
def side(j):
    if j[1] < row_cz[1] - PANEL_H/2:
        return "bottom"
    return "left" if j[0] < v_lo else ("right" if j[0] > v_hi else "mid")
used = set()
n_cables = {"hero": 16, "wide": 22}.get(SHOT, 16)
tries = 0
while n_cables > 0 and tries < 4000:
    tries += 1
    a, b = rng.sample(jacks, 2)
    if a in used or b in used or side(a) != side(b) or side(a) == "mid":
        continue
    d = math.hypot(a[0] - b[0], a[1] - b[1])
    if d < 25 or d > 230:
        continue
    # a cable from the bottom row must not cross in front of the screen
    if side(a) == "bottom" and (v_lo < (a[0] + b[0]) / 2 < v_hi) and max(a[1], b[1]) > row_cz[0]:
        continue
    used.update([a, b])
    cable(a, b, rng.choice(CABLE_COLORS))
    n_cables -= 1

# ------------------------------------------------------------------ room, lights, camera
plane("desk", 4000, 3000, M["desk"], (0, 400, -0.01))
plane("wall", 4000, 2000, M["wall"], (0, 900, 600), rot=(math.radians(90), 0, 0))

world = bpy.data.worlds.new("world")
scene.world = world
world.use_nodes = True
bg = world.node_tree.nodes["Background"]
bg.inputs["Color"].default_value = (0.012, 0.013, 0.016, 1)
bg.inputs["Strength"].default_value = 1.0

def area(name, loc, target, size, power, color=(1, 1, 1)):
    ld = bpy.data.lights.new(name, "AREA")
    ld.shape = "RECTANGLE"
    ld.size, ld.size_y = size[0] * MM, size[1] * MM
    ld.energy = power
    ld.color = color
    ob = link(bpy.data.objects.new(name, ld))
    ob.location = tuple(c * MM for c in loc)
    d = (Vector(target) - Vector(loc)).normalized()
    ob.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    return ob

center = Vector((0, 0, row_cz[1] - 20))
area("key", (-700, -900, 900), (vcx - 50, 0, vcz), (900, 600), 80, (1.0, 0.95, 0.88))
area("fill", (900, -700, 400), (vcx, 0, vcz - 60), (700, 700), 22, (0.85, 0.9, 1.0))
area("top", (0, 200, 1200), (0, 0, vcz), (1200, 300), 28, (1.0, 0.97, 0.92))
area("rim", (0, 800, 300), (0, 0, 150), (1400, 300), 18, (0.6, 0.7, 1.0))

cam_d = bpy.data.cameras.new("cam")
cam = link(bpy.data.objects.new("cam", cam_d))
scene.camera = cam
target = Vector((vcx, -8, (gcz if CONFIG == "orig7" else vcz)))
if SHOT == "hero":
    cam_d.lens = 55
    dist = {"portrait": 430, "landscape": 460, "orig7": 560}[CONFIG]
    yaw, pitch = math.radians(-24), math.radians(14)
else:
    cam_d.lens = 40
    dist = 1080
    yaw, pitch = math.radians(-18), math.radians(16)
    target = Vector((0, 0, row_cz[0] + ROW_PITCH / 2))
loc = target + Vector((math.sin(yaw) * -dist * math.cos(pitch) * -1, -dist * math.cos(pitch) * math.cos(yaw), dist * math.sin(pitch)))
cam.location = loc * MM
cam.rotation_euler = (target * MM - cam.location).to_track_quat("-Z", "Y").to_euler()
cam_d.clip_start = 0.01
cam_d.clip_end = 20
cam_d.dof.use_dof = True
cam_d.dof.focus_distance = (target - loc).length * MM
cam_d.dof.aperture_fstop = 3.2 if SHOT == "hero" else 8.0

# ------------------------------------------------------------------ render
scene.render.engine = "CYCLES"
cyc = scene.cycles
cyc.samples = SAMPLES
cyc.use_denoising = True
try:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for dev_type in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = dev_type
            prefs.get_devices()
            if any(d.type == dev_type for d in prefs.devices):
                for d in prefs.devices:
                    d.use = d.type == dev_type
                cyc.device = "GPU"
                print("render device:", dev_type)
                break
        except Exception as e:
            print("no", dev_type, e)
except Exception as e:
    print("GPU setup failed:", e)
try:
    scene.view_settings.view_transform = "Khronos PBR Neutral"
except TypeError:
    scene.view_settings.view_transform = "AgX"
scene.render.resolution_x = 1600
scene.render.resolution_y = 1000 if SHOT == "hero" else 900
if OUT.lower().endswith(".jpg"):
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 88
else:
    scene.render.image_settings.file_format = "PNG"
scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)
print("wrote", OUT, "jacks", len(jacks))
