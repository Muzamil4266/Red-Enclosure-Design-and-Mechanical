"""Offline detector checks. Creates only temporary test images."""
from pathlib import Path
import tempfile
import threading
from PIL import Image, ImageDraw
import duplicate_native as d


def require(condition, label):
    if not condition:
        raise RuntimeError("Duplicate detector check failed: "+label)


def main():
    cancel=threading.Event()
    with tempfile.TemporaryDirectory() as folder:
        a,b,c,edited=[Path(folder)/s for s in ("original.png","copy.bmp","transparent.png","edited.png")]
        im=Image.new("RGB",(384,512),"white")
        draw=ImageDraw.Draw(im)
        draw.rectangle((10,15,170,300),fill="navy")
        draw.ellipse((209,115,326,377),fill="orange")
        im.save(a)
        im.save(b)
        alpha=im.convert("RGBA")
        ImageDraw.Draw(alpha).rectangle((300,450,350,500),fill=(0,0,0,0))
        alpha.save(c)
        draw.rectangle((40,60,160,260),fill="yellow")
        im.save(edited)
        values={p:d.image_hash(p) for p in (a,b,c)}
        require(len(set(values.values()))==1, "RGB, BMP and alpha hashes")
        require(d.find_candidate_clusters(values,cancel)==[[a,b,c]], "grouping")
        require(d.find_candidate_clusters({0:0,1:63,2:2**64-1},cancel)==[[0,1]], "six-bit distance")
        require(d.find_candidate_clusters({0:0,1:127},cancel)==[], "seven-bit distance")
        s=d.pixel_signature(a)
        require(d.signature_metrics(s,d.pixel_signature(c))==(0,0,0,0), "alpha composite")
        require(not d.signatures_match(s,d.pixel_signature(edited)), "changed pixels")
        groups=d.verify_cluster([a,b,c,edited],cancel)
        require(len(groups)==1 and groups[0]["original"]==b and
                {p for p,_ in groups[0]["duplicates"]}=={a,c}, "best original and verification")
        cancel.set()
        require(not d.find_candidate_clusters(values,cancel) and not d.verify_cluster([a,b],cancel),"cancel")
    print("PASS: C++ image detector loaded, grouped copies, kept the higher-scoring file and excluded edits.")


if __name__=="__main__":
    main()
