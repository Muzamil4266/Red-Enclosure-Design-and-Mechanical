import math
import red_native as _red
from tkinter import filedialog
from PIL import Image, ImageColor, ImageDraw, ImageGrab, ImageTk

AA = 4

class CanvasGraphicsRenderingMixin:

  def wire_image(self, item):
    return _red.wire_image(self, item)

  def refresh_cables(self):
    _red.redraw(self, False)


  def aa_image(self, item):
    return _red.aa_image(self, item)

  def aa_render(self, item):
    c = self.canvas
    if not c.type(item) or self._skip_aa:
      return
    res = self.aa_image(item)
    if res is None:
      aid = self.aa_ids.get(item)
      if aid:
        c.itemconfig(aid, state="hidden")
      c.itemconfig(item, state="normal", width=max(1, self.stroke_w.get(item, 1.0)))
      return
    img, x0, y0 = res
    tk_img = ImageTk.PhotoImage(img)
    aid = self.aa_ids.get(item)
    if aid is None or not c.type(aid):
      if aid is not None:
        try:
          c.delete(aid)
        except Exception:
          pass
      aid = c.create_image(x0, y0, image=tk_img, anchor="nw", tags="aa", state="normal")
      self.aa_ids[item] = aid
    else:
      c.coords(aid, x0, y0)
      c.itemconfig(aid, image=tk_img, state="normal")
    self.aa_tk[item] = tk_img
    c.itemconfig(item, state="hidden")

  def aa_live(self, item):
    c = self.canvas
    if item in self.live or not c.type(item):
      return
    self.live.add(item)
    c.itemconfig(item, state="normal", width=self.stroke_w.get(item, 1.0))
    aid = self.aa_ids.get(item)
    if aid:
      c.itemconfig(aid, state="hidden")

  def aa_finish(self):
    for i in list(self.live):
      self.aa_render(i)
    self.live.clear()

  def aa_all(self):
    _red.redraw(self, True)


  def schedule_aa_all(self):
    if self._aa_job:
      self.after_cancel(self._aa_job)
    self._aa_job = self.after(150, self.aa_all)

  def draw_frame(self, pts):
    cx = sum(p[0] for p in pts) / len(pts)
    cy = sum(p[1] for p in pts) / len(pts)
    frame = []
    for px, py in pts:
      d = math.hypot(px - cx, py - cy) or 1
      frame.append((px + (px - cx) / d * 7, py + (py - cy) / d * 7))
    self.canvas.create_polygon(*[v for p in frame for v in p], outline="white", fill="", dash=(4, 3),
                               state="disabled", tags="handle")
    return frame

  def draw_handle(self, x, y, icon, name, r=13):
    tags = ("handle", name)
    self.canvas.create_oval(x - r, y - r, x + r, y + r, fill="white", outline="#888888", tags=tags)
    self.canvas.create_text(x, y, text=icon, fill="#222222", font=("Arial", 12 if r > 10 else 9, "bold"), tags=tags)

  def show_handles(self):
    self.canvas.delete("handle")
    item = self.selected_item
    
    if self.is_picture(item):
      self.draw_picture_handles(item)
      return

    if not item or not (item in self.image_refs or self.is_shape(item)):
      return

    mid = lambda a, b: ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)

    if item in self.image_refs:
      F = self.draw_frame([self.corner_point(item, sx, sy) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
      self.draw_handle(*F[0], "×", "delete")
      self.draw_handle(*F[1], "↻", "img_rotate")
      self.draw_handle(*F[3], "↙", "cropBL")
      self.draw_handle(*F[2], "↘", "cropBR")
      self.draw_handle(*mid(F[0], F[3]), "↔", "cropL", 9)
      self.draw_handle(*mid(F[1], F[2]), "↔", "cropR", 9)
      self.draw_handle(*mid(F[0], F[1]), "↕", "cropT", 9)
      self.draw_handle(*mid(F[3], F[2]), "↕", "cropB", 9)
      tm, cc = mid(F[0], F[1]), mid(F[0], F[2])
      dd = math.hypot(tm[0] - cc[0], tm[1] - cc[1]) or 1
      self.draw_handle(tm[0] + (tm[0] - cc[0]) / dd * 24, tm[1] + (tm[1] - cc[1]) / dd * 24, "💾", "save", 9)

      mr, mb = mid(F[1], F[2]), mid(F[3], F[2])
      dr = math.hypot(mr[0] - cc[0], mr[1] - cc[1]) or 1
      db = math.hypot(mb[0] - cc[0], mb[1] - cc[1]) or 1
      self.draw_handle(mr[0] + (mr[0] - cc[0]) / dr * 24, mr[1] + (mr[1] - cc[1]) / dr * 24, "⇔", "stretchH", 9)
      self.draw_handle(mb[0] + (mb[0] - cc[0]) / db * 24, mb[1] + (mb[1] - cc[1]) / db * 24, "⇕", "stretchV", 9)

      ref = self.image_refs[item]
      comp_name = ref.get("path", "Component")
      bx, by = mid(F[3], F[2])
      text_tags = ("handle", "component_name_label")
      self.canvas.create_text(bx + 1, by + 41, text=comp_name, anchor="n", font=("Arial", 11, "bold"), fill="#000000", tags=text_tags)
      self.canvas.create_text(bx, by + 40, text=comp_name, anchor="n", font=("Arial", 11, "bold"), fill="#f1c40f", tags=text_tags)

    elif self.is_box(item) or self.is_star(item):
      pts = self.box_pts(item)
      if not pts:
        return
      xs, ys = [p[0] for p in pts], [p[1] for p in pts]
      x1, y1, x2, y2 = min(xs), min(ys), max(xs), max(ys)
      F = [(x1, y1), (x2, y1), (x2, y2), (x1, y2)]
      self.draw_handle(*F[0], "×", "box_delete")
      self.draw_handle(*F[1], "↻", "box_rotate")
      self.draw_handle(*F[2], "⤡", "box_resize")
      self.draw_handle(*F[3], "💾", "save", 9)
    elif self.is_circle(item):
      pts = self.box_pts(item)
      if not pts:
        return
      xs, ys = [p[0] for p in pts], [p[1] for p in pts]
      x1, y1, x2, y2 = min(xs), min(ys), max(xs), max(ys)
      self.draw_handle(x1, y1, "×", "box_delete")
      self.draw_handle(x2, y1, "↻", "box_rotate")
      self.draw_handle(x2, y2, "⤡", "box_resize")
      self.draw_handle(x1, y2, "💾", "save", 9)
    elif self.is_spring(item):
      prm = self.spring_params(item)
      if not prm:
        return
      (sx, sy), (ex, ey), W, (ux, uy), (rx, ry), L = prm
      h = W / 2
      TL, TR = (sx - rx * h, sy - ry * h), (sx + rx * h, sy + ry * h)
      BL, BR = (ex - rx * h, ey - ry * h), (ex + rx * h, ey + ry * h)
      self.canvas.create_polygon(*TL, *TR, *BR, *BL, outline="white", fill="", dash=(4, 3),
                                 state="disabled", tags="handle")
      self.draw_handle(*TL, "×", "box_delete")
      self.draw_handle(*TR, "↻", "box_rotate")
      self.draw_handle(*BR, "⤡", "box_resize")
      self.draw_handle(*BL, "💾", "save", 9)
      self.draw_handle((sx + ex) / 2 + rx * h, (sy + ey) / 2 + ry * h, "↔", "spring_w", 9)
      self.draw_handle(ex, ey, "↕", "spring_len", 9)

  def _pyramid_level(self, ref, cw0, ch0, tw, th):
    return _red.pyramid(ref, cw0, ch0, tw, th)

  def render_image(self, item_id):
    ref = self.image_refs[item_id]
    ref["tk_img"] = ImageTk.PhotoImage(_red.component(self, item_id))
    self.canvas.itemconfig(item_id, image=ref["tk_img"])
    if item_id == self.selected_item:
      self.show_handles()

  def export_to_pdf(self):
    """Exports the workspace drawing and components into a clean PDF file."""
    path = filedialog.asksaveasfilename(defaultextension=".pdf", filetypes=[("PDF Document", "*.pdf")])
    if not path:
      return

    c = self.canvas
    c.delete("handle")
    c.delete("hover_name")
    try:
      _red.export_pdf(self, path)
    finally:
      self.show_handles()
