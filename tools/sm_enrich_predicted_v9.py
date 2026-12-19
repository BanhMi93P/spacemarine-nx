#!/usr/bin/env python3
"""Enrich predicted variant lines for Phase 3 GPU specializations.

For each predicted line:
- Keeps the original line.
- Emits a twin with `1403=1` (fltneg: -FLT_MAX from g_UboShared.v[94u].w) when the VS or PS declares
  SPIRV_CROSS_CONSTANT_ID_1403, plus `1300+r=32768` (0x8000, known plain fetch) for each slot r in 8..15
  where the PS declares SPIRV_CROSS_CONSTANT_ID_{1300+r} AND already has bit r set in constant 926.
"""
import argparse
import glob
import os
import re


def scan_declared(glsl_dir):
    decl_1403 = set()
    decl_hi = {}
    for path in glob.glob(os.path.join(glsl_dir, "*.glsl")):
        stem = os.path.basename(path)[:-5]
        txt = open(path, encoding="utf-8").read()
        if "SPIRV_CROSS_CONSTANT_ID_1403" in txt:
            decl_1403.add(stem)
        if stem.startswith("ps_"):
            hi = {int(m) for m in re.findall(r"SPIRV_CROSS_CONSTANT_ID_(130[89]|131[0-5])\b", txt)}
            if hi:
                decl_hi[stem] = hi
    return decl_1403, decl_hi


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--in", dest="inp", required=True)
    ap.add_argument("--glsl", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()

    decl_1403, decl_hi = scan_declared(a.glsl)
    out_lines = []
    seen = set()
    added_1403 = 0
    added_hi = 0

    def add(line):
        if line not in seen:
            seen.add(line)
            out_lines.append(line)

    with open(a.inp, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            add(line)
            toks = line.split()
            if len(toks) < 5 or toks[0] != "vs" or toks[2] != "ps":
                continue
            vs_stem = f"vs_{toks[1].upper()}"
            ps_stem = f"ps_{toks[3].upper()}"
            kv = {}
            for tok in toks[4:]:
                if "=" in tok and not tok.startswith("score="):
                    k, v = tok.split("=", 1)
                    try:
                        kv[int(k)] = int(v)
                    except ValueError:
                        pass
            extra = {}
            if (vs_stem in decl_1403 or ps_stem in decl_1403) and 1403 not in kv:
                extra[1403] = 1
            if ps_stem in decl_hi and 926 in kv:
                mask926 = kv[926]
                for cid in sorted(decl_hi[ps_stem]):
                    r = cid - 1300
                    if ((mask926 >> r) & 1) and cid not in kv:
                        extra[cid] = 32768
            if extra:
                merged = " ".join(toks + [f"{k}={v}" for k, v in sorted(extra.items())])
                add(merged)
                if 1403 in extra:
                    added_1403 += 1
                if any(1308 <= k <= 1315 for k in extra):
                    added_hi += 1

    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out_lines) + "\n")
    print(f"sm_enrich_predicted_v9: {len(out_lines)} lines -> {a.out} (added 1403={added_1403}, added hi_plain={added_hi})")


if __name__ == "__main__":
    main()
