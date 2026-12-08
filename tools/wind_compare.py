import numpy as np, os
from PIL import Image
base = "Demo/realism-snapshots"
d0, d1 = os.path.join(base,"wind-0"), os.path.join(base,"wind-8")
out = os.path.join(base,"wind")
os.makedirs(out, exist_ok=True)
names = sorted(f for f in os.listdir(d0) if f.endswith(".png"))
totals = dict(mean=[], top=[], chg=[], root=[], cx=[])
for f in names:
    a = np.asarray(Image.open(os.path.join(d0,f))).astype(np.float64)
    b = np.asarray(Image.open(os.path.join(d1,f))).astype(np.float64)
    d = np.abs(a-b).sum(axis=2)
    h,w = d.shape
    top = d[:int(h*0.92), :]
    mean_all = d.mean(); mean_top = top.mean()
    mask = d > 24
    chg = mask.mean()*100
    ys, xs = np.where(mask)
    cx = xs.mean() if len(xs) else -1
    cy = ys.mean() if len(ys) else -1
    root = d[int(h*0.9):, int(w*0.40):int(w*0.60)]
    root_mean = root.mean()
    totals["mean"].append(mean_all); totals["top"].append(mean_top); totals["chg"].append(chg); totals["root"].append(root_mean); totals["cx"].append(cx if cx>=0 else 0)
    print(f"{f}: meanΔ={mean_all:6.1f} topΔ={mean_top:6.1f} chg%={chg:5.1f} cx={cx:5.0f} cy={cy:5.0f} rootΔ={root_mean:5.2f}")
print("--- aggregate ---")
for k,v in totals.items():
    print(f"{k}: mean={np.mean(v):.1f} min={np.min(v):.1f} max={np.max(v):.1f}")
for f in ["v4-seed-1234-leaves.png","v4-root-detail.png","v2-seed-2026-leaves.png"]:
    if f not in names: continue
    a = np.asarray(Image.open(os.path.join(d0,f)))
    b = np.asarray(Image.open(os.path.join(d1,f)))
    d = np.abs(a.astype(np.int16)-b.astype(np.int16)).sum(axis=2)
    d = np.clip(d*6,0,255).astype(np.uint8)
    strip = np.vstack([a,b,np.dstack([d,d,d])])
    p = os.path.join(out, f.replace(".png","-wind-compare.png"))
    Image.fromarray(strip).save(p)
    print("saved", p)
