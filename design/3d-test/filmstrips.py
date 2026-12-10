"""Exporte les visuels de l'interface depuis la scène Blender de scene.py.

Lancer :  /Applications/Blender.app/Contents/MacOS/Blender -b -P design/3d-test/filmstrips.py -- [--quick]
Sortie :  design/ui-assets/  (voir design/3d-test/README.md pour le format)

  - panel_bg@1x.png / @2x       fond : acier, cadres, sérigraphie, jacks (sans pièces mobiles)
  - <pièce>@1x.png / @2x        filmstrips verticaux, image 0 en haut, fond transparent
                                avec l'ombre portée de la pièce (shadow catcher)
  - layout.json                 position de chaque commande dans le repère de Panel.cpp

--quick : peu d'échantillons et peu d'images, pour vérifier le pipeline en 1 minute.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import scene as S  # noqa: E402  (réinitialise Blender et crée les matériaux)
import bpy  # noqa: E402
import numpy as np  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, "..", "ui-assets"))
TMP = os.path.join(OUT, ".frames")
QUICK = "--quick" in sys.argv
SAMPLES = 16 if QUICK else 64

# Repère de Source/UI/Panel.cpp : 1 px photo = 1 mm, photoScale px UI par mm, marge 10 px.
UI_PX_PER_MM = 1180.0 / (925.0 - 110.0)
UI_MARGIN = 10.0
PHOTO_LEFT, PHOTO_TOP = 110.0, 85.0
PANEL_K = 0.83 / 0.34  # même éclairage que le rendu du panneau complet

KNOB_SWEEP = 150  # ± degrés autour de midi


def to_ui(x, y):
    """Mètres de la scène -> pixels UI @1x (repère baseWidth × baseHeight de Panel.cpp)."""
    px = x / S.MM + S.PX0
    py = S.PY0 - y / S.MM
    return (UI_MARGIN + (px - PHOTO_LEFT) * UI_PX_PER_MM,
            UI_MARGIN + (py - PHOTO_TOP) * UI_PX_PER_MM)


def clear_scene():
    for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.curves, bpy.data.lights,
                 bpy.data.cameras):
        for item in list(coll):
            coll.remove(item)


def ortho_camera(center, width_m, height_m, tilt):
    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = max(width_m, height_m)
    cam = bpy.data.objects.new("cam", cam_data)
    bpy.context.collection.objects.link(cam)
    d = 0.5
    cam.location = (center[0], center[1] - d * math.sin(tilt), d * math.cos(tilt))
    cam.rotation_euler = (tilt, 0, 0)
    S.scene.camera = cam


def shadow_catcher():
    bpy.ops.mesh.primitive_plane_add(size=0.3, location=(0, 0, 0))
    bpy.context.object.is_shadow_catcher = True


def render_to(path):
    S.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def load_rgba(path):
    img = bpy.data.images.load(path)
    w, h = img.size
    buf = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(buf)
    bpy.data.images.remove(img)
    return np.flipud(buf.reshape(h, w, 4))  # ligne 0 = haut de l'image


def save_rgba(arr, path):
    h, w, _ = arr.shape
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=True)
    img.pixels.foreach_set(np.flipud(arr).ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def downscale2(arr):
    """@2x -> @1x : moyenne 2×2 en alpha prémultiplié (pas de franges sur les bords)."""
    a = arr[..., 3:4]
    pre = np.concatenate([arr[..., :3] * a, a], axis=2)
    h, w = arr.shape[0] // 2, arr.shape[1] // 2
    pre = pre[:h * 2, :w * 2].reshape(h, 2, w, 2, 4).mean(axis=(1, 3))
    alpha = pre[..., 3:4]
    rgb = np.where(alpha > 1e-6, pre[..., :3] / np.maximum(alpha, 1e-6), 0.0)
    return np.concatenate([rgb, alpha], axis=2)


def strip(name, frame_mm, frames, build):
    """Rend `frames` images carrées de `frame_mm` mm centrées sur la pièce, puis les
    empile verticalement (image 0 en haut). build(i) pose la pièce à l'origine."""
    px2 = int(round(frame_mm * UI_PX_PER_MM * 2 / 2)) * 2  # @2x, pair pour un @1x exact
    S.setup_render(SAMPLES, px2, px2)
    S.scene.render.film_transparent = True
    tiles = []
    for i in range(frames):
        clear_scene()
        S.setup_studio(PANEL_K)
        ortho_camera((0, 0), frame_mm / 1000, frame_mm / 1000, S.TILT)
        shadow_catcher()
        build(i)
        path = os.path.join(TMP, f"{name}_{i:03d}.png")
        render_to(path)
        tiles.append(load_rgba(path))
    full = np.concatenate(tiles, axis=0)
    save_rgba(full, os.path.join(OUT, f"{name}@2x.png"))
    save_rgba(downscale2(full), os.path.join(OUT, f"{name}@1x.png"))
    return {"file": f"{name}@1x.png", "frames": frames, "frame_px_1x": px2 // 2,
            "frame_px_2x": px2, "frame_mm": frame_mm}


def angles(n, lo, hi):
    return [lo + (hi - lo) * i / max(n - 1, 1) for i in range(n)]


def frame_for(entry, strip_info):
    """Image du filmstrip qui correspond à la valeur par défaut de la commande."""
    n = strip_info["frames"]
    kind = entry["type"]
    if kind in ("knob", "selector"):
        lo, hi = strip_info["sweep_deg"]
        t = (entry["default_deg"] - lo) / (hi - lo)
        return min(max(int(round(t * (n - 1))), 0), n - 1)
    if kind == "toggle":
        return entry["default"]
    if kind in ("button", "led"):
        return n - 1 if entry.get("lit", True) else 0
    return 0


def composite_check(layout):
    """Pose chaque pièce sur le fond (@2x) comme le fera l'UI : sert à vérifier
    l'alignement. Sortie : ui-assets/check_composite@2x.png."""
    bg = load_rgba(os.path.join(OUT, "panel_bg@2x.png")).copy()
    ox, oy = layout["panel_bg"]["x"], layout["panel_bg"]["y"]
    cache = {}
    for c in layout["controls"]:
        name = c["strip"]
        if not name:
            continue
        info = layout["strips"][name]
        if name not in cache:
            cache[name] = load_rgba(os.path.join(OUT, f"{name}@2x.png"))
        f = info["frame_px_2x"]
        i = frame_for(c, info)
        tile = cache[name][i * f:(i + 1) * f]
        cy = c["y"]
        if c["type"] == "fader":
            cy = c["bottom_y"] + (c["top_y"] - c["bottom_y"]) * c["default"]
        x0 = int(round((c["x"] - ox) * 2 - f / 2))
        y0 = int(round((cy - oy) * 2 - f / 2))
        ys, xs = slice(max(y0, 0), min(y0 + f, bg.shape[0])), slice(max(x0, 0), min(x0 + f, bg.shape[1]))
        t = tile[ys.start - y0:ys.stop - y0, xs.start - x0:xs.stop - x0]
        a = t[..., 3:4]
        bg[ys, xs, :3] = t[..., :3] * a + bg[ys, xs, :3] * (1 - a)
    save_rgba(bg, os.path.join(OUT, "check_composite@2x.png"))


def main():
    os.makedirs(TMP, exist_ok=True)
    n_knob = 9 if QUICK else 128
    n_sel = 5 if QUICK else 61
    S.PRINT, S.HARDWARE = False, True
    strips = {}

    k_angles = angles(n_knob, -KNOB_SWEEP, KNOB_SWEEP)
    strips["knob"] = strip("knob", 48, n_knob,
                           lambda i: S.knob("k", 0, 0, 0.0108, k_angles[i]))
    strips["knob_big"] = strip("knob_big", 66, n_knob,
                               lambda i: S.knob("k", 0, 0, 0.0158, k_angles[i]))
    s_angles = angles(n_sel, -60, 60)
    strips["selector"] = strip("selector", 40, n_sel,
                               lambda i: S.selector("s", 0, 0, s_angles[i], [], ""))
    strips["toggle"] = strip("toggle", 40, 3,
                             lambda i: S.toggle("t", 0, 0, i, ("", "", ""), ""))
    strips["button"] = strip("button", 40, 2,
                             lambda i: S.red_button("b", 0, 0, "", lit=bool(i)))
    strips["led"] = strip("led", 8.3, 2, lambda i: S.led("l", 0, 0, on=bool(i)))
    strips["fader_cap"] = strip("fader_cap", 40, 1,
                                lambda i: S.fader("f", 0, 0.0001, -0.0001, 0.5, ""))
    strips["knob"]["sweep_deg"] = strips["knob_big"]["sweep_deg"] = [-KNOB_SWEEP, KNOB_SWEEP]
    strips["selector"]["sweep_deg"] = [-60, 60]
    strips["toggle"]["order"] = ["gauche", "centre", "droite"]
    strips["button"]["order"] = ["éteint", "allumé"]
    strips["led"]["order"] = ["éteinte", "allumée"]

    # fond : panneau complet sans pièces mobiles, caméra orthographique de face
    clear_scene()
    S.CONTROLS.clear()
    S.PRINT, S.HARDWARE = True, False
    S.build_full()
    S.setup_studio(PANEL_K)
    w_mm, h_mm = 925.0 - 110.0, 365.0 - 85.0
    cx, cy = S.P((925.0 + 110.0) / 2, (365.0 + 85.0) / 2)
    ortho_camera((cx, cy), w_mm / 1000, h_mm / 1000, 0.0)
    bg_w = int(round(w_mm * UI_PX_PER_MM)) * 2
    bg_h = int(round(h_mm * UI_PX_PER_MM)) * 2
    S.setup_render(32 if QUICK else 128, bg_w, bg_h)
    S.scene.render.film_transparent = False
    bg_path = os.path.join(TMP, "panel_bg.png")
    render_to(bg_path)
    bg = load_rgba(bg_path)
    save_rgba(bg, os.path.join(OUT, "panel_bg@2x.png"))
    save_rgba(downscale2(bg), os.path.join(OUT, "panel_bg@1x.png"))

    def strip_for(kind, info):
        if kind == "knob":
            return "knob_big" if info["radius_mm"] > 13 else "knob"
        return {"selector": "selector", "toggle": "toggle", "button": "button",
                "led": "led", "fader": "fader_cap"}.get(kind)

    controls = []
    for name, kind, x, y, info in S.CONTROLS:
        ux, uy = to_ui(x, y)
        entry = {"name": name, "type": kind, "x": round(ux, 2), "y": round(uy, 2),
                 "strip": strip_for(kind, info)}
        if kind == "fader":
            entry["top_y"] = round(to_ui(x, info.pop("top_y"))[1], 2)
            entry["bottom_y"] = round(to_ui(x, info.pop("bottom_y"))[1], 2)
        entry.update(info)
        controls.append(entry)

    layout = {
        "repere": "pixels UI @1x de Source/UI/Panel.cpp (baseWidth 1200 × baseHeight 580) ; "
                  "x, y = centre de la commande ; dessiner l'image du filmstrip centrée dessus",
        "panel_bg": {"file": "panel_bg@1x.png", "x": UI_MARGIN, "y": UI_MARGIN,
                     "w": bg_w // 2, "h": bg_h // 2},
        "strips": strips,
        "controls": controls,
    }
    with open(os.path.join(OUT, "layout.json"), "w") as f:
        json.dump(layout, f, ensure_ascii=False, indent=1)
    composite_check(layout)
    for fname in os.listdir(TMP):
        os.remove(os.path.join(TMP, fname))
    os.rmdir(TMP)
    print("EXPORT OK ->", OUT)


if __name__ == "__main__":
    main()
