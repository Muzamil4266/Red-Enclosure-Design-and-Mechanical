"""verify_ocr.py - quick check of the native OCR engine.

Run from the project folder (next to ocr_workers.py):
    python verify_ocr.py                      -> synthetic test page (known text)
    python verify_ocr.py page1.png page2.jpg  -> your own pages (prints the text for you to read)
Prints speed, peak RAM and, for the synthetic page, exact lines vs ground truth.
"""
import os
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ocr_workers as W                       # noqa: E402
from ocr_support import _bench_image          # noqa: E402

PASS_EXACT = 0.95


def peak_mb():
    try:
        import psutil
        mi = psutil.Process().memory_info()
        return getattr(mi, "peak_wset", mi.rss) / 1048576.0
    except Exception:
        return -1.0


def main():
    files = [os.path.abspath(a) for a in sys.argv[1:]]
    truth = None
    if not files:
        p = os.path.join(tempfile.gettempdir(), "re_ocr_test_page.png")
        _bench_image().save(p)
        files = [p]
        words = ("the beggar was shaking out his upper cloth and tightening his dhoti he raised his eyes and "
                 "looked fearfully at the road gleaming in the afternoon heat needs something on his feet").split()
        truth = [" ".join(words[(3 * i + k) % len(words)] for k in range(11)) for i in range(40)]
    try:
        t0 = time.perf_counter()
        eng, _ = W._build_native()
        load = time.perf_counter() - t0
    except Exception as e:
        print(f"FAIL: native engine did not start: {e}")
        return 1
    texts, times = {}, []
    for f in files:
        t = time.perf_counter()
        r = eng.predict(f)
        times.append(time.perf_counter() - t)
        texts[f] = "\n".join(r[0]["rec_texts"]) if r else ""
    print(f"[native] load+warmup {load:.1f}s | per page {sum(times) / len(times):.2f}s | peak RAM {peak_mb():.0f} MB")
    if truth:
        exp = {e.replace(" ", "").lower() for e in truth}
        lines = [l for l in texts[files[0]].split("\n") if l.strip()]
        ok = sum(1 for l in lines if l.replace(" ", "").lower() in exp)
        ratio = ok / max(1, len(lines))
        print(f"exact lines vs ground truth: {ok}/{len(lines)}")
        print("PASS" if ratio >= PASS_EXACT else "CHECK - lines differ")
    else:
        for f in files:
            print(f"\n--- {os.path.basename(f)} ---\n{texts[f][:600]}")
        print("\nRead the text above and compare with your page by eye.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
