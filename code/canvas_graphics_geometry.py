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
    return _red.corner_point(self, item, sx, sy)

  def is_box(self, item):
    return _red.tagged(self, item, "box_shape")

  def is_circle(self, item):
    return _red.tagged(self, item, "circle_shape")

  def is_star(self, item):
    return _red.tagged(self, item, "star_shape")

  def is_spring(self, item):
    return _red.tagged(self, item, "spring_shape")

  def is_shape(self, item):
    return _red.is_shape(self, item)

  def stroke_items(self):
    return _red.stroke_items(self)

  def cable_ends(self, item):
    return _red.cable_ends(self, item)

  def box_pts(self, item):
    return _red.box_pts(self, item)

  def make_circle_pts(self, x1, y1, x2, y2, steps=36):
    return _red.shape(self, "circle", x1, y1, x2, y2, steps)

  def make_star_pts(self, x1, y1, x2, y2, points=5):
    return _red.shape(self, "star", x1, y1, x2, y2, points)

  def make_spring_pts(self, x1, y1, x2, y2, width=None):
    return _red.shape(self, "spring", x1, y1, x2, y2, width)

  def spring_params(self, item):
    return _red.spring_params(self, item)

  def stroke_points(self, item):
    return _red.stroke_points(self, item)
