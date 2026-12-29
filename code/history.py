"""Tk interface and required C++ bindings. Rebuild via native_cpp/workspace/build.py."""
import _red_workspace as _native
import app_paths
import os
import io
import base64
from PIL import Image
import customtkinter as ctk
from components_data import EMBEDDED_COMPONENTS

PROJECTS_DIR = app_paths.user_path("saved_projects")
AUTOSAVE_IDLE_MS = 3000  # the workspace is saved once the user has stopped working for this long


class HistoryManagerMixin:

  def get_history_state(self):
    return _native.get_history_state(self)

  def restore_history_state(self, state):
    return _native.restore_history_state(self, state)

  def _apply_zoom_xf(self, state):
    return _native._apply_zoom_xf(self, state)

  def begin_change(self):
    return _native.begin_change(self)

  def _schedule_autosave(self):
    return _native._schedule_autosave(self)

  def flush_autosave(self):
    return _native.flush_autosave(self)

  def _autosave(self):
    return _native._autosave(self)

  def commit_change(self):
    return _native.commit_change(self)

  def _show_updated(self):
    try:
      if not hasattr(self, "_updated_lbl") or not self._updated_lbl.winfo_exists():
        self._updated_lbl = ctk.CTkLabel(
            self, text="Updated", font=ctk.CTkFont(size=10, weight="bold"),
            text_color="#27ae60", fg_color="transparent"
        )
      self._updated_lbl.place(relx=1, rely=0, anchor="ne")
      self._updated_lbl.lift()
      if getattr(self, "_update_job", None):
        self.after_cancel(self._update_job)
      self._update_job = self.after(1000, lambda: self._updated_lbl.place_forget())
    except Exception as e:
      print(f"Updated label error: {e}")

  def perform_undo(self):
    return _native.perform_undo(self)

  def perform_redo(self):
    return _native.perform_redo(self)
