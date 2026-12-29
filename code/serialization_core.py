"""Tk interface and required C++ bindings. Rebuild via native_cpp/workspace/build.py."""
import _red_workspace as _native
import base64
import customtkinter as ctk
from tkinter import filedialog
from components_data import EMBEDDED_COMPONENTS
from serialization_projects import APP_TITLE

class SerializationCoreMixin:

  def get_state(self):
    return _native.get_state(self)

  def set_state(self, s):
    return _native.set_state(self, s)

  def save_circuit(self):
    return _native.save_circuit(self)

  def load_circuit(self):
    return _native.load_circuit(self)

  def toast(self, text, ms=2200):
    lbl = ctk.CTkLabel(self.canvas_container, text=text, fg_color="#34495e", text_color="white", corner_radius=8, font=ctk.CTkFont(size=13, weight="bold"))
    lbl.place(relx=0.5, rely=0.9, anchor="center")
    self.after(ms, lbl.destroy)


  def _choose_export(self):
    return filedialog.asksaveasfilename(defaultextension=".json", filetypes=[("JSON", "*.json")])

  def _choose_import(self):
    return filedialog.askopenfilename(filetypes=[("JSON", "*.json")])
