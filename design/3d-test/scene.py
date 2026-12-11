"""Planche de test : rendu 3D réaliste d'un bout de panneau GRANDMOTHERZ.

Lancer :  blender -b -P design/3d-test/scene.py -- [--preview] [--knobs] [--alu]
Sortie :  design/3d-test/render_<full|knobs>_<acier|alu>.png (+ .blend)

Tout est modélisé de façon procédurale (aucune photo, aucun logo).
Unités : mètres (le bout de panneau fait ~32 x 20 cm).
"""
import math
import os
import sys

import bmesh
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
PREVIEW = "--preview" in sys.argv
LAYOUT = "knobs" if "--knobs" in sys.argv else "full"
TILT = math.radians(0 if "--flat" in sys.argv else 14)  # légère plongée pour voir le volume

# ---------------------------------------------------------------- scène vide
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def set_in(node, name, value):
    """Règle une entrée du Principled si elle existe (noms variables selon version)."""
    if name in node.inputs:
        node.inputs[name].default_value = value


def principled(name, color, metallic=0.0, rough=0.5, coat=0.0, aniso=0.0,
               emission=None, strength=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    set_in(bsdf, "Base Color", (*color, 1.0))
    set_in(bsdf, "Metallic", metallic)
    set_in(bsdf, "Roughness", rough)
    set_in(bsdf, "Coat Weight", coat)
    set_in(bsdf, "Anisotropic", aniso)
    if emission:
        set_in(bsdf, "Emission Color", (*emission, 1.0))
        set_in(bsdf, "Emission", (*emission, 1.0))
        set_in(bsdf, "Emission Strength", strength)
    return mat


def brushed_black_alu():
    """Alu anodisé noir, brossé horizontalement (rugosité + micro-relief en stries)."""
    mat = principled("alu_noir_brosse", (0.018, 0.018, 0.02), metallic=1.0,
                     rough=0.35, aniso=0.75)
    nt = mat.node_tree
    n = nt.nodes
    bsdf = n["Principled BSDF"]
    coord = n.new("ShaderNodeTexCoord")
    mapping = n.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (8.3, 3750.0, 1.0)  # étiré en X = stries horizontales
    noise = n.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 6.0
    noise.inputs["Detail"].default_value = 8.0
    ramp = n.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.26, 0.26, 0.26, 1)
    ramp.color_ramp.elements[1].color = (0.44, 0.44, 0.44, 1)
    bump = n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.04
    nt.links.new(coord.outputs["Object"], mapping.inputs["Vector"])
    nt.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Roughness"])
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    if "Tangent" in bsdf.inputs:  # anisotropie alignée sur X
        tang = n.new("ShaderNodeTangent")
        tang.direction_type = "RADIAL"
        tang.axis = "X"
        nt.links.new(tang.outputs["Tangent"], bsdf.inputs["Tangent"])
    return mat


def brushed_steel():
    """(échelles en 1/mètre : le panneau a son échelle appliquée)
    Acier brossé bien marqué : stries fortes en couleur + rugosité + relief,
    traces plus larges, quelques rayures fines et des voiles de doigts."""
    mat = principled("acier_brosse", (0.2, 0.2, 0.2), metallic=1.0, rough=0.3, aniso=0.85)
    nt = mat.node_tree
    n, L = nt.nodes, nt.links.new
    bsdf = n["Principled BSDF"]
    obj = n.new("ShaderNodeTexCoord").outputs["Object"]

    def noise(scale_xyz, scale, detail=8.0, rough=0.6):
        m = n.new("ShaderNodeMapping")
        m.inputs["Scale"].default_value = scale_xyz
        t = n.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value = scale
        t.inputs["Detail"].default_value = detail
        t.inputs["Roughness"].default_value = rough
        L(obj, m.inputs["Vector"])
        L(m.outputs["Vector"], t.inputs["Vector"])
        return t.outputs["Fac"]

    def mix(a, b, fac_op="MULTIPLY"):
        node = n.new("ShaderNodeMath")
        node.operation = fac_op
        L(a, node.inputs[0])
        L(b, node.inputs[1])
        return node.outputs[0]

    fine = noise((5.6, 5800.0, 1.0), 8.0, detail=10.0)     # micro-stries
    coarse = noise((2.8, 670.0, 1.0), 5.0, detail=4.0)     # traces de brosse larges
    smudge = noise((2.8, 2.8, 2.8), 9.0, detail=3.0)       # voiles / traces de doigts
    scratch = noise((1.1, 10800.0, 1.0), 3.0, detail=2.0, rough=0.3)  # rayures isolées

    grain = mix(fine, coarse, "ADD")                        # 0..2

    # couleur : acier sombre, les stries jouent fort sur la teinte
    col = n.new("ShaderNodeValToRGB")
    col.color_ramp.elements[0].color = (0.035, 0.036, 0.04, 1)
    col.color_ramp.elements[1].color = (0.22, 0.22, 0.23, 1)
    scale_half = n.new("ShaderNodeMath")
    scale_half.operation = "MULTIPLY"
    scale_half.inputs[1].default_value = 0.5
    L(grain, scale_half.inputs[0])
    col.color_ramp.elements[0].position = 0.28
    col.color_ramp.elements[1].position = 0.72
    L(scale_half.outputs[0], col.inputs["Fac"])
    L(col.outputs["Color"], bsdf.inputs["Base Color"])

    # rugosité : stries + voiles (plus mat là où on a "touché")
    rough = n.new("ShaderNodeValToRGB")
    rough.color_ramp.elements[0].color = (0.16, 0.16, 0.16, 1)
    rough.color_ramp.elements[1].color = (0.48, 0.48, 0.48, 1)
    r_in = mix(scale_half.outputs[0], smudge, "ADD")
    r_scaled = n.new("ShaderNodeMath")
    r_scaled.operation = "MULTIPLY"
    r_scaled.inputs[1].default_value = 0.6
    L(r_in, r_scaled.inputs[0])
    L(r_scaled.outputs[0], rough.inputs["Fac"])
    L(rough.outputs["Color"], bsdf.inputs["Roughness"])

    # relief : stries + rayures fines bien découpées
    sc = n.new("ShaderNodeMapRange")
    sc.inputs["From Min"].default_value = 0.68
    sc.inputs["From Max"].default_value = 0.72
    L(scratch, sc.inputs["Value"])
    height = mix(grain, sc.outputs["Result"], "SUBTRACT")
    bump = n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.22
    bump.inputs["Distance"].default_value = 0.0002
    L(height, bump.inputs["Height"])
    L(bump.outputs["Normal"], bsdf.inputs["Normal"])

    if "Tangent" in bsdf.inputs:
        tang = n.new("ShaderNodeTangent")
        tang.direction_type = "RADIAL"
        tang.axis = "X"
        L(tang.outputs["Tangent"], bsdf.inputs["Tangent"])
    return mat


PANEL = "alu" if "--alu" in sys.argv else "acier"

M = {
    "alu": brushed_black_alu() if PANEL == "alu" else brushed_steel(),
    "silk": principled("serigraphie", (0.80, 0.79, 0.76), rough=0.65),
    "ink": principled("encre_noire", (0.01, 0.01, 0.01), rough=0.7),
    "plastic": principled("plastique_noir", (0.012, 0.012, 0.013), rough=0.28, coat=0.35),
    "grip": principled("plastique_strie", (0.014, 0.014, 0.015), rough=0.42),
    "index": principled("index_blanc", (0.88, 0.88, 0.86), rough=0.45),
    "chrome": principled("chrome", (0.92, 0.92, 0.92), metallic=1.0, rough=0.1),
    "nickel": principled("nickel", (0.74, 0.72, 0.69), metallic=1.0, rough=0.24),
    "hole": principled("trou_jack", (0.003, 0.003, 0.003), rough=0.9),
    "red_on": principled("rouge_allume", (0.85, 0.03, 0.02), rough=0.22, coat=0.5,
                         emission=(1.0, 0.03, 0.005), strength=0.25),
    "red_led": principled("led_rouge", (0.9, 0.05, 0.03), rough=0.15,
                          emission=(1.0, 0.06, 0.02), strength=12.0),
}


# ---------------------------------------------------------------- helpers géométrie
def link(obj, mat):
    obj.data.materials.append(mat)
    return obj


def smooth(obj, angle=0.6):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    for op in ("shade_smooth_by_angle", "shade_auto_smooth"):
        try:
            getattr(bpy.ops.object, op)(angle=angle)
            return
        except Exception:
            pass
    bpy.ops.object.shade_flat()


def bevel(obj, width, segs=3, angle=0.7):
    mod = obj.modifiers.new("bevel", "BEVEL")
    mod.width = width
    mod.segments = segs
    mod.limit_method = "ANGLE"
    mod.angle_limit = angle
    return mod


def cylinder(name, r, h, z0, x, y, mat, verts=96, bev=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h,
                                        location=(x, y, z0 + h / 2))
    obj = bpy.context.object
    obj.name = name
    if bev:
        bevel(obj, bev)
    smooth(obj)
    return link(obj, mat)


def box(name, sx, sy, sz, x, y, z, mat, rot=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z))
    obj = bpy.context.object
    obj.name = name
    obj.scale = (sx, sy, sz)
    obj.rotation_euler.z = rot
    return link(obj, mat)


def ridged_prism(name, r_out, r_in, ridges, h, z0, x, y, mat):
    """Jupe striée : prisme dont la section a des crêtes à plat."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    pts = []
    for i in range(ridges):
        a0 = 2 * math.pi * i / ridges
        step = 2 * math.pi / ridges
        for frac, r in ((0.0, r_in), (0.15, r_out), (0.55, r_out), (0.7, r_in)):
            a = a0 + frac * step
            pts.append((r * math.cos(a), r * math.sin(a)))
    bot = [bm.verts.new((px, py, 0)) for px, py in pts]
    top = [bm.verts.new((px, py, h)) for px, py in pts]
    bm.faces.new(list(reversed(bot)))
    bm.faces.new(top)
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((bot[i], bot[j], top[j], top[i]))
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    obj.location = (x, y, z0)
    bevel(obj, 0.00025, segs=2, angle=0.5)
    return link(obj, mat)


def rounded_rect_points(w, h, r, seg=10):
    pts = []
    corners = ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90),
               (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270))
    for cx, cy, a0 in corners:
        for k in range(seg + 1):
            a = math.radians(a0 + 90 * k / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def rounded_frame(name, w, h, r, line, z, mat):
    """Liseré de module : contour arrondi d'épaisseur `line`."""
    outer = rounded_rect_points(w, h, r)
    inner = rounded_rect_points(w - 2 * line, h - 2 * line, r - line)
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vo = [bm.verts.new((x, y, z)) for x, y in outer]
    vi = [bm.verts.new((x, y, z)) for x, y in inner]
    n = len(vo)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((vo[i], vo[j], vi[j], vi[i]))
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    return link(obj, mat)


def text(body, x, y, size, mat, z=0.00006, align="CENTER", rot=0.0):
    cu = bpy.data.curves.new(f"txt_{body}", "FONT")
    cu.body = body
    cu.size = size
    cu.align_x = align
    cu.align_y = "CENTER"
    cu.space_character = 1.15
    obj = bpy.data.objects.new(f"txt_{body}", cu)
    bpy.context.collection.objects.link(obj)
    obj.location = (x, y, z)
    obj.rotation_euler.z = rot
    return link(obj, mat)


def polar(r, deg):
    """Angle façon cadran : 0° = midi, sens horaire."""
    a = math.radians(deg)
    return r * math.sin(a), r * math.cos(a)




# ---------------------------------------------------------------- éléments
SILK = 0.0035  # hauteur des petits libellés (m)
# Pour les filmstrips de l'UI : HARDWARE = pièces mobiles (potards, leviers, boutons,
# LED, capuchon du fader), PRINT = sérigraphie et pièces fixes autour.
HARDWARE = True
PRINT = True
CONTROLS = []  # (nom, type, x, y, infos) de chaque commande posée, pour layout.json


def spun_alu():
    """Capuchon alu tourné très brillant (style des plugins Moog) : reflet en cône,
    clair vers la lumière principale (haut gauche), sombre à l'opposé, avec de
    fines stries radiales. Simulé par une modulation angulaire de la couleur du métal."""
    mat = principled("alu_tourne", (0.8, 0.8, 0.79), metallic=1.0, rough=0.16, aniso=0.8)
    nt = mat.node_tree
    n, L = nt.nodes, nt.links.new
    bsdf = n["Principled BSDF"]

    def op(kind, a=None, b=None, v=None):
        m = n.new("ShaderNodeMath"); m.operation = kind
        if a is not None: L(a, m.inputs[0])
        if b is not None: L(b, m.inputs[1])
        if v is not None: m.inputs[1].default_value = v
        return m.outputs[0]

    sep = n.new("ShaderNodeSeparateXYZ")
    L(n.new("ShaderNodeTexCoord").outputs["Object"], sep.inputs[0])
    ang = op("ARCTAN2", sep.outputs["Y"], sep.outputs["X"])
    main = op("COSINE", op("SUBTRACT", ang, v=math.radians(125)))       # un seul lobe clair
    second = op("COSINE", op("MULTIPLY", op("SUBTRACT", ang, v=math.radians(125)), v=2.0))
    mix = op("ADD", op("MULTIPLY", main, v=0.75), op("MULTIPLY", second, v=0.25))
    comb = n.new("ShaderNodeCombineXYZ")
    L(op("MULTIPLY", ang, v=6.0), comb.inputs["X"])
    streak = n.new("ShaderNodeTexNoise")
    streak.inputs["Scale"].default_value = 18.0
    streak.inputs["Detail"].default_value = 6.0
    L(comb.outputs[0], streak.inputs["Vector"])
    fac = op("ADD", op("MULTIPLY", mix, v=0.5), op("MULTIPLY", streak.outputs["Fac"], v=0.25))
    ramp = n.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = (0.03, 0.03, 0.03, 1)
    ramp.color_ramp.elements[1].position = 0.85
    ramp.color_ramp.elements[1].color = (0.9, 0.9, 0.89, 1)
    L(op("ADD", fac, v=0.1), ramp.inputs["Fac"])
    L(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    # léger éclat propre : le reflet reste lisible quel que soit l'angle de caméra
    if "Emission Color" in bsdf.inputs:
        L(ramp.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = 0.55
    if "Tangent" in bsdf.inputs:
        tang = n.new("ShaderNodeTangent"); tang.direction_type = "RADIAL"; tang.axis = "Z"
        L(tang.outputs["Tangent"], bsdf.inputs["Tangent"])
    return mat


def scale_marks(name, x, y, R, ticks, sweep, labels=None, label_r=None, size=SILK):
    for i in range(ticks):
        deg = -sweep + 2 * sweep * i / max(ticks - 1, 1)
        major = i in (0, ticks - 1, ticks // 2)
        length = R * (0.3 if major else 0.18)
        tx, ty = polar(R * 1.55 + length / 2, deg)
        box(f"{name}_tick{i}", R * 0.05, length, 0.00008, x + tx, y + ty, 0.00004,
            M["silk"], rot=-math.radians(deg))
    if labels:
        n = len(labels)
        for i, lab in enumerate(labels):
            deg = -sweep + 2 * sweep * i / max(n - 1, 1)
            lx, ly = polar(label_r or R * 2.25, deg)
            text(lab, x + lx, y + ly, size * 0.85, M["silk"])


def bipolar_arc(name, x, y, R):
    """Arc « − 0 + » au-dessus des réglages bipolaires."""
    for i in range(13):
        deg = -60 + 120 * i / 12
        tx, ty = polar(R * 2.15, deg)
        box(f"{name}_arc{i}", R * 0.16, R * 0.035, 0.00008, x + tx, y + ty, 0.00004,
            M["silk"], rot=-math.radians(deg))
    text("0", x, y + R * 2.55, SILK, M["silk"])
    for sign, deg in (("-", -68), ("+", 68)):
        lx, ly = polar(R * 2.3, deg)
        text(sign, x + lx, y + ly, SILK * 1.2, M["silk"])


def loft(name, outline, rings, x, y, z0, mat, rot_deg=0.0, subsurf=1):
    """Extrude un contour 2D le long de `rings` = [(z, échelle), ...], puis lisse
    (subdivision Catmull-Clark + normales lisses) pour éviter tout effet low-poly."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vr = [[bm.verts.new((px * s, py * s, z)) for px, py in outline] for z, s in rings]
    bm.faces.new(list(reversed(vr[0])))
    top = bm.faces.new(vr[-1])
    n = len(outline)
    for lo, hi in zip(vr, vr[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    # dessus : anneau intérieur + petit polygone central (évite le pincement de la subdivision)
    bmesh.ops.inset_region(bm, faces=[top], thickness=0.0008, depth=0.0)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    obj.location = (x, y, z0)
    obj.rotation_euler.z = -math.radians(rot_deg)
    if subsurf:
        mod = obj.modifiers.new("lisse", "SUBSURF")
        mod.levels = 1
        mod.render_levels = subsurf
    for poly in me.polygons:
        poly.use_smooth = True
    return link(obj, mat)


def knob_rings(R, h, flare=1.46, steps=24):
    """Profil de révolution continu : jupe évasée à bord arrondi, raccord en douceur
    vers le corps, léger fruit, arrondi du bord supérieur."""
    def smoothstep(e0, e1, t):
        t = min(max((t - e0) / (e1 - e0), 0.0), 1.0)
        return t * t * (3 - 2 * t)
    rings = []
    for i in range(steps + 1):
        z = h * i / steps
        s = 1.0 + (flare - 1.0) * (1.0 - smoothstep(R * 0.06, R * 0.34, z))
        s *= 1.0 - 0.05 * z / h
        # bord inférieur de la jupe arrondi
        if z < R * 0.05:
            s *= 0.97 + 0.03 * math.sin(math.pi / 2 * z / (R * 0.05))
        # arrondi du bord supérieur (quart de cercle)
        e = R * 0.08
        if z > h - e:
            u = (z - (h - e)) / e
            s *= 1.0 - 0.06 * (1.0 - math.sqrt(max(1.0 - u * u, 0.0)))
        rings.append((z, s))
    return rings


def lathe(name, profile, x, y, mat, seg=128):
    """Pièce de révolution : `profile` = [(rayon, z), ...] du centre vers le bord."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rings = []
    for r, z in profile:
        if r < 1e-7:
            rings.append([bm.verts.new((0, 0, z))])
        else:
            rings.append([bm.verts.new((r * math.cos(2 * math.pi * i / seg),
                                        r * math.sin(2 * math.pi * i / seg), z))
                          for i in range(seg)])
    for lo, hi in zip(rings, rings[1:]):
        if len(lo) == 1:
            for i in range(seg):
                bm.faces.new((lo[0], hi[(i + 1) % seg], hi[i]))
        else:
            for i in range(seg):
                j = (i + 1) % seg
                bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    obj.location = (x, y, 0)
    for poly in me.polygons:
        poly.use_smooth = True
    return link(obj, mat)


def spun_cap(name, Rc, z_top, x, y):
    """Capuchon alu légèrement bombé, bord arrondi."""
    dome, edge = Rc * 0.05, Rc * 0.07
    prof = [(0.0, z_top + dome)]
    for i in range(1, 13):
        r = Rc * 0.9 * i / 12
        prof.append((r, z_top + dome * (1 - (r / (Rc * 0.9)) ** 2)))
    for i in range(1, 9):
        a = math.pi / 2 * i / 8
        prof.append((Rc * 0.9 + (Rc * 0.1) * math.sin(a), z_top - edge * (1 - math.cos(a))))
    prof.append((Rc, z_top - edge - 0.0006))
    return lathe(name, prof, x, y, M["spun"])


def white_dot(name, x, y, z, size):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=size,
                                         location=(x, y, z))
    dot = bpy.context.object
    dot.name = name
    dot.scale.z = 0.5
    bpy.ops.object.shade_smooth()
    return link(dot, M["index"])


def lobed_outline(R, lobes=8, seg=160):
    """Section des potards Moog : 7 lobes arrondis, creux peu profonds.
    Le premier lobe pointe vers +Y (direction de l'index)."""
    pts = []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        g = (0.5 + 0.5 * math.cos(lobes * a)) ** 1.2
        r = R * (0.93 + 0.07 * g)
        pts.append((r * math.sin(a), r * math.cos(a)))
    return pts


def hull(points):
    pts = sorted(set(points))
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def resample(poly, n):
    """Répartit `n` points régulièrement le long d'un contour fermé."""
    segs = [(poly[i], poly[(i + 1) % len(poly)]) for i in range(len(poly))]
    lens = [math.dist(a, b) for a, b in segs]
    total, out, acc, k = sum(lens), [], 0.0, 0
    for i in range(n):
        target = total * i / n
        while acc + lens[k] < target:
            acc += lens[k]; k += 1
        t = (target - acc) / lens[k]
        (ax, ay), (bx, by) = segs[k]
        out.append((ax + (bx - ax) * t, ay + (by - ay) * t))
    return out


def knob(name, x, y, R, pointer_deg, ticks=11, labels=None, label=None, sweep=150,
         label_size=SILK, bipolar=False):
    """Potard façon Moog (référence : capture du plugin Mariana fournie par Gaby) :
    corps noir à 8 lobes discrets, jupe large évasée, gros capuchon alu tourné très
    brillant, deux points blancs d'index (bord du dessus et jupe)."""
    CONTROLS.append((name, "knob", x, y, {"radius_mm": R * 1000, "sweep_deg": sweep,
                                          "default_deg": pointer_deg, "bipolar": bipolar}))
    if HARDWARE:
        h = R * 1.3
        loft(f"{name}_corps", lobed_outline(R), knob_rings(R, h), x, y, 0, M["grip"],
             rot_deg=pointer_deg)
        spun_cap(f"{name}_capuchon", R * 0.76, h - 0.0002, x, y)
        # deux points blancs d'index : bord du dessus + jupe
        for k, (rr, zz, size) in enumerate(((R * 0.86, h - R * 0.02, R * 0.06),
                                            (R * 1.36, R * 0.06, R * 0.07))):
            dx, dy = polar(rr, pointer_deg)
            white_dot(f"{name}_point{k}", x + dx, y + dy, zz, size)
    if PRINT:
        scale_marks(name, x, y, R, ticks, sweep, labels, size=label_size)
        if bipolar:
            bipolar_arc(name, x, y, R)
        if label:
            text(label, x, y - R * 2.05 - 0.001, label_size, M["silk"])



def selector(name, x, y, pointer_deg, marks, label, r=0.0068):
    """Sélecteur à bec (« chicken head ») : corps noir en goutte, trait blanc sur
    le bec, capuchon alu sur la partie ronde."""
    CONTROLS.append((name, "selector", x, y, {"positions_deg": [d for d, _ in marks],
                                              "labels": [l for _, l in marks],
                                              "default_deg": pointer_deg}))
    tip = r * 2.1
    pts = [(r * math.cos(2 * math.pi * i / 128), r * math.sin(2 * math.pi * i / 128))
           for i in range(128)]
    pts += [(r * 0.22 * math.cos(2 * math.pi * i / 32), tip - r * 0.22 + r * 0.22 *
             math.sin(2 * math.pi * i / 32)) for i in range(32)]
    outline = resample(hull(pts), 128)
    h = r * 1.35
    if HARDWARE:
        loft(f"{name}_corps", outline, knob_rings(r, h, flare=1.14), x, y, 0, M["grip"],
             rot_deg=pointer_deg)
        ix, iy = polar(r * 1.35, pointer_deg)
        box(f"{name}_trait", r * 0.16, r * 1.3, 0.0003, x + ix, y + iy, h + 0.0001,
            M["index"], rot=-math.radians(pointer_deg))
        spun_cap(f"{name}_capuchon", r * 0.7, h - 0.0002, x, y)
    if PRINT:
        for i, (deg, lab) in enumerate(marks):
            tx, ty = polar(tip * 1.12, deg)
            box(f"{name}_m{i}", r * 0.1, r * 0.4, 0.00008, x + tx, y + ty, 0.00004,
                M["silk"], rot=-math.radians(deg))
            lx, ly = polar(tip * 1.12 + r * 0.75, deg)
            text(lab, x + lx, y + ly, SILK * 0.85, M["silk"])
        text(label, x, y - r * 2.3, SILK, M["silk"])



def hex_nut(name, x, y, r, h, mat):
    return cylinder(name, r, h, 0, x, y, mat, verts=6, bev=0.00025)


def jack(name, x, y, label, output=False):
    """Jack 3,5 mm à écrou ; libellé SOUS le jack, sorties en cartouche inversé."""
    CONTROLS.append((name, "jack", x, y, {"output": output, "label": label}))
    hex_nut(f"{name}_ecrou", x, y, 0.0063, 0.0016, M["nickel"])
    cylinder(f"{name}_fut", 0.0045, 0.0036, 0.0016, x, y, M["nickel"], bev=0.0003)
    cylinder(f"{name}_trou", 0.0021, 0.0001, 0.0052, x, y, M["hole"], verts=48)
    cylinder(f"{name}_trou_bord", 0.0028, 0.00008, 0.00518, x, y, M["chrome"], verts=48)
    if not label:
        return
    ly = y - 0.0105
    if output:
        w = len(label) * SILK * 0.74 + 0.0025
        box(f"{name}_cartouche", w, SILK * 1.6, 0.00008, x, ly, 0.00004, M["silk"])
        text(label, x, ly, SILK * 0.9, M["ink"], z=0.00012)
    else:
        text(label, x, ly, SILK * 0.9, M["silk"])


def toggle(name, x, y, pos, positions, label, spread=0.012, small=0.8):
    """Inverseur horizontal à levier métal et bout blanc ; pos = 0 (gauche), 1, 2."""
    CONTROLS.append((name, "toggle", x, y, {"positions": list(positions), "default": pos}))
    n = len(positions)
    if HARDWARE:
        hex_nut(f"{name}_ecrou", x, y, 0.0068, 0.0016, M["nickel"])
        cylinder(f"{name}_canon", 0.004, 0.005, 0.0016, x, y, M["chrome"], bev=0.0002)
        tilt = math.radians((-40, 0, 40)[pos] if n == 3 else (-40, 40)[pos])
        L = 0.014
        base_z = 0.0066
        bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=0.0016, radius2=0.0013, depth=L)
        lever = bpy.context.object
        lever.rotation_euler.y = tilt
        lever.location = (x + math.sin(tilt) * L / 2, y, base_z + math.cos(tilt) * L / 2)
        smooth(lever)
        link(lever, M["chrome"])
        tip_x, tip_z = x + math.sin(tilt) * L, base_z + math.cos(tilt) * L
        bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=0.0025, depth=0.006,
                                            location=(tip_x + math.sin(tilt) * 0.0026, y,
                                                      tip_z + math.cos(tilt) * 0.0026))
        tip = bpy.context.object
        tip.rotation_euler.y = tilt
        bevel(tip, 0.0007, segs=3, angle=1.0)
        smooth(tip)
        link(tip, M["index"])
    if PRINT:
        xs = (-spread, 0, spread) if n == 3 else (-spread * 0.75, spread * 0.75)
        for dx, lab in zip(xs, positions):
            text(lab, x + dx, y - 0.0095, SILK * small, M["silk"])
        text(label, x, y - 0.0155, SILK, M["silk"])



def red_button(name, x, y, label, lit=True, size=0.024):
    CONTROLS.append((name, "button", x, y, {"lit": lit}))
    if HARDWARE:
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, 0.0032))
        b = bpy.context.object
        b.name = name
        b.scale = (size, size, 0.008)
        bevel(b, 0.0022, segs=4, angle=1.0)
        smooth(b)
        link(b, M["red_on"] if lit else M["red_off"])
        box(f"{name}_collerette", size * 1.22, size * 1.22, 0.0008, x, y, 0.0004, M["plastic"])
    if PRINT:
        text(label, x, y - size - 0.004, SILK, M["silk"])


def led(name, x, y, on=True):
    CONTROLS.append((name, "led", x, y, {}))
    if HARDWARE:
        cylinder(f"{name}_bague", 0.0024, 0.0006, 0, x, y, M["chrome"], verts=48, bev=0.0002)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=16, radius=0.0018,
                                             location=(x, y, 0.0005))
        d = bpy.context.object
        d.scale.z = 0.7
        smooth(d)
        link(d, M["red_led"] if on else M["red_off"])



def fader(name, x, y_top, y_bot, value, label):
    """Fader vertical SUSTAIN : fente, longues graduations, capuchon noir à trait blanc."""
    CONTROLS.append((name, "fader", x, (y_top + y_bot) / 2,
                     {"top_y": y_top, "bottom_y": y_bot, "default": value}))
    length = y_top - y_bot
    y = (y_top + y_bot) / 2
    if PRINT:
        box(f"{name}_fente", 0.004, length, 0.0003, x, y, 0.00006, M["hole"])
        for i in range(21):
            ty = y_bot + length * i / 20
            w = 0.016 if i % 5 == 0 else 0.010
            for side in (-1, 1):
                box(f"{name}_grad{i}{side}", w, 0.0004, 0.00008,
                    x + side * (0.003 + w / 2), ty, 0.00004, M["silk"])
    if HARDWARE:
        cy = y_bot + length * value
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, cy, 0.0045))
        cap = bpy.context.object
        cap.name = f"{name}_capuchon"
        cap.scale = (0.034, 0.013, 0.012)
        bevel(cap, 0.0011, segs=3, angle=1.0)
        smooth(cap)
        link(cap, M["plastic"])
        box(f"{name}_trait", 0.034, 0.0012, 0.0002, x, cy, 0.0121, M["index"])
    if PRINT:
        text(label, x, y_bot - 0.010, SILK, M["silk"])


def silk_line(name, x0, y0, x1, y1, w=0.0005):
    dx, dy = x1 - x0, y1 - y0
    box(name, math.hypot(dx, dy), w, 0.00008, (x0 + x1) / 2, (y0 + y1) / 2, 0.00004,
        M["silk"], rot=math.atan2(dy, dx))


def module_frame(title, x0, x1, y0, y1):
    (ax, ay), (bx, by) = P(x0, y0), P(x1, y1)
    cx, cy = (ax + bx) / 2, (ay + by) / 2
    w, h = abs(bx - ax) - 0.003, abs(ay - by) - 0.003
    rounded_frame(f"cadre_{title}", w, h, 0.0045, 0.0008, 0.00005,
                  M["frame"]).location = (cx, cy, 0)
    text(title, cx, max(ay, by) - 0.0085, 0.0048, M["silk"])


# ---------------------------------------------------------------- disposition complète
# Repère « photo » de Source/UI/Panel.cpp (1 px = 1 mm). Les positions de chaque
# commande ont été relevées sur la photo de référence fournie par Gaby.
PX0, PY0, MM = 517.5, 225.0, 0.001


def P(px, py):
    return (px - PX0) * MM, (PY0 - py) * MM


WAVES = ["TRI", "SAW", "SQR", "PLS"]


def build_full():
    panel_box(0.90, 0.36, *P(517.5, 222.5))
    for m in (("ARP/SEQ", 118, 188, 85, 322), ("MODULATION", 191, 318, 85, 322),
              ("OSCILLATORS", 322, 450, 85, 322), ("MIXER", 453, 520, 85, 322),
              ("UTILITIES", 523, 590, 85, 322), ("FILTER", 594, 720, 85, 322),
              ("ENVELOPE", 724, 850, 85, 322), ("OUTPUT", 855, 920, 85, 250),
              ("SPRING REVERB", 855, 920, 255, 322)):
        module_frame(*m)

    def J(n, px, py, lab, out=False):
        jack(n, *P(px, py), lab, output=out)

    def K(n, px, py, R, deg, lab, **kw):
        knob(n, *P(px, py), R, deg, label=lab, **kw)

    def S(n, px, py, deg, marks, lab):
        selector(n, *P(px, py), deg, marks, lab)

    def T(n, px, py, pos, positions, lab, **kw):
        toggle(n, *P(px, py), pos, positions, lab, **kw)

    r = 0.0108   # potard standard (rayon du corps ; jupe ≈ 15 mm de rayon, mesuré sur la photo)
    rb = 0.0158  # CUTOFF (jupe ≈ 22 mm)

    # ARP/SEQ
    J("j_kb_out", 152.5, 110, "KB OUT", True)
    J("j_gate", 137.5, 134, "GATE OUT", True)
    J("j_vel", 171, 134, "KB VEL OUT", True)
    K("k_arp_rate", 150, 175, r, -60, "RATE")
    led("led_arp", *P(154.5, 203))
    T("t_mode", 151, 224.5, 0, ("ARP", "SEQ", "REC"), "MODE")
    T("t_dir", 151, 259.5, 0, ("ORDER", "FWD/BWD", "RND"), "DIRECTION", spread=0.0185, small=0.62)
    T("t_octseq", 151, 295.5, 0, ("1", "2", "3"), "OCT / SEQ")

    # MODULATION
    J("j_rate_in", 206, 110, "RATE IN")
    J("j_lfo_out", 302.5, 110, "WAVE OUT", True)
    J("j_sync_in", 239, 134, "SYNC IN")
    J("j_sh_out", 266, 134, "S/H OUT", True)
    K("k_lfo_rate", 250, 175, r, -60, "RATE")
    led("led_rate", *P(255.5, 203))
    K("k_pitch_amt", 219, 232.5, r, -60, "PITCH AMT")
    K("k_cutoff_amt", 281, 232.5, r, -60, "CUTOFF AMT")
    K("k_pw_amt", 219, 291, r, -60, "PULSE WIDTH AMT")
    S("s_lfo_wave", 282.5, 291, -15, list(zip((-55, -18, 18, 55), ("SIN", "SAW", "RAMP", "SQR"))),
      "WAVEFORM")

    # OSCILLATORS
    ox0, oy0 = P(386, 104)
    silk_line("osc_sep_haut", ox0, oy0, ox0, P(386, 215)[1])
    silk_line("osc_sep_bas", ox0, P(386, 262)[1], ox0, P(386, 318)[1])
    text("1", *P(330, 106), 0.0036, M["silk"])
    text("2", *P(443, 106), 0.0036, M["silk"])
    J("j_osc1_out", 355, 110, "WAVE OUT", True)
    J("j_osc1_pitch", 337.5, 134, "PITCH IN")
    J("j_pwm", 371, 134, "PWM IN")
    J("j_osc2_out", 417.5, 110, "WAVE OUT", True)
    J("j_osc2_pitch", 399, 134, "PITCH IN")
    J("j_linfm", 434, 134, "LIN FM IN")
    oct_marks = (-50, -17, 17, 50)
    S("s_osc1_oct", 352, 176, 50, list(zip(oct_marks, ("32'", "16'", "8'", "4'"))), "OCTAVE")
    S("s_osc2_oct", 416, 176, 50, list(zip(oct_marks, ("16'", "8'", "4'", "2'"))), "OCTAVE")
    red_button("b_sync", *P(356, 234), "SYNC", lit=True)
    K("k_osc2_freq", 416, 234, r, 25, "FREQUENCY", bipolar=True)
    silk_line("sync_lien", *P(369, 234), *P(400, 234))
    S("s_osc1_wave", 356, 291, 17, list(zip(oct_marks, WAVES)), "WAVEFORM")
    S("s_osc2_wave", 419, 291, -17, list(zip(oct_marks, WAVES)), "WAVEFORM")

    # MIXER
    J("j_mix_osc1", 468, 110, "OSC 1 IN")
    J("j_mix_osc2", 502, 110, "OSC 2 IN")
    J("j_noise", 468, 134, "NOISE IN")
    J("j_mix_out", 502, 134, "OUTPUT", True)
    K("k_mix1", 485, 175, r, 30, "OSCILLATOR 1")
    K("k_mix2", 485, 233, r, 30, "OSCILLATOR 2")
    K("k_noise", 485, 291, r, -150, "NOISE")

    # UTILITIES : MULT (4 jacks reliés), HIGH PASS, ATTENUATOR
    for i, (px, py) in enumerate(((538, 109), (572, 109), (538, 132), (572, 132))):
        J(f"j_mult{i}", px, py, "")
    silk_line("mult_h1", *P(543, 109), *P(567, 109))
    silk_line("mult_h2", *P(543, 132), *P(567, 132))
    silk_line("mult_v", *P(555, 109), *P(555, 132))
    text("MULT", *P(555, 145), SILK, M["silk"])
    K("k_hpf", 556, 177, r, -60, "HIGH PASS")
    J("j_hpf_in", 538, 214, "INPUT")
    J("j_hpf_out", 572, 214, "OUTPUT", True)
    K("k_att", 556, 262, r, 0, "ATTENUATOR", bipolar=True)
    J("j_att_in", 538, 300, "INPUT")
    J("j_att_out", 572, 300, "OUTPUT", True)

    # FILTER
    J("j_filter_in", 608, 109, "INPUT")
    J("j_filter_out", 703, 109, "OUTPUT", True)
    J("j_envamt_in", 640, 133, "ENV AMT IN")
    J("j_cutoff_in", 678, 133, "CUTOFF IN")
    K("k_cutoff", 657, 175, rb, 40, "CUTOFF", ticks=41,
      labels=["20Hz", "200Hz", "2kHz", "20kHz"], label_size=0.004)
    silk_line("kbd_lien", *P(657, 212), *P(657, 230))
    T("t_kbd", 654, 237, 1, ("1:2", "OFF", "1:1"), "KBD TRACK")
    K("k_envamt", 627, 292, r, 40, "ENVELOPE AMT", bipolar=True)
    K("k_res", 690, 292, r, -60, "RESONANCE")

    # ENVELOPE
    J("j_trig", 788, 109, "TRIGGER IN")
    J("j_env_pos", 756, 133, "+ ENV OUT", True)
    J("j_env_neg", 819, 133, "- ENV OUT", True)
    K("k_attack", 760, 175, r, -120, "ATTACK")
    K("k_decay", 760, 233, r, -40, "DECAY")
    K("k_release", 760, 290, r, -80, "RELEASE")
    fx, fy_top = P(818, 180)
    fader("f_sustain", fx, fy_top, P(818, 277)[1], 0.05, "SUSTAIN")

    # OUTPUT + SPRING REVERB
    J("j_vca_amt", 890, 109, "VCA AMT IN")
    J("j_vca_in", 873, 133, "VCA IN")
    J("j_rev_in", 906, 133, "REVERB IN")
    K("k_volume", 890, 175, r, 60, "VOLUME")
    T("t_vca", 890, 224, 0, ("ENV", "KB RLS", "DRONE"), "VCA MODE")
    K("k_mix", 890, 289, r, -20, "MIX")

    # bandeau du nom : « GRAND » plein, « MOTHERZ » en clair (contour), pas de logo
    (bx0, by), (bx1, _) = P(112, 345), P(923, 345)
    rounded_frame("bandeau", bx1 - bx0, 0.038, 0.004, 0.0008, 0.00005,
                  M["frame"]).location = ((bx0 + bx1) / 2, by, 0)
    gx, gy = P(126, 345)
    grand = text("GRAND", gx, gy, 0.027, M["silk"], align="LEFT")
    bpy.context.view_layer.update()
    mx = gx + grand.dimensions.x + 0.003
    moth = text("MOTHERZ", mx, gy, 0.027, M["silk"], align="LEFT")
    outline_text(moth, 0.00045)
    bpy.context.view_layer.update()
    sx = mx + moth.dimensions.x + 0.012
    text("SEMI-MODULAR", sx, gy + 0.0055, 0.0072, M["silk"], align="LEFT")
    text("ANALOG SYNTHESIZER", sx, gy - 0.0055, 0.0072, M["silk"], align="LEFT")
    return 0.83, P(517.5, 225)


def build_knobs():
    """Planche de comparaison : ancien potard (cannelé, sans capuchon) vs nouveau."""
    panel_box(0.36, 0.24, 0, 0)
    knob("k_nouveau_gros", -0.06, 0.01, 0.026, 40, ticks=41,
         labels=["20Hz", "200Hz", "2kHz", "20kHz"], label="CUTOFF", label_size=0.0075)
    knob("k_nouveau", 0.065, 0.035, 0.02, -60, label="RESONANCE", label_size=0.0065)
    selector("s_nouveau", 0.065, -0.05, 17, [(-50, "TRI"), (-17, "SAW"), (17, "SQR"), (50, "PLS")],
             "WAVEFORM", r=0.012)
    return 0.30, (0, -0.005)


def outline_text(obj, width):
    """Transforme un texte en simple contour (lettres « en clair »)."""
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.convert(target="CURVE")
    obj.data.fill_mode = "NONE"
    obj.data.bevel_depth = width
    obj.scale.z = 0.25


def panel_box(w, h, x, y):
    """Plaque du panneau, échelle appliquée (la texture d'acier est en 1/mètre)."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, -0.002))
    obj = bpy.context.object
    obj.name = "panneau"
    obj.scale = (w, h, 0.004)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return link(obj, M["alu"])


M["frame"] = principled("liseret", (0.42, 0.42, 0.41), rough=0.6)
M["spun"] = spun_alu()
M["red_off"] = principled("rouge_eteint", (0.28, 0.02, 0.015), rough=0.25, coat=0.5)



# ---------------------------------------------------------------- lumière studio chaude
def area(name, loc, size, power, color, target=(0, 0, 0)):
    import mathutils
    data = bpy.data.lights.new(name, "AREA")
    data.shape = "RECTANGLE"
    data.size, data.size_y = size
    data.energy = power
    data.color = color
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.location = loc
    direction = mathutils.Vector(target) - mathutils.Vector(loc)
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return obj


def setup_studio(k, center=(0.0, 0.0)):
    """Lumière chaude du haut gauche + reflet doux + contre-jour froid. `k` = taille
    du cadre / 0,34 m ; `center` décale l'éclairage sur l'objet filmé."""
    cx, cy = center

    def at(v):
        return (cx + v[0] * k, cy + v[1] * k, v[2] * k)

    tgt = (cx, cy, 0)
    area("key_chaude", at((-0.32, 0.30, 0.34)), (0.30 * k, 0.30 * k), 3.5 * k * k,
         (1.0, 0.80, 0.60), tgt)
    area("reflet_chaud", at((-0.08, 0.10, 0.85)), (0.70 * k, 0.40 * k),
         (2.6 if PANEL == "alu" else 1.5) * k * k, (1.0, 0.88, 0.74), tgt)
    area("fill_froid", at((0.40, -0.25, 0.40)), (0.30 * k, 0.30 * k), 0.35 * k * k,
         (0.75, 0.85, 1.0), tgt)
    world = bpy.data.worlds.new("monde")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.008, 0.007, 0.006, 1)
    scene.world = world


def setup_render(samples, res_x, res_y):
    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = res_x, res_y
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    try:
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = "AgX - Medium High Contrast"
    except TypeError:
        scene.view_settings.view_transform = "Filmic"
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "METAL"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = True
        scene.cycles.device = "GPU"
    except Exception as e:  # pas de GPU : rendu CPU
        print("GPU indisponible :", e)


def main():
    frame_w, (cam_x, cam_y) = build_full() if LAYOUT == "full" else build_knobs()
    setup_studio(frame_w / 0.34)
    cam_data = bpy.data.cameras.new("cam")
    cam_data.lens = 85
    cam_data.sensor_width = 36
    cam_data.sensor_fit = "HORIZONTAL"
    cam = bpy.data.objects.new("cam", cam_data)
    bpy.context.collection.objects.link(cam)
    dist = frame_w * 85 / 36 * 1.04 + 0.005
    cam.location = (cam_x, cam_y - dist * math.sin(TILT), dist * math.cos(TILT))
    cam.rotation_euler = (TILT, 0, 0)
    scene.camera = cam
    res = (3000, 1100) if LAYOUT == "full" else (3200, 2000)
    samples = 1024 if LAYOUT == "knobs" else 128
    setup_render(64 if PREVIEW else samples, *res)
    if PREVIEW:
        scene.render.resolution_percentage = 50
    out = "render_preview.png" if PREVIEW else f"render_{LAYOUT}_{PANEL}.png"
    scene.render.filepath = os.path.join(HERE, out)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, f"scene_{LAYOUT}.blend"))
    bpy.ops.render.render(write_still=True)
    print("RENDU OK ->", scene.render.filepath)


if __name__ == "__main__":
    main()
