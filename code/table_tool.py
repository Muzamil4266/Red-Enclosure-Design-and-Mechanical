import _red_editor as _editor
"""
Insert Table Mixin for Red Enclosure.

The toolbar button "Insert Table" (right after Spring) opens a Word-style grid picker. The chosen table
is drawn on the workspace and works like a small Word table:

  * click a cell and type (blinking cursor); Tab / Shift+Tab move between cells,
    Tab in the very last cell adds a new row; Up / Down move to the cell above / below
  * drag a column border or a row border to make that column wider or that row taller
  * handles around the selected table: move, delete, resize the whole table, add row, add column
  * right click: insert / delete rows and columns, distribute evenly, shade a cell, colours, font size
  * rows grow by themselves when the text needs more room
  * zooms with the workspace, undo / redo, saved with the project (see the hooks in the other modules)

Sizes are stored in zoom-independent units (pixels at 100 % zoom). The position comes from an invisible anchor
rectangle that the canvas scales together with everything else, so a table never drifts when zooming.
Table interaction works in Select mode (inserting a table switches to it).
"""
import copy
import tkinter as tk
import tkinter.font as tkfont
import customtkinter as ctk

TBL_MIN_W = 30.0       # smallest column width (units = pixels at 100 % zoom)
TBL_MIN_H = 18.0       # smallest row height
TBL_DEF_W = 100.0
TBL_DEF_H = 32.0
TBL_FONT = 12
TBL_PAD = 5.0
TBL_LINE = 2.0
GRID_COLS, GRID_ROWS = 10, 8   # the Word-style picker
MAX_ROWS, MAX_COLS = 100, 20
HIT = 5                # px: how close to a border counts as "on the border"
HANDLE = 16            # px: size of the small handles
UI_COLOR = "#f1c40f"
CELL_SEL = "#3498db"
BROWN, BROWN_HOVER = "#8B4513", "#6B3410"

CURSORS = {"col": "sb_h_double_arrow", "row": "sb_v_double_arrow", "move": "fleur", "resize": "size_nw_se",
           "cell": "xterm", "delete": "hand2", "addrow": "hand2", "addcol": "hand2"}


class TableToolMixin:

  # ------------------------------------------------------------------ setup / helpers
  def init_table_tool(self):
    self._tables = []
    self._table_next = 1
    self._table_sel = None      # id of the selected table
    self._table_cell = None     # (row, col) of the selected cell
    self._table_edit = None     # (table id, row, col) while typing
    self._table_idx = 0         # cursor position inside the cell text
    self._table_pre = None      # history snapshot taken when typing started
    self._table_changed = False
    self._table_op = None       # running mouse operation (border drag, move, resize...)
    self._table_cursor_set = False
    self._table_picker = None
    for ev in ("<Button-3>", "<Button-2>"):
      self.canvas.bind(ev, self.table_context, add="+")

  def _table_by_id(self, tid):
    return _editor._table_by_id(self, tid)

  def _table_origin(self, t):
    return _editor._table_origin(self, t)

  def _table_text_color(self):
    try:
      r, g, b = self.winfo_rgb(self.canvas.cget("bg"))
      lum = (0.299 * r + 0.587 * g + 0.114 * b) / 65535.0
    except Exception:
      lum = 0.0
    return "#000000" if lum > 0.55 else "#ffffff"

  @staticmethod
  def _table_new_cell():
    return _editor._table_new_cell()

  def _table_validate(self, t):
    return _editor._table_validate(self, t)

  # ------------------------------------------------------------------ inserting
  def table_insert(self, rows, cols):
    return _editor.table_insert(self, rows, cols)

  def open_table_picker(self):
    win = getattr(self, "_table_picker", None)
    if win is not None and win.winfo_exists():
      win.lift()
      win.focus_force()
      return
    win = ctk.CTkToplevel(self)
    win.title("Insert Table")
    win.resizable(False, False)
    win.attributes("-topmost", True)
    self._table_picker = win
    CELL, PADG = 26, 6

    ctk.CTkLabel(win, text="📊 Insert Table", font=ctk.CTkFont(size=14, weight="bold"),
                 text_color="#e0a070").pack(pady=(12, 2))
    info = ctk.CTkLabel(win, text="Move over the grid and click", font=ctk.CTkFont(size=12), text_color="#a0a0a0")
    info.pack()
    gc = tk.Canvas(win, width=GRID_COLS * CELL + PADG * 2, height=GRID_ROWS * CELL + PADG * 2,
                   bg="#1b1b1b", highlightthickness=0)
    gc.pack(padx=12, pady=8)
    cells = {}
    for r in range(GRID_ROWS):
      for k in range(GRID_COLS):
        x0, y0 = PADG + k * CELL, PADG + r * CELL
        cells[(r, k)] = gc.create_rectangle(x0 + 1, y0 + 1, x0 + CELL - 3, y0 + CELL - 3,
                                            outline="#555555", fill="#101010")

    def paint(rows, cols):
      for (r, k), i in cells.items():
        on = r < rows and k < cols
        gc.itemconfigure(i, fill=BROWN if on else "#101010", outline="#e0a070" if on else "#555555")

    def where(e):
      k = int((e.x - PADG) // CELL) + 1
      r = int((e.y - PADG) // CELL) + 1
      if not (1 <= k <= GRID_COLS and 1 <= r <= GRID_ROWS):
        return 0, 0
      return r, k

    def on_move(e):
      r, k = where(e)
      paint(r, k)
      info.configure(text=f"{k} columns × {r} rows" if r and k else "Move over the grid and click")

    def pick(rows, cols):
      win.destroy()
      self.table_insert(rows, cols)

    def on_click(e):
      r, k = where(e)
      if r and k:
        pick(r, k)

    gc.bind("<Motion>", on_move)
    gc.bind("<Button-1>", on_click)
    gc.bind("<Leave>", lambda e: (paint(0, 0), info.configure(text="Move over the grid and click")))

    row = ctk.CTkFrame(win, fg_color="transparent")
    row.pack(pady=(0, 12))
    ctk.CTkLabel(row, text="Rows").pack(side="left", padx=(6, 3))
    rows_e = ctk.CTkEntry(row, width=52)
    rows_e.insert(0, "3")
    rows_e.pack(side="left")
    ctk.CTkLabel(row, text="Columns").pack(side="left", padx=(10, 3))
    cols_e = ctk.CTkEntry(row, width=52)
    cols_e.insert(0, "3")
    cols_e.pack(side="left")

    def custom():
      try:
        rr, cc = int(rows_e.get()), int(cols_e.get())
      except ValueError:
        info.configure(text="Enter whole numbers")
        return
      if not (1 <= rr <= MAX_ROWS and 1 <= cc <= MAX_COLS):
        info.configure(text=f"Rows 1-{MAX_ROWS}, columns 1-{MAX_COLS}")
        return
      pick(rr, cc)

    ctk.CTkButton(row, text="Insert", width=70, fg_color=BROWN, hover_color=BROWN_HOVER,
                  command=custom).pack(side="left", padx=(12, 6))
    win.bind("<Escape>", lambda e: win.destroy())

    self.update_idletasks()
    btn = getattr(self, "insert_table_btn", None)
    if btn is not None:
      x, y = btn.winfo_rootx(), btn.winfo_rooty() + btn.winfo_height() + 4
    else:
      x, y = self.winfo_rootx() + 80, self.winfo_rooty() + 100
    win.geometry(f"+{x}+{y}")
    win.after(150, win.focus_force)

  # ------------------------------------------------------------------ drawing
  def table_draw(self, t):
    return _editor.table_draw(self, t)

  def _table_handles(self, t):
    return _editor._table_handles(self, t)

  def _table_draw_ui(self, t):
    c = self.canvas
    tag = f"tbl{t['id']}"
    c.delete(f"{tag}&&table_ui")
    xs, ys = t["_xs"], t["_ys"]
    c.create_rectangle(xs[0] - 2, ys[0] - 2, xs[-1] + 2, ys[-1] + 2, outline=UI_COLOR, dash=(4, 3), width=1,
                       fill="", tags=(tag, "table_ui"))
    cell = self._table_cell
    if cell and cell[0] < len(ys) - 1 and cell[1] < len(xs) - 1:
      r, k = cell
      c.create_rectangle(xs[k] + 2, ys[r] + 2, xs[k + 1] - 2, ys[r + 1] - 2, outline=CELL_SEL, width=2,
                         fill="", tags=(tag, "table_ui"))
    symbols = {"move": "✥", "delete": "✕", "resize": "⤡", "addrow": "+", "addcol": "+"}
    for name, (a, b, c2, d) in self._table_handles(t).items():
      c.create_rectangle(a, b, c2, d, fill="#1b1b1b", outline=UI_COLOR, width=1, tags=(tag, "table_ui"))
      c.create_text((a + c2) / 2, (b + d) / 2, text=symbols[name], fill=UI_COLOR, font=("Arial", 9, "bold"),
                    tags=(tag, "table_ui"))

  # ------------------------------------------------------------------ hit testing
  def _table_cell_at(self, t, x, y):
    return _editor._table_cell_at(self, t, x, y)

  def _table_hit(self, x, y):
    return _editor._table_hit(self, x, y)

  def table_hover(self, event):
    if not self._tables and not self._table_cursor_set:
      return
    kind = None
    if getattr(self, "mode", "select") == "select":
      hit = self._table_hit(self.canvas.canvasx(event.x), self.canvas.canvasy(event.y))
      kind = hit[1] if hit else None
    cur = CURSORS.get(kind, "")
    try:
      if cur:
        self.canvas.configure(cursor=cur)
        self._table_cursor_set = True
      elif self._table_cursor_set:
        self.canvas.configure(cursor="")
        self._table_cursor_set = False
    except tk.TclError:
      self.canvas.configure(cursor="fleur" if kind == "resize" else "")

  # ------------------------------------------------------------------ mouse
  def table_press(self, x, y):
    return _editor.table_press(self, x, y)

  def table_drag(self, x, y):
    return _editor.table_drag(self, x, y)

  def table_release(self, event=None):
    return _editor.table_release(self, event)

  def table_double_click(self, event):
    return _editor.table_double_click(self, event)

  # ------------------------------------------------------------------ selection / editing
  def table_deselect(self):
    return _editor.table_deselect(self)

  def _table_select(self, t, cell):
    return _editor._table_select(self, t, cell)

  def _table_begin_edit(self, t, r, k):
    return _editor._table_begin_edit(self, t, r, k)

  def _table_click_cell(self, t, rc, x, y):
    return _editor._table_click_cell(self, t, rc, x, y)

  def table_finish_edit(self):
    return _editor.table_finish_edit(self)

  def _table_goto(self, t, r, k):
    return _editor._table_goto(self, t, r, k)

  def table_key(self, e):
    return _editor.table_key(self, e)

  # ------------------------------------------------------------------ editing operations (undoable)
  def _table_do(self, t, fn):
    return _editor._table_do(self, t, fn)

  def _row_insert(self, t, at, src):
    return _editor._row_insert(self, t, at, src)

  def _col_insert(self, t, at, src):
    return _editor._col_insert(self, t, at, src)

  def _add_row(self, t, at, src):
    return _editor._add_row(self, t, at, src)

  def _add_col(self, t, at, src):
    return _editor._add_col(self, t, at, src)

  def _row_delete(self, t, r):
    return _editor._row_delete(self, t, r)

  def _col_delete(self, t, k):
    return _editor._col_delete(self, t, k)

  def _rows_even(self, t):
    return _editor._rows_even(self, t)

  def _cols_even(self, t):
    return _editor._cols_even(self, t)

  def table_delete(self, t):
    return _editor.table_delete(self, t)

  def table_context(self, event):
    """Right-click menu on a table."""
    if not self._tables:
      return
    x, y = self.canvas.canvasx(event.x), self.canvas.canvasy(event.y)
    hit = self._table_hit(x, y)
    if hit is None:
      return
    t = hit[0]
    r, k = self._table_cell_at(t, x, y)
    self.selected_item = None
    if hasattr(self, "show_handles"):
      self.show_handles()
    self._table_select(t, (r, k))
    R, C = len(t["rh"]), len(t["cw"])
    pen = getattr(self, "pen_color", "#e74c3c")

    def set_cell_fill(color):
      _editor.style_cell(t, r, k, "fill", color)

    def set_attr(name, value):
      _editor.style_cell(t, r, k, name, value)

    def bump_font(d):
      _editor.style_cell(t, r, k, "fs", d)

    m = tk.Menu(self, tearoff=0, bg="#1b1b1b", fg="white", activebackground=BROWN, activeforeground="white",
                font=("Arial", 10))
    m.add_command(label="⬆  Insert Row Above", command=lambda: self._add_row(t, r, r))
    m.add_command(label="⬇  Insert Row Below", command=lambda: self._add_row(t, r + 1, r))
    m.add_command(label="⬅  Insert Column Left", command=lambda: self._add_col(t, k, k))
    m.add_command(label="➡  Insert Column Right", command=lambda: self._add_col(t, k + 1, k))
    m.add_separator()
    m.add_command(label="✖  Delete Row", state="normal" if R > 1 else "disabled",
                  command=lambda: self._table_do(t, lambda tt: self._row_delete(tt, r)))
    m.add_command(label="✖  Delete Column", state="normal" if C > 1 else "disabled",
                  command=lambda: self._table_do(t, lambda tt: self._col_delete(tt, k)))
    m.add_separator()
    m.add_command(label="↕  Distribute Rows Evenly", command=lambda: self._table_do(t, self._rows_even))
    m.add_command(label="↔  Distribute Columns Evenly", command=lambda: self._table_do(t, self._cols_even))
    m.add_separator()
    m.add_command(label="🎨  Shade This Cell (pen colour)",
                  command=lambda: self._table_do(t, lambda tt: set_cell_fill(pen)))
    m.add_command(label="⬜  Clear Cell Shading",
                  command=lambda: self._table_do(t, lambda tt: set_cell_fill("")))
    m.add_command(label="🖍  Border Colour = pen colour",
                  command=lambda: self._table_do(t, lambda tt: set_attr("color", pen)))
    m.add_command(label="🔤  Text Colour = pen colour",
                  command=lambda: self._table_do(t, lambda tt: set_attr("tcolor", pen)))
    m.add_command(label="A+  Bigger Text", command=lambda: self._table_do(t, lambda tt: bump_font(2)))
    m.add_command(label="A-  Smaller Text", command=lambda: self._table_do(t, lambda tt: bump_font(-2)))
    m.add_separator()
    m.add_command(label="🗑  Delete Table", command=lambda: self.table_delete(t))
    try:
      m.tk_popup(event.x_root, event.y_root)
    finally:
      m.grab_release()

  # ------------------------------------------------------------------ zoom hooks
  def table_zoom_begin(self):
    self.canvas.delete("table_ui")

  def table_zoom_live(self):
    return _editor.table_zoom_live(self)

  def table_zoom_end(self):
    return _editor.table_zoom_end(self)

  # ------------------------------------------------------------------ history / project data
  def get_tables_snapshot(self):
    return _editor.get_tables_snapshot(self)

  def get_tables_state(self):
    return _editor.get_tables_state(self)

  def restore_tables_snapshot(self, snap):
    return _editor.restore_tables_snapshot(self, snap)

  def restore_tables_state(self, state):
    return _editor.restore_tables_state(self, state)

  def _line_height(self, size):
    return tkfont.Font(family="Arial", size=size).metrics("linespace")
