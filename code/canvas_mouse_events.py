import _red_editor as _editor
"""
Canvas Mouse Events Mixin for Red Circuit.
Handles mouse clicks, drags, releases, shape creation, and mode-based selection logic.
Fixes lag and detached handles when dragging box, circle, star, or line shapes.
"""
import math

class CanvasMouseEventsMixin:

  def clear_hover(self, event=None):
    self.canvas.delete("hover_name")
    self._hover_item = None

  def on_canvas_hover(self, event):
    if hasattr(self, "table_hover"):
      self.table_hover(event)
    if hasattr(self, "text_hover"):
      self.text_hover(event)  # I-beam over written text
    x, y = self.canvas.canvasx(event.x), self.canvas.canvasy(event.y)
    hit = None
    for i in reversed(self.canvas.find_overlapping(x, y, x, y)):
      if i in self.image_refs:
        hit = i
        break
    if hit == self._hover_item:
      return
    self.canvas.delete("hover_name")
    self._hover_item = hit
    if hit is None or hit == self.selected_item:
      return
    x1, y1, x2, y2 = self.canvas.bbox(hit)
    name = self.image_refs[hit].get("path", "Component")
    t = self.canvas.create_text((x1 + x2) / 2, y2 + 10, text=name, anchor="n", font=("Arial", 11, "bold"),
                                fill="#f1c40f", state="disabled", tags="hover_name")
    bx1, by1, bx2, by2 = self.canvas.bbox(t)
    r = self.canvas.create_rectangle(bx1 - 6, by1 - 3, bx2 + 6, by2 + 3, fill="#1b2631", outline="#f1c40f",
                                     state="disabled", tags="hover_name")
    self.canvas.tag_raise(t, r)

  def on_canvas_press(self, event):
    return _editor.on_canvas_press(self, event)

  def on_canvas_drag(self, event):
    return _editor.on_canvas_drag(self, event)

  def on_canvas_release(self, event):
    return _editor.on_canvas_release(self, event)
