# 光照 before/after 对比：python tools/lighting_compare.py <before> <after> [out]
# 语义：两套 --capture-lighting 输出目录，逐图给亮度/clip/暗部/色温代理/差异，
# 并生成 each-shot 两行四季拼图 + capture.json 的 FPS 表。
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

SEASONS = ["spring", "summer", "autumn", "winter"]


def image_stats(path):
    a = np.asarray(Image.open(path).convert("RGB")).astype(np.float64)
    mean = a.mean(axis=(0, 1))
    mx = a.max(axis=2)
    mn = a.min(axis=2)
    clip = float((mx >= 250).mean() * 100.0)
    dark = float((mx <= 8).mean() * 100.0)
    warm = float(mean[0] - mean[2])
    sat = float((((mx - mn) / np.maximum(mx, 1.0)).mean()) * 100.0)
    return {
        "mean": [round(float(v), 1) for v in mean],
        "clip_pct": round(clip, 2),
        "dark_pct": round(dark, 2),
        "warm_rb": round(warm, 1),
        "sat_pct": round(sat, 1),
    }


def load_pair(before_dir, after_dir, name):
    b = Image.open(os.path.join(before_dir, name)).convert("RGB")
    a = Image.open(os.path.join(after_dir, name)).convert("RGB")
    if b.size != a.size:
        a = a.resize(b.size)
    return b, a


def make_pair(b, a, name, out_dir):
    w, h = 480, 270
    diff = Image.fromarray(
        np.clip(np.abs(np.asarray(a, dtype=np.int16) - np.asarray(b, dtype=np.int16)) * 4, 0, 255).astype(np.uint8)
    )
    canvas = Image.new("RGB", (w * 3, h + 20), (18, 18, 18))
    for i, (img, tag) in enumerate([(b, "BEFORE"), (a, "AFTER"), (diff, "DIFF x4")]):
        im = img.resize((w, h), Image.LANCZOS)
        canvas.paste(im, (i * w, 20))
    # 逐块画标题，避免覆盖已粘贴图像
    d = ImageDraw.Draw(canvas)
    for i, tag in enumerate(["BEFORE", "AFTER", "DIFF x4"]):
        d.rectangle([i * w, 0, (i + 1) * w, 20], fill=(10, 10, 10))
        d.text((i * w + 6, 4), f"{tag}  {name}", fill=(235, 235, 235))
    canvas.save(os.path.join(out_dir, "pair-" + name))


def make_shot_grid(before_dir, after_dir, shot, names, out_dir):
    w, h = 400, 225
    canvas = Image.new("RGB", (w * 4, h * 2 + 22), (18, 18, 18))
    d = ImageDraw.Draw(canvas)
    d.text((6, 5), f"{shot}: top = before, bottom = after", fill=(235, 235, 235))
    for col, season in enumerate(SEASONS):
        name = f"{shot}-{season}.png"
        if not (os.path.exists(os.path.join(before_dir, name)) and os.path.exists(os.path.join(after_dir, name))):
            continue
        b, a = load_pair(before_dir, after_dir, name)
        canvas.paste(b.resize((w, h), Image.LANCZOS), (col * w, 22))
        canvas.paste(a.resize((w, h), Image.LANCZOS), (col * w, 22 + h))
        d.text((col * w + 6, 24), season, fill=(255, 255, 255))
        d.text((col * w + 6, 24 + h), season, fill=(255, 255, 255))
    canvas.save(os.path.join(out_dir, f"compare-{shot}.png"))


def fps_table(before_dir, after_dir):
    bp = os.path.join(before_dir, "capture.json")
    ap = os.path.join(after_dir, "capture.json")
    if not (os.path.exists(bp) and os.path.exists(ap)):
        return []
    b = {(i["shot"], i["season"]): i.get("fps") for i in json.load(open(bp))["images"]}
    a = {(i["shot"], i["season"]): i.get("fps") for i in json.load(open(ap))["images"]}
    rows = []
    for shot in ["sun-wide", "shade-wide", "leaf-backlit", "ground"]:
        for si, season in enumerate(SEASONS):
            bf, af = b.get((shot, si)), a.get((shot, si))
            if bf is None or af is None:
                continue
            rows.append((shot, season, round(bf, 1), round(af, 1), round((af / bf - 1.0) * 100.0, 1)))
    return rows


def main():
    if len(sys.argv) < 3:
        print("usage: python tools/lighting_compare.py <before_dir> <after_dir> [out_dir]")
        return 2
    before_dir, after_dir = sys.argv[1], sys.argv[2]
    out_dir = sys.argv[3] if len(sys.argv) > 3 else os.path.join(after_dir, "compare")
    os.makedirs(out_dir, exist_ok=True)

    names = sorted(
        f for f in os.listdir(before_dir)
        if f.endswith(".png") and os.path.exists(os.path.join(after_dir, f))
    )
    if not names:
        print("no common PNGs found")
        return 1

    rows = []
    for name in names:
        b, a = load_pair(before_dir, after_dir, name)
        ba = np.asarray(b, dtype=np.float64)
        aa = np.asarray(a, dtype=np.float64)
        d = np.abs(aa - ba).sum(axis=2)
        changed = float((d > 24).mean() * 100.0)
        sb, sa = image_stats(os.path.join(before_dir, name)), image_stats(os.path.join(after_dir, name))
        rows.append({"file": name, "before": sb, "after": sa,
                     "diff_mean": round(float(d.mean()), 2), "changed_pct": round(changed, 2)})
        make_pair(b, a, name, out_dir)

    shots = sorted(set(n.rsplit("-", 1)[0] for n in names))
    for shot in shots:
        make_shot_grid(before_dir, after_dir, shot, names, out_dir)

    fps = fps_table(before_dir, after_dir)
    with open(os.path.join(out_dir, "lighting_summary.json"), "w", encoding="utf-8") as f:
        json.dump({"images": rows, "fps": [
            {"shot": s, "season": se, "before": bf, "after": af, "delta_pct": dp}
            for (s, se, bf, af, dp) in fps
        ]}, f, ensure_ascii=False, indent=2)

    lines = ["# Lighting before/after summary", "",
             "| image | before mean | after mean | clip% b->a | dark% b->a | warm R-B b->a | diff mean | changed% |",
             "|---|---|---|---|---|---|---|---|"]
    for r in rows:
        b, a = r["before"], r["after"]
        lines.append(
            f"| {r['file']} | {b['mean']} | {a['mean']} | {b['clip_pct']}->{a['clip_pct']} | "
            f"{b['dark_pct']}->{a['dark_pct']} | {b['warm_rb']}->{a['warm_rb']} | {r['diff_mean']} | {r['changed_pct']} |"
        )
    if fps:
        lines += ["", "| shot | season | before FPS | after FPS | delta |", "|---|---|---|---|---|"]
        for s, se, bf, af, dp in fps:
            lines.append(f"| {s} | {se} | {bf} | {af} | {dp:+.1f}% |")
    with open(os.path.join(out_dir, "lighting_summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    print(f"[lighting_compare] {len(rows)} images -> {out_dir}")
    for r in rows:
        b, a = r["before"], r["after"]
        print(f"  {r['file']}: mean {b['mean']} -> {a['mean']}, "
              f"clip {b['clip_pct']}% -> {a['clip_pct']}%, warm {b['warm_rb']} -> {a['warm_rb']}, "
              f"diff {r['diff_mean']}, changed {r['changed_pct']}%")
    if fps:
        print("[lighting_compare] FPS (median frame):")
        for s, se, bf, af, dp in fps:
            print(f"  {s:12s} {se:7s} {bf:7.1f} -> {af:7.1f} ({dp:+.1f}%)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
