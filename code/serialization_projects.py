"""Tk interface and required C++ bindings. Rebuild via native_cpp/workspace/build.py."""
import _red_workspace as _native
import app_paths
import os
import re
import _json  # C string codec dependency for frozen builds
import time
import shutil
import tkinter as tk
import customtkinter as ctk
from send2trash import send2trash
from tkinter import simpledialog, messagebox

PROJECTS_DIR = app_paths.user_path("saved_projects")
APP_TITLE = "Red Enclosure"
MAX_PROJECTS_BYTES = 4 * 1024 ** 3  # oldest projects are auto-deleted beyond this

PROJ_WIN_W, PROJ_WIN_H = 1000, 800  # Saved Projects window (double of the old 500x400)


def format_time_12h(ts):
  return _native.format_time_12h(ts)

class SerializationProjectsMixin:

  def _project_safe_name(self, name):
    return _native._project_safe_name(self, name)

  def _project_paths(self, safe):
    return _native._project_paths(self, safe)

  @staticmethod
  def _state_is_empty(st):
    return _native._state_is_empty(st)

  def _project_has_content(self, p):
    return _native._project_has_content(self, p)

  def list_projects(self):
    return _native.list_projects(self)

  def purge_empty_projects(self):
    return _native.purge_empty_projects(self)

  def save_project(self):
    return _native.save_project(self)

  def _next_auto_name(self):
    return _native._next_auto_name(self)

  def _enforce_projects_limit(self, keep=None):
    return _native._enforce_projects_limit(self, keep)

  def autosave_project(self):
    return _native.autosave_project(self)

  def new_project(self):
    return _native.new_project(self)

  def clear_workspace(self):
    return _native.clear_workspace(self)

  def open_projects_window(self):
    win = getattr(self, "_proj_win", None)
    if win and win.winfo_exists():
      win.focus()
      return
    win = self._proj_win = ctk.CTkToplevel(self)
    win.title("📁 Saved Projects")
    self.update_idletasks()
    sw, sh = win.winfo_screenwidth(), win.winfo_screenheight()
    w, h = max(640, min(PROJ_WIN_W, sw - 80)), max(480, min(PROJ_WIN_H, sh - 120))
    x = max(0, min(self.winfo_rootx() + (self.winfo_width() - w) // 2, sw - w - 10))
    y = max(0, min(self.winfo_rooty() + (self.winfo_height() - h) // 2, sh - h - 60))
    win.geometry(f"{w}x{h}+{x}+{y}")
    win.minsize(640, 480)
    win.transient(self)
    win.grab_set()

    top = ctk.CTkFrame(win, fg_color="transparent")
    top.pack(fill="x", padx=18, pady=(16, 6))
    ctk.CTkLabel(top, text="Your Projects", font=ctk.CTkFont(size=24, weight="bold")).pack(side="left")
    self._proj_count_lbl = ctk.CTkLabel(top, text="", font=ctk.CTkFont(size=13), text_color="gray")
    self._proj_count_lbl.pack(side="left", padx=12, pady=(8, 0))
    ctk.CTkButton(top, text="➕ New Project", width=140, height=34, fg_color="#27ae60",
                  command=self._proj_new).pack(side="right")

    bar = ctk.CTkFrame(win, fg_color=("gray85", "gray17"), corner_radius=8)
    bar.pack(fill="x", padx=18, pady=(4, 8))
    self._proj_all_var = tk.BooleanVar(value=False)
    ctk.CTkCheckBox(bar, text="Select All", variable=self._proj_all_var, command=self._proj_toggle_all,
                    font=ctk.CTkFont(size=13, weight="bold")).pack(side="left", padx=14, pady=10)
    self._proj_sel_lbl = ctk.CTkLabel(bar, text="", font=ctk.CTkFont(size=12), text_color="gray")
    self._proj_sel_lbl.pack(side="left", padx=8)
    self._proj_del_btn = ctk.CTkButton(bar, text="🗑️ Delete Selected", width=190, height=32, fg_color="#c0392b",
                                       hover_color="#e74c3c", command=self._proj_delete_selected)
    self._proj_del_btn.pack(side="right", padx=12)

    self._proj_scroll = ctk.CTkScrollableFrame(win)
    self._proj_scroll.pack(fill="both", expand=True, padx=18, pady=(0, 16))
    self._proj_vars = {}
    self._proj_names = []
    self._refresh_projects_window()


  def _proj_new(self):
    self.new_project()
    if getattr(self, "_proj_win", None) and self._proj_win.winfo_exists():
      self._proj_win.destroy()


  def _proj_selected(self):
    return [n for n in getattr(self, "_proj_names", []) if n in self._proj_vars and self._proj_vars[n].get()]


  def _proj_toggle_all(self):
    on = self._proj_all_var.get()
    for n in self._proj_names:
      self._proj_vars[n].set(on)
    self._proj_update_selection()


  def _proj_update_selection(self):
    try:
      sel = self._proj_selected()
      total = len(self._proj_names)
      self._proj_count_lbl.configure(text=f"{total} project{'s' if total != 1 else ''}")
      self._proj_sel_lbl.configure(text=f"{len(sel)} selected" if sel else "")
      self._proj_all_var.set(bool(total) and len(sel) == total)
      self._proj_del_btn.configure(text=f"🗑️ Delete Selected ({len(sel)})" if sel else "🗑️ Delete Selected",
                                   state="normal" if sel else "disabled")
    except Exception:
      pass


  def _proj_delete_selected(self):
    self.delete_projects(self._proj_selected())


  def _refresh_projects_window(self):
    scroll = getattr(self, "_proj_scroll", None)
    try:
      if scroll is None or not scroll.winfo_exists():
        return
      for w in scroll.winfo_children():
        w.destroy()
    except Exception:
      return
    projs = self.list_projects()
    self._proj_names = [p["name"] for p in projs]
    if not hasattr(self, "_proj_vars"):
      self._proj_vars = {}
    for n in list(self._proj_vars):
      if n not in self._proj_names:
        del self._proj_vars[n]  # selection of deleted projects is dropped, the rest is kept
    if not projs:
      ctk.CTkLabel(scroll, text="No saved projects found.", font=ctk.CTkFont(size=15), text_color="gray").pack(pady=40)
      self._proj_update_selection()
      return
    for p in projs:
      safe = p["name"]
      var = self._proj_vars.get(safe)
      if var is None:
        var = self._proj_vars[safe] = tk.BooleanVar(value=False)
      f = ctk.CTkFrame(scroll, fg_color=("gray90", "gray15"), corner_radius=8)
      f.pack(fill="x", pady=5, padx=4)
      ctk.CTkCheckBox(f, text="", variable=var, width=28, command=self._proj_update_selection).pack(side="left", padx=(14, 2), pady=14)
      btns = ctk.CTkFrame(f, fg_color="transparent")
      btns.pack(side="right", padx=12)
      ctk.CTkButton(btns, text="📂 Open", width=90, height=34, fg_color="#2980b9",
                    command=lambda s=safe: self.open_project(s)).pack(side="left", padx=4)
      ctk.CTkButton(btns, text="🗑️", width=40, height=34, fg_color="#c0392b", hover_color="#e74c3c",
                    command=lambda s=safe: self.delete_projects([s])).pack(side="left")
      inf = ctk.CTkFrame(f, fg_color="transparent")
      inf.pack(side="left", fill="x", expand=True, padx=8, pady=10)
      ctk.CTkLabel(inf, text=safe, font=ctk.CTkFont(size=16, weight="bold"), anchor="w", justify="left", wraplength=520).pack(fill="x")
      ctk.CTkLabel(inf, text=f"Last modified: {format_time_12h(p['modified'])}", font=ctk.CTkFont(size=12),
                   text_color="gray", anchor="w").pack(fill="x")
    self._proj_update_selection()


  def delete_project(self, safe, name=None):
    return _native.delete_project(self, safe, name)

  def delete_projects(self, names):
    return _native.delete_projects(self, names)

  def open_project(self, safe):
    return _native.open_project(self, safe)

  def _confirm_clear(self):
    return messagebox.askyesno("Clear Workspace",
        "Clear everything on the workspace?\n\nYour work so far stays saved in 'Saved Projects'.")

  def _ask_project_name(self):
    return simpledialog.askstring("Save Project", "Enter Project Name:",
                                  initialvalue=getattr(self, "current_project", None) or "My Enclosure")

  def _saved_notice(self, safe):
    if hasattr(self, "toast"):
      self.toast(f"💾 Saved as '{safe}'!")
    else:
      messagebox.showinfo("Saved", f"Project saved as '{safe}'!")

  def _dialog_parent(self):
    win = getattr(self, "_proj_win", None)
    return win if win and win.winfo_exists() else self

  def _confirm_project_delete(self, names):
    msg = (f"Move project '{names[0]}' to the Recycle Bin?" if len(names) == 1
           else f"Move {len(names)} selected projects to the Recycle Bin?")
    return messagebox.askyesno("Delete", msg, parent=self._dialog_parent())

  def _delete_error(self, failed):
    messagebox.showerror("Error", "Delete failed for:\n" + "\n".join(failed), parent=self._dialog_parent())
