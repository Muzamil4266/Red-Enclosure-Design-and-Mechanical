"""Tk interface and required C++ bindings. Rebuild via native_cpp/workspace/build.py."""
import _red_workspace as _native
import sys
import tkinter as tk
import tkinter.font as tkfont
from tkinter import simpledialog

ZOOM_TAGS = ("component", "wire", "box_shape", "circle_shape", "star_shape", "spring_shape",
             "cable_shape", "text_note", "aa", "inserted_picture", "table_item")
TEXT_COLOR = "#ffffff"        # written text and its blinking caret are always white
TEXT_SELECT_BG = "#1f6aa5"    # background of selected text
TEXT_BASE_SIZE = 12           # point size of a written text at zoom 100%
TEXT_MIN_SIZE, TEXT_MAX_SIZE, TEXT_SIZE_STEP = 6, 120, 2   # limits and step of A- / A+
# (name, highlight colour, colour while the mouse is over it); white text stays readable on all of them
HIGHLIGHT_COLORS = (("Red", "#e74c3c", "#ff7b6b"), ("Yellow", "#d4ac0d", "#f7d34a"),
                    ("Pink", "#e84393", "#ff7cbc"), ("Green", "#27ae60", "#5fd68e"),
                    ("Blue", "#2980b9", "#62b3ee"))


class CanvasToolsZoomTextMixin:

  def update_workspace_counter(self):
    """Updates the counter to count ONLY component instances spawned from the sidebar component list."""
    if hasattr(self, "component_counter_label") and self.component_counter_label:
      count = len(self.image_refs)
      self.component_counter_label.configure(text=f"Components: {count}")


  def on_two_finger_component_zoom(self, event):
    return _native.on_two_finger_component_zoom(self, event)

  def on_universal_slider_zoom(self, value):
    return _native.on_universal_slider_zoom(self, value)

  def _sync_zoom_slider(self):
    return _native._sync_zoom_slider(self)

  def smooth_zoom(self, target):
    return _native.smooth_zoom(self, target)

  def _zoom_anim_step(self):
    return _native._zoom_anim_step(self)

  def rescale_history(self, cx, cy, f):
    return _native.rescale_history(self, cx, cy, f)

  def _zoom_begin(self):
    return _native._zoom_begin(self)

  def _zoom_fix_anchors(self):
    """Things that sit on the screen (grid image) must not be moved by the canvas scaling."""
    c = self.canvas
    item, pos = getattr(self, "_grid_item", None), getattr(self, "_grid_pos", None)
    if item is not None and pos and c.type(item):
      c.coords(item, *pos)


  def apply_zoom(self, target):
    return _native.apply_zoom(self, target)

  def _image_on_screen(self, item):
    return _native._image_on_screen(self, item)

  def _bbox_on_screen(self, item):
    return _native._bbox_on_screen(self, item)

  def _zoom_live_render(self):
    return _native._zoom_live_render(self)

  def finalize_zoom(self):
    return _native.finalize_zoom(self)

  def _zoom_bg_pass(self, gen):
    return _native._zoom_bg_pass(self, gen)

  def text_meta_reset(self):
    return _native.text_meta_reset(self)

  def _tmeta(self, item):
    return _native._tmeta(self, item)

  def text_size_of(self, item):
    return _native.text_size_of(self, item)

  def text_hl_of(self, item):
    return _native.text_hl_of(self, item)

  def _text_font(self, size):
    return _native._text_font(self, size)

  def text_create(self, x, y, text, fill, size=None, hl=None):
    return _native.text_create(self, x, y, text, fill, size, hl)

  def _text_forget(self, item):
    return _native._text_forget(self, item)

  def text_hl_redraw(self, item):
    return _native.text_hl_redraw(self, item)

  def text_hl_gc(self):
    return _native.text_hl_gc(self)

  def text_apply_zoom_fonts(self):
    return _native.text_apply_zoom_fonts(self)

  def _text_look(self):
    """White caret, white text colour and readable selection colours for the text tool."""
    self.canvas.configure(insertbackground=TEXT_COLOR, insertwidth=2, selectbackground=TEXT_SELECT_BG,
                          selectforeground=TEXT_COLOR, selectborderwidth=0)


  def init_text_tools(self):
    """Runs once (called by text_hover the first time the mouse is over the canvas): binds the right-click menu."""
    if getattr(self, "_text_tools_ready", False):
      return
    self._text_tools_ready = True
    self._text_sel_active = False
    self._text_anchor = 0
    self._text_before = ""
    self._text_attr_before = None
    self._text_cursor_on = False
    self._text_prev_cursor = ""
    self._text_look()
    events = ("<Button-3>",) + (("<Button-2>",) if sys.platform == "darwin" else ())
    for ev in events:
      self.canvas.bind(ev, self.on_text_right_click, add="+")


  def _text_at(self, x, y):
    return _native._text_at(self, x, y)

  def text_hover(self, event):
    """Called from the mouse hover: I-beam cursor over written text."""
    self.init_text_tools()
    self.text_hl_gc()
    c = self.canvas
    over = (self._text_at(c.canvasx(event.x), c.canvasy(event.y)) is not None and
            (getattr(self, "mode", "select") == "select" or self.editing_text is not None))
    if over and not self._text_cursor_on:
      self._text_prev_cursor = c.cget("cursor")
      c.configure(cursor="xterm")
      self._text_cursor_on = True
    elif not over and self._text_cursor_on:
      c.configure(cursor=self._text_prev_cursor)
      self._text_cursor_on = False


  def _text_attrs(self, item):
    return _native._text_attrs(self, item)

  def _text_begin_edit(self, item, pre=None):
    return _native._text_begin_edit(self, item, pre)

  def _text_insert(self, item, i, s):
    return _native._text_insert(self, item, i, s)

  def _text_delete(self, item, a, b):
    return _native._text_delete(self, item, a, b)

  def _text_selection(self, item):
    """(first, last) character indexes of the selected text of item (last included), or None."""
    c = self.canvas
    sel = c.select_item()
    if sel is None or str(sel) != str(item):
      return None
    try:
      return c.index(item, "sel.first"), c.index(item, "sel.last")
    except tk.TclError:
      return None


  def _text_delete_selection(self, item):
    return _native._text_delete_selection(self, item)

  def _text_select_word(self, item, idx):
    return _native._text_select_word(self, item, idx)

  def _clipboard_text(self):
    try:
      return self.clipboard_get()
    except tk.TclError:
      return ""


  def text_copy(self):
    return _native.text_copy(self)

  def text_cut(self):
    return _native.text_cut(self)

  def text_paste(self):
    return _native.text_paste(self)

  def text_select_all(self):
    return _native.text_select_all(self)

  def text_set_highlight(self, color):
    return _native.text_set_highlight(self, color)

  def text_size_change(self, delta):
    return _native.text_size_change(self, delta)

  def on_text_right_click(self, event):
    if getattr(self, "_table_edit", None) is not None:
      return  # a table cell has its own editing
    c = self.canvas
    x, y = c.canvasx(event.x), c.canvasy(event.y)
    if self.editing_text is None:
      hit = self._text_at(x, y)
      if hit is None:
        return
      self._text_begin_edit(hit)  # right click on written text starts editing it
      c.icursor(hit, c.index(hit, f"@{x},{y}"))
    self._text_show_menu(event.x_root, event.y_root)
    return "break"


  def _text_show_menu(self, xr, yr):
    item = self.editing_text
    if item is None:
      return
    c = self.canvas
    has_sel = self._text_selection(item) is not None
    on = "normal" if has_sel else "disabled"
    style = dict(bg="#1b1b1b", fg="white", activebackground="#1f6aa5", activeforeground="white",
                 disabledforeground="#777777")
    menu = tk.Menu(c, tearoff=0, **style)

    def run(fn, again=False):
      def go():
        fn()
        c.focus_set()
        if again:  # A+ / A-: the menu opens again so the size can be changed many times
          c.after(40, lambda: self._text_show_menu(xr, yr))
      return go

    menu.add_command(label="✂️ Cut        Ctrl+X", command=run(self.text_cut), state=on)
    menu.add_command(label="📄 Copy       Ctrl+C", command=run(self.text_copy), state=on)
    menu.add_command(label="📋 Paste      Ctrl+V", command=run(self.text_paste),
                     state="normal" if self._clipboard_text() else "disabled")
    menu.add_separator()

    hl_menu = tk.Menu(menu, tearoff=0, **style)
    for name, col, hot in HIGHLIGHT_COLORS:
      hl_menu.add_command(label=f"    {name}        ", background=col, foreground="white",
                          activebackground=hot, activeforeground="white",
                          command=run(lambda col=col: self.text_set_highlight(col)))
    hl_menu.add_separator()
    hl_menu.add_command(label="✖ Remove highlight", command=run(lambda: self.text_set_highlight(None)))
    menu.add_cascade(label="🖍️ Highlight", menu=hl_menu, state=on)

    menu.add_command(label="A+   Bigger text", command=run(lambda: self.text_size_change(TEXT_SIZE_STEP), True))
    menu.add_command(label="A-   Smaller text", command=run(lambda: self.text_size_change(-TEXT_SIZE_STEP), True))
    menu.add_separator()
    menu.add_command(label="🔤 Select All  Ctrl+A", command=run(self.text_select_all))
    try:
      menu.tk_popup(xr, yr)
    finally:
      menu.grab_release()


  def text_press(self, event):
    return _native.text_press(self, event)

  def text_drag(self, x, y):
    return _native.text_drag(self, x, y)

  def text_release(self):
    self._text_sel_active = False


  def on_canvas_double_click(self, event):
    return _native.on_canvas_double_click(self, event)

  def on_text_key(self, e):
    return _native.on_text_key(self, e)

  def finish_text_edit(self):
    return _native.finish_text_edit(self)
