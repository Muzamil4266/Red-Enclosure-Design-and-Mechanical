"""Local self-test. No file is submitted to the Recycle Bin."""
from pathlib import Path
from queue import Queue
from tempfile import TemporaryDirectory
from threading import Event
from types import SimpleNamespace
from PIL import Image, ImageDraw
import _red_workers as native
import verify_duplicate_native
from canvas_graphics_geometry import CanvasGraphicsGeometryMixin
from canvas_graphics_rendering import CanvasGraphicsRenderingMixin
from canvas_mouse_utils import CanvasMouseUtilsMixin


def check(ok, msg):
    if not ok:
        raise RuntimeError(msg)


class Scene(CanvasGraphicsGeometryMixin, CanvasGraphicsRenderingMixin, CanvasMouseUtilsMixin):
    def __init__(self):
        self.canvas = self
        self.data = {1: ("cable_shape", [4,4,70,4]), 2: ("cable_shape", [70,4,70,60]),
                     3: ("box_shape", [30,30,60,30,60,60,30,60])}
        self.live = set()
        self.stroke_w, self.cable_flags, self.image_refs = {}, {}, {}
        self.last_x = self.last_y = 46
        self.eraser_size = 3
        self.removed = []

    def itemcget(self, i, key): return "#bd2730"
    def find_withtag(self, tag): return tuple(i for i,(t,_) in self.data.items() if t==tag)
    def find_overlapping(self, *args): return ()
    def gettags(self, i): return (self.data[i][0],)
    def coords(self, i): return self.data[i][1]
    def remove_item(self, i): self.removed.append(i)
    def pick_picture(self, *args): return None


def main():
    app = Scene()
    check(app.cable_ends(1)==(True,False), "Cable ends")
    check(app.pick_item()==3, "Selection")
    app.erase_at(45,30)
    check(app.removed==[3], "Eraser")
    check(len(app.make_spring_pts(0,0,56,23))==362, "Springs")
    check(len(app.make_circle_pts(0,0,25,25))==72, "Circles")
    check(len(app.make_star_pts(0,0,17,37))==20, "Stars")
    check(all(app.aa_image(i)[0].mode=="RGBA" for i in app.data), "Rendering")
    print("PASS: native canvas, cables, selection, eraser and rendering")
    verify_duplicate_native.main()
    with TemporaryDirectory() as folder:
        base=Path(folder)
        sub=base/"nested"
        sub.mkdir()
        img=Image.new("RGB",(100,80),"white")
        ImageDraw.Draw(img).ellipse((15,12,55,66), fill="green")
        first=base/"image.bmp"
        second=sub/"copy.png"
        img.save(first)
        img.save(second)
        (base/"unreadable.jpg").write_bytes(b"broken")
        ui=SimpleNamespace(cancel=Event(),msg_q=Queue(),selected_folder=folder,
                           supported_extensions=(".bmp",".png",".jpg"))
        native.scan(ui)
        last=ui.msg_q.queue[-1]
        check(last[0]=="groups" and len(last[1])==1 and last[2]==3,"Folder scan")
        row=last[1][0]
        check(Path(row["original"])==first and Path(row["duplicates"][0][0])==second,"Keeper ranking")
        ui.duplicate_groups=last[1]
        # Exercise only the refusal path: the scanned duplicate no longer exists.
        second.rename(sub/"renamed.png")
        native.recycle_selected(ui,[str(second)])
        reply=ui.msg_q.queue[-1]
        check(reply[0]=="del_done" and not reply[1] and len(reply[2])==1,"Stale file check")
        ui.cancel.set()
        count=ui.msg_q.qsize()
        native.scan(ui)
        check(count==ui.msg_q.qsize(),"Cancelled scan")
        print("PASS: recursive scanning, original choice, stale path refusal and cancellation")


if __name__ == "__main__":
    main()
