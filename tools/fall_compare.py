# 落叶效果量化对比：python tools/fall_compare.py <d0> <d1> [outdir]
# 用法示例：python tools/fall_compare.py Demo/realism-snapshots/wind-8 Demo/realism-snapshots/fall-8 Demo/realism-snapshots/fall
# 语义：d0 = 旧版本（无落叶）风 8 截图（git 已提交的 wind-8），d1 = 新版本同风速截图
#   -> 两者树形/相机/风相位完全一致，差异即「新增的落叶」
import numpy as np, os, sys
from PIL import Image
base = "Demo/realism-snapshots"
d0 = sys.argv[1] if len(sys.argv) > 1 else os.path.join(base, "wind-8")
d1 = sys.argv[2] if len(sys.argv) > 2 else os.path.join(base, "fall-8")
out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(base, "fall")
os.makedirs(out, exist_ok=True)
names = sorted(f for f in os.listdir(d0) if f.endswith(".png"))
totals = dict(mean=[], top=[], chg=[], root=[], cx=[])
for f in names:
    if f not in os.listdir(d1):
        print("skip (missing in d1):", f); continue
    a = np.asarray(Image.open(os.path.join(d0, f))).astype(np.float64)
    b = np.asarray(Image.open(os.path.join(d1, f))).astype(np.float64)
    d = np.abs(a - b).sum(axis=2)
    h, w = d.shape
    top = d[:int(h * 0.92), :]
    mean_all = d.mean(); mean_top = top.mean()
    mask = d > 24
    chg = mask.mean() * 100
    ys, xs = np.where(mask)
    cx = xs.mean() if len(xs) else -1
    cy = ys.mean() if len(ys) else -1
    root = d[int(h * 0.9):, int(w * 0.40):int(w * 0.60)]
    root_mean = root.mean()
    totals["mean"].append(mean_all); totals["top"].append(mean_top)
    totals["chg"].append(chg); totals["root"].append(root_mean)
    totals["cx"].append(cx if cx >= 0 else 0)
    print(f"{f}: meanΔ={mean_all:6.1f} topΔ={mean_top:6.1f} chg%={chg:5.1f} cx={cx:5.0f} cy={cy:5.0f} rootΔ={root_mean:5.2f}")
print("--- aggregate ---")
for k, v in totals.items():
    print(f"{k}: mean={np.mean(v):.1f} min={np.min(v):.1f} max={np.max(v):.1f}")
for f in ["v4-seed-1234-leaves.png", "v4-root-detail.png", "v2-seed-2026-leaves.png"]:
    if f not in names or f not in os.listdir(d1): continue
    a = np.asarray(Image.open(os.path.join(d0, f)))
    b = np.asarray(Image.open(os.path.join(d1, f)))
    d = np.abs(a.astype(np.int16) - b.astype(np.int16)).sum(axis=2)
    d = np.clip(d * 6, 0, 255).astype(np.uint8)
    strip = np.vstack([a, b, np.dstack([d, d, d])])
    p = os.path.join(out, f.replace(".png", "-fall-compare.png"))
    Image.fromarray(strip).save(p)
    print("saved", p)
