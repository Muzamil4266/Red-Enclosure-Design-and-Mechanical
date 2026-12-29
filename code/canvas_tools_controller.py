import _red_editor as _editor
import io
import math
import base64
from tkinter import simpledialog
from PIL import Image, ImageColor, ImageDraw
from components_data import EMBEDDED_COMPONENTS


class CanvasToolsControllerMixin:

  def center_all_components(self):
    return _editor.center_all_components(self)

  def spring_begin(self):
    return _editor.spring_begin(self)

  def spring_transform(self, x, y):
    return _editor.spring_transform(self, x, y)

  def box_transform(self, x, y):
    return _editor.box_transform(self, x, y)

  def save_selected_as_component(self):
    return _editor.save_selected_as_component(self)

  def handle_action(self, name):
    return _editor.handle_action(self, name)

  def rotate_selected(self, delta):
    return _editor.rotate_selected(self, delta)

  def rotate_drag(self, x, y):
    return _editor.rotate_drag(self, x, y)

  def scale_specific_item(self, item, factor):
    return _editor.scale_specific_item(self, item, factor)

  def stretch_drag(self, dx, dy):
    return _editor.stretch_drag(self, dx, dy)

  def crop_drag(self, dx, dy):
    return _editor.crop_drag(self, dx, dy)

  def _component_name(self):
    return simpledialog.askstring("Save Component", "Enter name for new component:", initialvalue="Custom Design")

  def _note_label(self):
    return simpledialog.askstring("Add Text Note", "Enter Label:")
