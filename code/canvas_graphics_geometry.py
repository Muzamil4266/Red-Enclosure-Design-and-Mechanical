import math
import red_native as _red

CORNERS = {"cropBL": (-1, 1, "↙"), "cropBR": (1, 1, "↘"), "cropL": (-1, 0, "↔"), "cropR": (1, 0, "↔"),
           "cropT": (0, -1, "↕"), "cropB": (0, 1, "↕")}

class CanvasGraphicsGeometryMixin:

  SPRING_HALF_TURNS = 15
  SPRING_STEPS = 12
  SPRING_TILT = 0.28
  SPRING_MIN_W = 24
  SPRING_MIN_L = 30

  def corner_point(self, item, sx, sy):
    ref = self.image_refs[item]
    s = self.item_scales[item] * ref.get("base", 1.0)
    w, h = ref["pil_img"].size
    l, t, r, b = ref.get("crop", [0.0, 0.0, 0.0, 0.0])
    kx, ky = ref.get("sx", 1.0), ref.get("sy", 1.0)
    lx, ly = sx * w * (1 - l - r) * s * kx / 2, sy * h * (1 - t - b) * s * ky / 2
    a = math.radians(self.item_rotations[item])
    cx, cy = self.canvas.coords(item)
    return cx + lx * math.cos(a) + ly * math.sin(a), cy - lx * math.sin(a) + ly * math.cos(a)

  def is_box(self, item):
    return bool(item) and "box_shape" in self.canvas.gettags(item)

  def is_circle(self, item):
    return bool(item) and "circle_shape" in self.canvas.gettags(item)

  def is_star(self, item):
    return bool(item) and "star_shape" in self.canvas.gettags(item)

  def is_spring(self, item):
    return bool(item) and "spring_shape" in self.canvas.gettags(item)

  def is_shape(self, item):
    return self.is_box(item) or self.is_circle(item) or self.is_star(item) or self.is_spring(item)

  def stroke_items(self):
    return [i for t in ("wire", "box_shape", "circle_shape", "star_shape", "spring_shape", "cable_shape") for i in self.canvas.find_withtag(t)]

  def cable_ends(self, item):
    """(start_is_bare, end_is_bare): an end is insulated when it touches another cable."""
    batch = getattr(self, "_red_cables", None)
    if batch is None or item not in batch:
      batch = _red.cable_batch(self)
    return batch.get(item, (True, True))

  def box_pts(self, item):
    c = self.canvas.coords(item) if item else []
    return [(c[i], c[i + 1]) for i in range(0, len(c), 2)] if len(c) >= 6 else []

  def make_circle_pts(self, x1, y1, x2, y2, steps=36):
    return _red.shape(self, "circle", x1, y1, x2, y2, steps)

  def make_star_pts(self, x1, y1, x2, y2, points=5):
    return _red.shape(self, "star", x1, y1, x2, y2, points)

  def make_spring_pts(self, x1, y1, x2, y2, width=None):
    return _red.shape(self, "spring", x1, y1, x2, y2, width)

  def spring_params(self, item):
    p = self.box_pts(item)
    if not p:
      return None
    (sx, sy), (ex, ey) = p[0], p[-1]
    L = math.hypot(ex - sx, ey - sy) or 1.0
    ux, uy = (ex - sx) / L, (ey - sy) / L
    rx, ry = uy, -ux
    W = 2 * max(abs((x - sx) * rx + (y - sy) * ry) for x, y in p)
    return (sx, sy), (ex, ey), W, (ux, uy), (rx, ry), L

  def stroke_points(self, item):
    return _red.path(self, item)
