import _red_editor as _editor
"""
Insert Picture Mixin for Red Enclosure.

A toolbar button opens the normal PC file picker. One or many photos can be selected and they are
placed directly on the workspace canvas.

The pictures live ONLY on the workspace. They are never added to the components list: that list is
separate and this module never touches it.

Pictures are manipulated exactly like components (same handles, same maths):
    select + drag       move
    corner / side arrows  crop
    right / bottom arrows  stretch width / height
    rotate handle       rotate
    x handle            delete
    Ctrl + wheel        resize the selected picture

Hooks for the rest of the app:
    make_insert_picture_button(parent)          builds the toolbar button
    init_insert_picture()                       registry + right-click menu (safe to call more than once)
    open_insert_picture()                       opens the picker and places the chosen photos
    is_picture(item)                            True when the canvas item is an inserted picture
    pick_picture(x, y, tol)                     topmost picture under the point (used by pick_item)
    draw_picture_handles(item)                  handles of the selected picture (used by show_handles)
    picture_rotation(item)                      current rotation in degrees (used when a rotate drag starts)
    picture_handle_drag(x, y)                   rotate / stretch / crop drag; True when it handled the drag
    scale_picture(item, factor)                 Ctrl + wheel resize of the selected picture
    rescale_inserted_pictures(fast, visible_only)  after every zoom change; returns the off-screen ids when visible_only
    rescale_picture(item_id, fast)              one picture (used by the background zoom pass)
    get_inserted_pictures_snapshot()            cheap in-memory copy for undo / redo (history.py)
    restore_inserted_pictures_snapshot(list)    puts an undo / redo copy back
    get_inserted_pictures_state()               base64 list for saving a project
    restore_inserted_pictures_state(state)      puts the saved pictures back when loading
    clear_inserted_pictures()                   for Clear Workspace
"""
import io
import base64
import math
import os
import tkinter as tk
from tkinter import filedialog, messagebox
import customtkinter as ctk
from PIL import Image, ImageOps, ImageTk

from canvas_graphics_geometry import CORNERS

PICTURE_TAG = "inserted_picture"
PICTURE_FILETYPES = [
    ("Pictures", "*.png *.jpg *.jpeg *.bmp *.gif *.webp *.tif *.tiff *.ico"),
    ("All files", "*.*"),
]
MAX_STORED_SIDE = 2048      # the kept original is never larger than this (saves memory)
MAX_SHOWN_SIDE = 6000       # a picture is never drawn larger than this on screen
START_FRACTION = 0.40       # a new picture starts at most 40 % of the visible area
EDGE_MARGIN = 40
GAP = 24
SCALE_MIN, SCALE_MAX = 0.01, 20.0
HQ_DELAY_MS = 160           # full quality is drawn this long after the last edit
MENU_BG = "#1b1b1b"
MENU_ACTIVE = "#8B4513"


class InsertPictureMixin:

    def init_insert_picture(self):
        """Safe to call more than once: creates the registry and binds the right-click menu once."""
        if not hasattr(self, "_picture_items"):
            # canvas item id -> {"pil", "scale", "crop", "sx", "sy", "rot", "photo", "key", "hq", "cache"}
            self._picture_items = {}
        if getattr(self, "_picture_bound", False) or not hasattr(self, "canvas"):
            return
        for ev in ("<Button-3>", "<Button-2>"):
            self.canvas.tag_bind(PICTURE_TAG, ev, self._on_picture_right_click)
        self._picture_bound = True

    def is_picture(self, item):
        return _editor.is_picture(self, item)

    # ------------------------------------------------------------------ toolbar button
    def make_insert_picture_button(self, parent, **button_kwargs):
        """Returns the toolbar button. Pass the same width/height/colours the other toolbar buttons use."""
        options = dict(text="🖼 Insert Picture", command=self.open_insert_picture)
        options.update(button_kwargs)
        return ctk.CTkButton(parent, **options)

    # ------------------------------------------------------------------ picker + placement
    def open_insert_picture(self):
        return _editor.open_insert_picture(self)

    @staticmethod
    def _load_picture(path):
        return _editor._load_picture(path)

    def _zoom_now(self):
        return _editor._zoom_now(self)

    def _place_pictures(self, images):
        return _editor._place_pictures(self, images)

    def _send_picture_to_back(self, item_id):
        """Pictures sit behind everything the user draws, just above the background grid."""
        c = self.canvas
        c.tag_lower(item_id)
        try:
            grid = getattr(self, "_grid_item", None)
            if grid is not None and c.type(grid):
                c.tag_raise(item_id, grid)
            if c.find_withtag("bg_grid"):
                c.tag_raise(item_id, "bg_grid")
        except tk.TclError:
            pass

    def _add_picture_item(self, pil_image, cx, cy, scale, crop=None, sx=1.0, sy=1.0, rot=0, cache=None):
        return _editor._add_picture_item(self, pil_image, cx, cy, scale, crop, sx, sy, rot, cache)

    # ------------------------------------------------------------------ geometry (same maths as components)
    def _picture_size(self, rec, zoom=None):
        return _editor._picture_size(self, rec, zoom)

    def _picture_key(self, rec):
        return _editor._picture_key(self, rec)

    def picture_rotation(self, item):
        return _editor.picture_rotation(self, item)

    def picture_corner_point(self, item, sx, sy):
        return _editor.picture_corner_point(self, item, sx, sy)

    def pick_picture(self, x, y, tol=5):
        return _editor.pick_picture(self, x, y, tol)

    # ------------------------------------------------------------------ drawing the picture
    def _render_picture(self, item_id, fast=False):
        return _editor._render_picture(self, item_id, fast)

    def _picture_on_screen(self, item_id, rec, zoom):
        return _editor._picture_on_screen(self, item_id, rec, zoom)

    def rescale_picture(self, item_id, fast=False):
        return _editor.rescale_picture(self, item_id, fast)

    def rescale_inserted_pictures(self, fast=False, visible_only=False):
        return _editor.rescale_inserted_pictures(self, fast, visible_only)

    # ------------------------------------------------------------------ handles (copy of the component handles)
    def draw_picture_handles(self, item):
        if not self.is_picture(item):
            return
        mid = lambda a, b: ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        F = self.draw_frame([self.picture_corner_point(item, sx, sy) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        self.draw_handle(*F[0], "×", "delete")
        self.draw_handle(*F[1], "↻", "img_rotate")
        self.draw_handle(*F[3], "↙", "cropBL")
        self.draw_handle(*F[2], "↘", "cropBR")
        self.draw_handle(*mid(F[0], F[3]), "↔", "cropL", 9)
        self.draw_handle(*mid(F[1], F[2]), "↔", "cropR", 9)
        self.draw_handle(*mid(F[0], F[1]), "↕", "cropT", 9)
        self.draw_handle(*mid(F[3], F[2]), "↕", "cropB", 9)

        cc = mid(F[0], F[2])
        mr, mb = mid(F[1], F[2]), mid(F[3], F[2])
        dr = math.hypot(mr[0] - cc[0], mr[1] - cc[1]) or 1
        db = math.hypot(mb[0] - cc[0], mb[1] - cc[1]) or 1
        self.draw_handle(mr[0] + (mr[0] - cc[0]) / dr * 24, mr[1] + (mr[1] - cc[1]) / dr * 24, "⇔", "stretchH", 9)
        self.draw_handle(mb[0] + (mb[0] - cc[0]) / db * 24, mb[1] + (mb[1] - cc[1]) / db * 24, "⇕", "stretchV", 9)

    # ------------------------------------------------------------------ editing (copy of the component controls)
    def _picture_edited(self, item_id):
        return _editor._picture_edited(self, item_id)

    def _picture_hq_pass(self, item_id):
        return _editor._picture_hq_pass(self, item_id)

    def picture_handle_drag(self, x, y):
        return _editor.picture_handle_drag(self, x, y)

    def _picture_rotate_drag(self, item, x, y):
        return _editor._picture_rotate_drag(self, item, x, y)

    def _picture_stretch_drag(self, item, dx, dy):
        return _editor._picture_stretch_drag(self, item, dx, dy)

    def _picture_crop_drag(self, item, dx, dy):
        return _editor._picture_crop_drag(self, item, dx, dy)

    def scale_picture(self, item, factor):
        return _editor.scale_picture(self, item, factor)

    # ------------------------------------------------------------------ right-click: delete
    def _on_picture_right_click(self, event):
        items = self.canvas.find_withtag("current")
        if not items or items[0] not in getattr(self, "_picture_items", {}):
            return
        item_id = items[0]
        menu = tk.Menu(self.canvas, tearoff=0, bg=MENU_BG, fg="white",
                       activebackground=MENU_ACTIVE, activeforeground="white")
        menu.add_command(label="🗑 Delete picture", command=lambda: self._delete_picture(item_id))
        try:
            menu.tk_popup(event.x_root, event.y_root)
        finally:
            menu.grab_release()

    def _delete_picture(self, item_id):
        return _editor._delete_picture(self, item_id)

    # ------------------------------------------------------------------ undo / redo (in memory, no encoding)
    def get_inserted_pictures_snapshot(self):
        return _editor.get_inserted_pictures_snapshot(self)

    def restore_inserted_pictures_snapshot(self, snap):
        return _editor.restore_inserted_pictures_snapshot(self, snap)

    # ------------------------------------------------------------------ save / restore (disk)
    @staticmethod
    def _encode_picture(pil_image):
        return _editor._encode_picture(pil_image)

    @staticmethod
    def _decode_picture(data):
        return _editor._decode_picture(data)

    def get_inserted_pictures_state(self):
        return _editor.get_inserted_pictures_state(self)

    def restore_inserted_pictures_state(self, state):
        return _editor.restore_inserted_pictures_state(self, state)

    def clear_inserted_pictures(self):
        return _editor.clear_inserted_pictures(self)

    def _choose_pictures(self):
        return filedialog.askopenfilenames(title="Select picture(s) to insert", filetypes=PICTURE_FILETYPES)

    def _picture_notice(self, count, failed):
        if count and hasattr(self, "toast"):
            self.toast(f"🖼 Inserted {count} picture(s)")
        if failed:
            messagebox.showwarning("Insert Picture", "These files could not be opened:\n\n" + "\n".join(failed))

    def _display_picture(self, item, image):
        photo = ImageTk.PhotoImage(image)
        self.canvas.itemconfig(item, image=photo)
        return photo
