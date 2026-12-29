import red_native as _red

class CanvasMouseUtilsMixin:

  def pick_item(self, tol=5):
    return _red.pick_item(self, tol)

  def too_small(self, item, min_size=6):
    return _red.too_small(self, item, min_size)

  def new_pen_line(self, x1, y1, x2, y2):
    item = self.canvas.create_line(x1, y1, x2, y2, fill=self.pen_color, width=self.tool_size, capstyle="round",
                                   joinstyle="round", smooth=True, splinesteps=64, tags="wire")
    self.stroke_w[item] = self.tool_size
    self.live.add(item)
    return item

  def new_cable_line(self, x1, y1, x2, y2):
    w = _red.cable_width(self.tool_size, self.current_zoom_scale)
    item = self.canvas.create_line(x1, y1, x2, y2, fill=self.pen_color, width=w, capstyle="butt", tags="cable_shape")
    self.stroke_w[item] = w
    self.live.add(item)
    return item

  def _flush_dot(self):
    if self._dot_job:
      self.after_cancel(self._dot_job)
      self._dot_job = None
    if self._dot_item is not None:
      self._dot_item = None
      self.commit_change()

  HOLD_DELAY = 450
  REPEAT_MS = 50

  def _left_button_down(self):
    try:
      import ctypes
      user32 = ctypes.windll.user32
      vk = 0x02 if user32.GetSystemMetrics(23) else 0x01
      return bool(user32.GetAsyncKeyState(vk) & 0x8000)
    except Exception:
      return True

  def start_history(self, kind, event=None):
    self.stop_history()
    self._hist_kind = kind
    self._hist_down = True
    self._hist_step()
    if self._hist_down:
      self._hist_job = self.after(self.HOLD_DELAY, self._hist_repeat)

  def _hist_step(self):
    self._flush_dot()
    self.finish_text_edit()
    done = self.perform_undo() if self._hist_kind == "undo" else self.perform_redo()
    if hasattr(self, "update_workspace_counter"):
      self.update_workspace_counter()
    return done

  def _hist_repeat(self):
    self._hist_job = None
    if not self._hist_down or not self._left_button_down():
      self.stop_history()
      return
    self._skip_aa = True
    try:
      done = self._hist_step()
    except Exception as e:
      print(f"History repeat error: {e}")
      done = False
    if done and self._hist_down:
      self._hist_job = self.after(self.REPEAT_MS, self._hist_repeat)
    else:
      self.stop_history()

  def stop_history(self, event=None):
    if self._hist_job:
      self.after_cancel(self._hist_job)
      self._hist_job = None
    self._hist_down = False
    if self._skip_aa:
      self._skip_aa = False
      for item in list(self.image_refs):
        self.render_image(item)
      self.aa_all()
      self.show_handles()

  def remove_item(self, item):
    _red.remove_item(self, item)

  def erase_at(self, x, y):
    _red.erase_at(self, x, y)

  def delete_selected(self):
    _red.delete_selected(self)
