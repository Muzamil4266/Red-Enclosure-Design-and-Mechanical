"""UI text helpers and C++ bindings."""
from collections import defaultdict
from _red_workers import (find_candidate_clusters, image_hash, verify_cluster, phash64,
                          pixel_signature, signature_metrics, signatures_match, recycle_file)

FAIL_HINT = ("Common causes: the file is open in another program (photo viewer, OneDrive / Dropbox sync), the drive "
             "has no Recycle Bin (USB stick or network drive), or the Recycle Bin is switched off for that drive. "
             "The app never deletes permanently, so those files were left where they are.")


def summarize_failures(failed, limit=3):
    """[(path, reason)] -> short readable text, grouped by reason."""
    by = defaultdict(list)
    for p, why in failed:
        by[why].append(p)
    lines = []
    for why, ps in sorted(by.items(), key=lambda kv: -len(kv[1]))[:limit]:
        lines.append(f"- {len(ps)} file(s): {why}\n    e.g. {ps[0]}")
    if len(by) > limit:
        lines.append(f"- ... and {len(by) - limit} other reason(s) (listed in the console)")
    return "\n".join(lines)


def short_name(name, limit):
    if len(name) <= limit:
        return name
    keep = max(4, limit // 2 - 1)
    return name[:keep] + "…" + name[-keep:]


def fmt_res(px):
    return f"{px / 1_000_000:.1f} MP" if px else "N/A"
