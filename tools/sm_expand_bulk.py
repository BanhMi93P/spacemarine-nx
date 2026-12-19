#!/usr/bin/env python3
"""Expand app/src/cpu/hot/localized_bulk.txt from Space Marine PC gameplay profile.

Applies the exact safety filters from tools/switch_hot_bulk.py:
- Keeps all existing entries in localized_bulk.txt untouched.
- Skips tiny leaves (<= 12 guest instructions, no calls/unknowns).
- Skips small functions (< 40 instructions unless >= 50 samples, Port 78 idea 30).
- Skips hooked functions, # out: lines, and any function rejected by localize_native.fits().
- Caps newly added functions to --max-add (default 250) with >= --min-samples (default 10).
"""
import argparse
import collections
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))

import localize_native as ln
import store_cards


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--profile', default=r'W:\temp\build_pc_renut\logs\pc_profile.log')
    ap.add_argument('--min-samples', type=int, default=10)
    ap.add_argument('--max-add', type=int, default=250)
    ap.add_argument('--min-instructions', type=int, default=40)
    ap.add_argument('--small-keep-samples', type=int, default=50)
    ap.add_argument('--tiny', type=int, default=12)
    ap.add_argument('--dry-run', action='store_true')
    args = ap.parse_args()

    bulk_path = ln.BULK
    existing_lines = open(bulk_path, encoding='utf-8').read().splitlines()
    existing = set()
    excluded = set()
    for line in existing_lines:
        m = re.match(r'\s*([0-9A-Fa-f]{8})\b', line)
        if m:
            existing.add(m.group(1).upper())
        m_out = re.match(r'#\s*out:\s*([0-9A-Fa-f]{8})\b', line)
        if m_out:
            excluded.add(m_out.group(1).upper())

    pc_counts = collections.Counter()
    with open(args.profile, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.search(r'renut!(?:__imp__)?sub_([0-9A-Fa-f]{8})\s+x(\d+)', line)
            if m:
                pc_counts['sub_' + m.group(1).upper()] += int(m.group(2))

    index = ln.Index(ln.GEN)
    listed = [e[0] for e in ln.list_entries(ln.LIST)]
    hand = ln.hand_entries()
    hooks = ln.Hooks(listed)
    sizes = ln.addresses(ln.GEN)

    def raw_ok(sub):
        for _, l in index.body(sub):
            l = store_cards.restore_text(l)
            if 'REX_RAW_ADDR(' in l and not (
                ln.RAW_VECTOR_STORE.match(l)
                or ln.RAW_MEMSET.match(l)
                or ln.RAW_LOAD.match(l)
                or (ln.ATOMICS and (ln.ATOMIC_LOAD.match(l) or ln.ATOMIC_CAS.match(l)))
            ):
                return False
        return True

    kept = []
    left = collections.Counter()
    for sub, n in pc_counts.most_common():
        if n < args.min_samples:
            break
        addr = sub[4:].upper()
        if addr in existing:
            left['already_bulk'] += 1
            continue
        if addr in excluded:
            left['excluded_out'] += 1
            continue
        f = index.funcs.get(sub)
        if f is None:
            left['not_gen'] += 1
            continue
        if sub in listed or sub in hand:
            left['already_native'] += 1
            continue
        ins = sizes.get(sub, (0, 0))[1] // 4
        if not f['callees'] and not f['unknown'] and ins <= args.tiny:
            left['tiny_leaf'] += 1
            continue
        if args.min_instructions and ins < args.min_instructions and n < args.small_keep_samples:
            left['small<40'] += 1
            continue
        if hooks.replaced(sub):
            left['hooked'] += 1
            continue
        why = ln.fits(index, hooks, sub)
        if why == 'raw guest access' and raw_ok(sub):
            why = None
        if why:
            left[why.split(':')[0][:32]] += 1
            continue
        kept.append((addr, n, ins, len(f['callees'])))
        if len(kept) >= args.max_add:
            break

    print(f'sm_expand_bulk: existing={len(existing)}, selected={len(kept)} (min_samples={args.min_samples}, max_add={args.max_add})')
    print('sm_expand_bulk: skipped:', ', '.join(f'{k}={v}' for k, v in left.most_common(10)))
    if kept:
        print(f'sm_expand_bulk: top5={kept[:5]}')
        print(f'sm_expand_bulk: last3={kept[-3:]}')

    if args.dry_run or not kept:
        return

    out_lines = [l for l in existing_lines if l.strip()]
    out_lines.append('')
    out_lines.append(
        f'# Added from PC gameplay profile ({os.path.basename(args.profile)}, min_samples={args.min_samples}, cap={args.max_add}):'
    )
    for addr, n, ins, calls in kept:
        out_lines.append(f'{addr} {n} PC gameplay profile samples, {ins} instructions, {calls} direct callees')
    with open(bulk_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out_lines) + '\n')
    print(f'sm_expand_bulk: wrote {len(existing) + len(kept)} total entries to {bulk_path}')


if __name__ == '__main__':
    main()
