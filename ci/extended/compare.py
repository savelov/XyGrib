#!/usr/bin/env python3
"""Compare XyGrib self-test reports from several platforms.

usage: compare.py <reports dir> <output dir>

<reports dir> holds one folder per platform (e.g. selftest-linux-x86_64/),
each with the report.json and files that `XyGrib -selftest:<dir>` wrote.
Writes summary.md (also appended to $GITHUB_STEP_SUMMARY when set) and
image differences to <output dir>. Exit code 1 when a platform fails a
check or differs where all platforms must agree.
"""
import json
import os
import sys

import numpy as np
from PIL import Image

REFERENCE = "linux-x86_64"      # images and values are compared against it
PIXEL_TOLERANCE = 24            # per channel, 0-255
TEXT_BOXES = [(0, 64, 0, 260), (-22, None, 0, None)]   # rows, columns
MAX_DIFF_FRACTION = 0.003       # of the pixels, for the map without text


def load(reports_dir):
    reports = {}
    for name in sorted(os.listdir(reports_dir)):
        path = os.path.join(reports_dir, name, "report.json")
        if os.path.isfile(path):
            platform = name.removeprefix("selftest-")
            with open(path, encoding="utf-8") as f:
                reports[platform] = (json.load(f), os.path.join(reports_dir, name))
    return reports


def get(report, path, default=None):
    node = report
    for key in path.split("."):
        if not isinstance(node, dict) or key not in node:
            return default
        node = node[key]
    return node


def image_diff(a_path, b_path, out_path):
    if not (os.path.isfile(a_path) and os.path.isfile(b_path)):
        return None
    a = np.asarray(Image.open(a_path).convert("RGB"), dtype=np.int16)
    b = np.asarray(Image.open(b_path).convert("RGB"), dtype=np.int16)
    if a.shape != b.shape:
        return {"fraction": 1.0, "note": f"size {b.shape[1]}x{b.shape[0]} vs {a.shape[1]}x{a.shape[0]}"}
    differs = (np.abs(a - b) > PIXEL_TOLERANCE).any(axis=2)
    # The map always carries text boxes (date and layers top left, reference
    # date and "XyGrib" along the bottom); fonts differ between systems, so
    # leave those areas out.
    for top, bottom, left, right in TEXT_BOXES:
        differs[top:bottom, left:right] = False
    fraction = float(differs.mean())
    if fraction > 0:
        vis = (np.asarray(Image.open(b_path).convert("L")) // 3).astype(np.uint8)
        vis = np.stack([vis, vis, vis], axis=2)
        vis[differs] = (255, 0, 0)
        Image.fromarray(vis).save(out_path)
    return {"fraction": fraction}


def main():
    reports_dir, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    reports = load(reports_dir)
    platforms = list(reports)
    if not platforms:
        print("no reports found")
        return 1
    ref = REFERENCE if REFERENCE in reports else platforms[0]
    failures = []
    md = [f"## XyGrib self-test across platforms\n",
          f"Reference for comparisons: **{ref}**\n"]

    def row(label, fn, must=None):
        """fn(report, dir) -> (text, ok); must: None, or 'ok' (each platform
        must pass) or 'same' (all platforms must give the same value)."""
        cells, values = [], {}
        for p in platforms:
            text, ok = fn(*reports[p])
            values[p] = text
            mark = "" if ok is None else (" ✅" if ok else " ❌")
            cells.append(f"{text}{mark}")
            if must == "ok" and ok is False:
                failures.append(f"{p}: {label}: {text}")
        if must == "same" and len(set(values.values())) > 1:
            failures.append(f"{label}: differs between platforms: {values}")
            cells = [c + " ≠" if values[p] != values[ref] else c
                     for c, p in zip(cells, platforms)]
        md.append(f"| {label} | " + " | ".join(cells) + " |")

    md.append("| | " + " | ".join(platforms) + " |")
    md.append("|---|" + "---|" * len(platforms))

    # environment (informational)
    for key, label in [("os", "OS"), ("cpu", "CPU"), ("qtRuntime", "Qt (runtime)"),
                       ("qpaPlatform", "Platform plugin"), ("style", "Widget style"),
                       ("devicePixelRatio", "Device pixel ratio")]:
        row(label, lambda r, d, k=key: (str(get(r, "environment." + k, "?")), None))

    # data and translations
    row("Data folder found", lambda r, d: ("yes" if get(r, "data.dataDirExists") else "no",
                                           bool(get(r, "data.dataDirExists"))), must="ok")
    def files(r, d):
        f = get(r, "data.files", {})
        missing = [k.split("/")[-1] for k, v in f.items() if not v]
        return ("all" if not missing else "missing " + ", ".join(missing), not missing)
    row("Data files", files, must="ok")
    def xytr(r, d):
        t = get(r, "data.xygribTranslations", {})
        bad = [k for k, v in t.items() if not v.get("loaded") or v.get("empty")]
        return (f"{len(t) - len(bad)}/{len(t)}" + (" (" + ", ".join(bad) + " fail)" if bad else ""), not bad)
    row("XyGrib translations", xytr, must="ok")
    def qttr(r, d):
        t = get(r, "data.qtTranslations", {})
        langs = [k for k in ("ru", "fr", "de") if t.get(k)]
        return (", ".join(langs) if langs else "none (standard dialogs in English)", len(langs) == 3)
    row("Qt translations (dialogs)", qttr, must="ok")
    def formats(r, d):
        need = {"png", "jpg", "jpeg", "bmp"}
        have = set(get(r, "data.imageFormats.write", []))
        miss = sorted(need - have)
        return ("png jpg bmp" if not miss else "missing " + " ".join(miss), not miss)
    row("Image formats (save map)", formats, must="ok")

    # TLS
    def tls(r, d):
        text = f"{get(r, 'tls.activeBackend', '?')} {get(r, 'tls.libraryVersion', '')}".strip()
        f = get(r, "tls.libraryFile")
        if f:   # Linux: where the loaded libssl comes from
            text += " (bundled)" if ("appimage" in f.lower() or "/.mount_" in f) else f" (system {f})"
        return (text, bool(get(r, "tls.supportsSsl")))
    row("TLS available", tls, must="ok")

    # GRIB decoding: identical values everywhere
    row("Test GRIB opened", lambda r, d: (
        f"{get(r, 'grib.records', 0)} records, {len(get(r, 'grib.dates', []))} dates, "
        f"{len(get(r, 'grib.fields', []))} fields",
        bool(get(r, "grib.ok")) and bool(get(r, "grib.openedInWindow"))), must="ok")
    def values(r, d):
        v = get(r, "grib.values", {})
        refv = get(reports[ref][0], "grib.values", {})
        diffs = []
        for field, per_date in refv.items():
            mine = v.get(field)
            if mine is None:
                diffs.append(field + " missing")
                continue
            for a_d, b_d in zip(per_date, mine):
                for a, b in zip(a_d, b_d):
                    if a == b:
                        continue
                    try:
                        # values are written with 7 significant digits
                        if abs(float(a) - float(b)) <= 2e-6 * max(1.0, abs(float(a))):
                            continue
                    except ValueError:
                        pass
                    diffs.append(f"{field}: {a} vs {b}")
        n = sum(len(x) * len(x[0]) for x in v.values() if x)
        return (f"{n} values match" if not diffs else f"{len(diffs)} differ: " + "; ".join(diffs[:3]),
                not diffs)
    row("GRIB values at 3 points", values, must="ok")

    # meteotable: same cells
    def meteotable(r, d):
        cells = get(r, "meteotable.cells", [])
        refc = get(reports[ref][0], "meteotable.cells", [])
        if not cells:
            return ("not created", False)
        diff = [c for c in cells if c not in refc] + [c for c in refc if c not in cells]
        return (f"{len(cells)} cells" + ("" if not diff else f", {len(diff)} differ (e.g. {diff[0]})"),
                not diff)
    row("Meteotable contents", meteotable, must="ok")

    # map images
    def render(r, d, name):
        if not get(r, "render.ok"):
            return ("not rendered", False)
        if d == reports[ref][1]:
            return ("reference", True)
        res = image_diff(os.path.join(reports[ref][1], name), os.path.join(d, name),
                         os.path.join(out_dir, f"diff_{os.path.basename(d)}_{name}"))
        if res is None:
            return ("missing", False)
        ok = res["fraction"] <= MAX_DIFF_FRACTION
        return (f"{100 * res['fraction']:.2f} % pixels differ" + (f" ({res['note']})" if "note" in res else ""), ok)
    row("Map without text vs reference", lambda r, d: render(r, d, "map_notext.png"), must="ok")
    row("Map with labels vs reference (fonts)", lambda r, d: render(r, d, "map_full.png")[:1] + (None,))

    # downloads
    for model in ["GFS", "ICON-EU", "ICON", "ECMWF"]:
        def dl(r, d, m=model):
            x = get(r, f"downloads.{m}")
            if not x:
                return ("not run", False)
            if not x.get("ok"):
                return ("FAILED: " + x.get("error", "?"), False)
            g = x.get("grib", {})
            return (f"{x.get('bytes', 0) // 1024} KB, {len(g.get('fields', []))} fields, "
                    f"{len(g.get('dates', []))} dates, {x.get('seconds', '?')} s", True)
        row(f"Download {model}", dl, must="ok")
    # the same request must give the same set of fields on every platform
    sets = {p: tuple(tuple(sorted(get(reports[p][0], f"downloads.{m}.grib.fields", [])))
                     for m in ["GFS", "ICON-EU", "ICON", "ECMWF"]) for p in platforms}
    if len(set(sets.values())) > 1:
        failures.append(f"downloaded fields differ between platforms: {sets}")

    md.append("")
    if failures:
        md.append("### Problems\n")
        md += [f"- {f}" for f in failures]
    else:
        md.append("All platforms pass and agree.")
    text = "\n".join(md) + "\n"
    with open(os.path.join(out_dir, "summary.md"), "w", encoding="utf-8") as f:
        f.write(text)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(text)
    print(text)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
