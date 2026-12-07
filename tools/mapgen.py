#!/usr/bin/env python3
"""
Forlon Hope - map generator.

Builds the province map (assets/map/provinces.png) and the province database
(data/provinces.json) from:
  * a land/sea mask rasterised from a public-domain world GeoJSON
    (Natural Earth derived, downloaded on first run), and
  * the seed tables tools/province_seeds.csv and tools/sea_seeds.csv.

Every land pixel is assigned to the nearest land seed (in a noise-warped space
so borders look organic), every sea pixel to the nearest sea seed.  Land far
away from every seed becomes impassable wasteland.

Encoding of provinces.png (RGBA8):
    R = id & 0xFF, G = id >> 8, B = kind (0 land, 1 sea, 2 wasteland), A = 255
Wasteland pixels carry id 0xFFFF.

Usage:  python3 tools/mapgen.py            (needs numpy, scipy, pillow)
"""
import csv
import json
import math
import os
import sys
import urllib.request

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.spatial import cKDTree

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS = os.path.join(ROOT, "tools")
GEOJSON_URL = "https://raw.githubusercontent.com/johan/world.geo.json/master/countries.geo.json"
GEOJSON_CACHE = os.path.join(TOOLS, ".cache", "countries.geo.json")

# ---- projection (must match src/world/Projection.h) -------------------------
MAP_W, MAP_H = 2224, 2112
LON0, LAT0 = -11.5, 66.0          # top-left corner
PX_PER_LAT = 56.25                # pixels per degree latitude
PX_PER_LON = PX_PER_LAT * math.cos(math.radians(50.0))

WASTE_DIST = 140.0                # land further than this from any seed -> wasteland
WARP_AMPLITUDE = 11.0
DESERT_WASTE_DIST = 72.0

DEFAULT_RELIGION = {
    "french": "catholic", "flemish": "catholic", "north_italian": "catholic",
    "south_italian": "catholic", "spanish": "catholic", "catalan": "catholic",
    "portuguese": "catholic", "irish": "catholic", "polish": "catholic",
    "czech": "catholic", "slovak": "catholic", "hungarian": "catholic",
    "croatian": "catholic", "slovene": "catholic", "south_german": "catholic",
    "north_german": "protestant", "english": "protestant", "scottish": "protestant",
    "dutch": "protestant", "danish": "protestant", "norwegian": "protestant",
    "swedish": "protestant", "finnish": "protestant", "baltic": "protestant",
    "russian": "orthodox", "ruthenian": "orthodox", "serbian": "orthodox",
    "romanian": "orthodox", "bulgarian": "orthodox", "greek": "orthodox",
    "georgian": "orthodox", "armenian": "orthodox",
    "turkish": "sunni", "arab": "sunni", "tatar": "sunni", "bosniak": "sunni",
    "albanian": "sunni", "kurdish": "sunni",
    "circassian": "sunni", "azeri": "shia", "persian": "shia", "egyptian": "sunni",
}


def project(lon, lat):
    return (lon - LON0) * PX_PER_LON, (LAT0 - lat) * PX_PER_LAT


def read_csv(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for row in csv.reader(f):
            if not row or row[0].strip().startswith("#"):
                continue
            rows.append([c.strip() for c in row])
    return rows


def load_geojson():
    if not os.path.exists(GEOJSON_CACHE):
        os.makedirs(os.path.dirname(GEOJSON_CACHE), exist_ok=True)
        print("downloading", GEOJSON_URL)
        urllib.request.urlretrieve(GEOJSON_URL, GEOJSON_CACHE)
    with open(GEOJSON_CACHE, encoding="utf-8") as f:
        return json.load(f)


def rasterize_land(geo, ss=2):
    img = Image.new("L", (MAP_W * ss, MAP_H * ss), 0)
    draw = ImageDraw.Draw(img)

    def ring(coords):
        pts = []
        for lon, lat in coords:
            x, y = project(lon, lat)
            pts.append((x * ss, y * ss))
        return pts

    for feat in geo["features"]:
        g = feat["geometry"]
        polys = g["coordinates"] if g["type"] == "MultiPolygon" else [g["coordinates"]]
        for poly in polys:
            draw.polygon(ring(poly[0]), fill=255)
            for hole in poly[1:]:
                draw.polygon(ring(hole), fill=0)
    img = img.resize((MAP_W, MAP_H), Image.LANCZOS)
    return np.asarray(img) > 127


def smooth_noise(shape, cell, rng):
    gh, gw = shape[0] // cell + 3, shape[1] // cell + 3
    grid = rng.standard_normal((gh, gw)).astype(np.float32)
    img = Image.fromarray(grid, mode="F").resize((gw * cell, gh * cell), Image.BICUBIC)
    return np.asarray(img)[: shape[0], : shape[1]]


def fractal_noise(shape, rng):
    n = np.zeros(shape, np.float32)
    amp, total = 1.0, 0.0
    for cell in (96, 48, 24, 12):
        n += amp * smooth_noise(shape, cell, rng)
        total += amp
        amp *= 0.55
    return n / total


def main():
    rng = np.random.default_rng(1805)
    land_rows = read_csv(os.path.join(TOOLS, "province_seeds.csv"))
    sea_rows = read_csv(os.path.join(TOOLS, "sea_seeds.csv"))

    land = rasterize_land(load_geojson())
    # make sure every land seed actually sits on land (tiny islands)
    for r in land_rows:
        x, y = project(float(r[1]), float(r[2]))
        xi, yi = int(round(x)), int(round(y))
        if not land[yi, xi]:
            # island missing from the low-resolution coastline: stamp a disc
            rad = 16 if r[0] == "Palma" else 7
            yy0, xx0 = np.ogrid[-rad:rad + 1, -rad:rad + 1]
            disc = (xx0 * xx0 + (yy0 * yy0) * 1.6) <= rad * rad
            land[yi - rad: yi + rad + 1, xi - rad: xi + rad + 1] |= disc
        land[max(0, yi - 2): yi + 3, max(0, xi - 2): xi + 3] = True

    H, W = land.shape
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    wx = xx + WARP_AMPLITUDE * fractal_noise((H, W), rng)
    wy = yy + WARP_AMPLITUDE * fractal_noise((H, W), rng)

    land_pts = np.array([project(float(r[1]), float(r[2])) for r in land_rows], np.float32)
    sea_pts = np.array([project(float(r[1]), float(r[2])) for r in sea_rows], np.float32)
    L, S = len(land_pts), len(sea_pts)
    print(f"{L} land provinces, {S} sea zones")

    ids = np.full((H, W), 0xFFFF, np.int32)
    kind = np.full((H, W), 2, np.uint8)

    lm = land
    d, idx = cKDTree(land_pts).query(np.stack([wx[lm], wy[lm]], 1), workers=-1)
    # deserts (south of 35N) turn to wasteland much closer to the seeds
    desert_y = (LAT0 - 35.0) * PX_PER_LAT
    thr = np.where(yy[lm] > desert_y, DESERT_WASTE_DIST, WASTE_DIST)
    li = np.where(d < thr, idx, 0xFFFF)
    ids[lm] = li
    kind[lm] = np.where(d < thr, 0, 2)

    sm = ~land
    _, sidx = cKDTree(sea_pts).query(np.stack([wx[sm], wy[sm]], 1), workers=-1)
    ids[sm] = L + sidx
    kind[sm] = 1

    # ---- cleanup: move detached fragments of a land province to its neighbour
    objs = ndimage.find_objects(np.where(kind == 0, ids + 1, 0))
    moved = 0
    for pid, sl in enumerate(objs):
        if sl is None:
            continue
        y0, y1 = max(0, sl[0].start - 1), min(H, sl[0].stop + 1)
        x0, x1 = max(0, sl[1].start - 1), min(W, sl[1].stop + 1)
        sub = ids[y0:y1, x0:x1]
        mask = (sub == pid) & (kind[y0:y1, x0:x1] == 0)
        lab, n = ndimage.label(mask)
        if n <= 1:
            continue
        sizes = ndimage.sum(mask, lab, range(1, n + 1))
        keep = int(np.argmax(sizes)) + 1
        for c in range(1, n + 1):
            if c == keep:
                continue
            comp = lab == c
            ring = ndimage.binary_dilation(comp) & ~comp
            neigh = sub[ring]
            kk = kind[y0:y1, x0:x1][ring]
            neigh = neigh[(kk == 0) & (neigh != pid)]
            if len(neigh) == 0:
                continue  # an island: keep it
            vals, cnt = np.unique(neigh, return_counts=True)
            sub[comp] = vals[np.argmax(cnt)]
            moved += 1
    print("fragments merged:", moved)

    # ---- write image
    rgba = np.zeros((H, W, 4), np.uint8)
    rgba[..., 0] = ids & 0xFF
    rgba[..., 1] = (ids >> 8) & 0xFF
    rgba[..., 2] = kind
    rgba[..., 3] = 255
    out_png = os.path.join(ROOT, "assets", "map", "provinces.png")
    Image.fromarray(rgba, "RGBA").save(out_png, optimize=True)

    # ---- write database
    counts = np.bincount(ids[kind != 2].ravel(), minlength=L + S)
    provinces = []
    for i, r in enumerate(land_rows):
        name, lon, lat, owner, terrain, culture, pop, res = r[:8]
        religion = r[8] if len(r) > 8 and r[8] else DEFAULT_RELIGION.get(culture, "catholic")
        x, y = project(float(lon), float(lat))
        if counts[i] == 0:
            print("WARNING: province without pixels:", name)
        provinces.append({
            "id": i, "name": name, "sea": False, "x": round(x, 1), "y": round(y, 1),
            "owner": owner, "terrain": terrain, "culture": culture, "religion": religion,
            "population": int(float(pop) * 1000), "resource": res, "pixels": int(counts[i]),
        })
    for j, r in enumerate(sea_rows):
        x, y = project(float(r[1]), float(r[2]))
        provinces.append({"id": L + j, "name": r[0], "sea": True,
                          "x": round(x, 1), "y": round(y, 1), "pixels": int(counts[L + j])})
    meta = {"width": W, "height": H, "lon0": LON0, "lat0": LAT0,
            "px_per_lon": PX_PER_LON, "px_per_lat": PX_PER_LAT,
            "land_count": L, "sea_count": S, "provinces": provinces}
    with open(os.path.join(ROOT, "data", "provinces.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, ensure_ascii=False, indent=1)
    small = sorted((counts[i], land_rows[i][0]) for i in range(L))[:8]
    print("smallest provinces:", small)
    print("wrote", out_png)


if __name__ == "__main__":
    sys.exit(main())
