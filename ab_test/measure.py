#!/usr/bin/env python3
"""Compare A/B capture pairs and write diff + metrics.

Usage:
  python3 measure.py                 # run every case in cases.json
  python3 measure.py iter_001/calib/A.png iter_001/calib/B.png out_dir

Each case is {"name": ..., "a": path, "b": path, "mask": "white"|"none"}.
Captures are made from Resolume monitor with transport paused (see LOG.md).
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent


def white_mask(img):
    mx = img.max(axis=2)
    mn = img.min(axis=2)
    return (mn > 170) & ((mx - mn) < 40)


def compare(a_path, b_path, out_dir, mask_mode="white"):
    a = np.asarray(Image.open(a_path).convert("RGB"), dtype=np.int16)
    b = np.asarray(Image.open(b_path).convert("RGB"), dtype=np.int16)
    if a.shape != b.shape:
        raise SystemExit(f"size mismatch: {a.shape} vs {b.shape}")
    d = np.abs(a - b)
    dm = d.max(axis=2)
    m = white_mask(a) | white_mask(b) if mask_mode == "white" else np.zeros(dm.shape, bool)
    metrics = {
        "shape": list(a.shape),
        "mask": mask_mode,
        "mean": float(d.mean()),
        "max": int(d.max()),
        "frac_gt8": float((dm > 8).mean()),
        "masked_frac": float(m.mean()),
        "masked_mean": float(d[~m].mean()) if (~m).any() else 0.0,
        "masked_frac_gt8": float((dm[~m] > 8).mean()) if (~m).any() else 0.0,
        "masked_max": int(dm[~m].max()) if (~m).any() else 0,
    }
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.clip(d * 10, 0, 255).astype(np.uint8)).save(out_dir / "diff.png")
    (out_dir / "metrics.json").write_text(json.dumps(metrics, indent=1))
    return metrics


def main():
    if len(sys.argv) == 4:
        print(json.dumps(compare(sys.argv[1], sys.argv[2], sys.argv[3]), indent=1))
        return
    cases = json.loads((HERE / "cases.json").read_text())
    rows = []
    for c in cases:
        out = HERE / c.get("out", f"cases/{c['name']}")
        m = compare(HERE / c["a"], HERE / c["b"], HERE / "cases" / c["name"], c.get("mask", "white"))
        rows.append((c["name"], m))
        print(f"{c['name']:22s} mean={m['mean']:7.3f} masked_mean={m['masked_mean']:7.3f} "
              f"masked>8={m['masked_frac_gt8']*100:5.2f}% max={m['masked_max']}")
    (HERE / "cases" / "summary.json").write_text(json.dumps(dict(rows), indent=1))
    print(f"\n{len(rows)} cases -> {HERE / 'cases'}")


if __name__ == "__main__":
    main()
