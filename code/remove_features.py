"""remove_features.py - removes 2D Room Stitcher, PCB Mapper and Enhance PCB Mapped Image from Red Enclosure.

Run ONCE in the project folder:   python remove_features.py
 - edits 11 files in place (a .bak_pcb backup is made of every file it changes)
 - moves the 4 backend files into  removed_features\\  (nothing is deleted)
 - prints any leftover reference at the end (CLEAN = nothing left)
Safe to run twice.
"""
import os
import re
import shutil

HERE = os.path.dirname(os.path.abspath(__file__))


def dl(*pats):
    """drop every line that matches one of the regexes"""
    def f(t):
        return "\n".join(l for l in t.split("\n") if not any(re.search(p, l) for p in pats))
    return f


def rp(old, new):
    return lambda t: t.replace(old, new)


def rx(pat, new="", flags=0):
    return lambda t: re.sub(pat, new, t, flags=flags)


def cut(start_marker, end_marker):
    def f(t):
        a, b = t.find(start_marker), t.find(end_marker)
        return t[:a] + t[b:] if 0 <= a < b else t
    return f


EDITS = {
    "main.py": [dl(r"^from pcb_mapper import", r"^from room_stitcher_2d import",
                   r"^\s+PCBMapperMixin,\s*$", r"^\s+RoomStitcher2DMixin,\s*$",
                   r"self\.init_pcb\(\)", r"self\.init_room_stitcher\(\)")],
    "canvas_ui_setup.py": [dl(r"open_room_stitcher_dialog", r"open_pcb_mapper", r"open_pcb_enhance"),
                           rp("extended hardware, 2D room stitcher, export tools,", "extended hardware, export tools,")],
    "more_tools_menu.py": [dl(r"Design & Mapping")],
    "canvas_graphics_rendering.py": [
        dl(r"^\s*self\.pcb_refresh\(\)"),
        rp('    if "pcb" in ref:  # PCB maps draw only the visible part\n'
           '      self.pcb_render(item_id)\n'
           '      if item_id == self.selected_item:\n'
           '        self.show_handles()\n'
           '      return\n', "")],
    "canvas_mouse_utils.py": [
        rp('map(self.pcb_owner, self.canvas.find_withtag("current"))', 'self.canvas.find_withtag("current")'),
        rp('map(self.pcb_owner, reversed(self.canvas.find_overlapping(x - tol, y - tol, x + tol, y + tol)))',
           'reversed(self.canvas.find_overlapping(x - tol, y - tol, x + tol, y + tol))'),
        rp('(item in self.image_refs and "pcb" not in self.image_refs[item]) or "text_note" in tags:  # eraser never wipes a PCB map',
           'item in self.image_refs or "text_note" in tags:')],
    "canvas_tools_controller.py": [
        rp('    if item in self.image_refs and "pcb" in self.image_refs[item]:\n'
           '      return self.pcb_export(item)  # PCB maps are exported as full-size PNG, not put in the component list\n', "")],
    "canvas_tools_zoom_text.py": [
        rp("(grid image, PCB view tiles)", "(grid image)"),
        rp('    x0, y0 = c.canvasx(0), c.canvasy(0)\n'
           '    for tid in getattr(self, "pcb_tiles", {}).values():\n'
           '      c.coords(tid, x0, y0)\n', ""),
        rp('        if "pcb" in self.image_refs[item]:\n'
           '          continue  # PCB maps are drawn by their own viewport poll\n', "")],
    "history.py": [
        dl(r'^\s*"pcb": ref\.get\("pcb"\),\s*$'),
        rp('      if comp.get("pcb"):\n        self.image_refs[item_id]["pcb"] = comp["pcb"]\n', "")],
    "serialization_core.py": [
        rp('"sy": ref.get("sy", 1.0),\n            "pcb": {"file": ref["pcb"]["file"], "enh": ref["pcb"]["enh"]} if "pcb" in ref else None\n',
           '"sy": ref.get("sy", 1.0)\n'),
        rp('      if c.get("pcb"):\n        self.pcb_load(c)\n      elif c["path"] in EMBEDDED_COMPONENTS:',
           '      if c.get("pcb"):\n        continue  # PCB maps were removed from the app: old projects still open, that map is skipped\n'
           '      if c["path"] in EMBEDDED_COMPONENTS:')],
    "serialization_projects.py": [
        dl(r"self\.pcb_write_files\(d\)"),
        rp("  # (PCB maps are big lossless PNGs)", ""),
        rp("  # Recycle Bin, not permanent; the folder also holds PCB map images and backups", "  # Recycle Bin, not permanent"),
        rp("self._state_dir = d  # PCB map images are read from the project folder", "self._state_dir = d")],
    "settings.py": [
        rp("micro-PCB stitching, ", ""),
        cut(" 3. COMPUTER VISION AND SPATIAL IMAGE STITCHING", " 4. MOBILE DIAGNOSTICS AND COMMAND-LINE AUTOMATION"),
        rp(" 4. MOBILE DIAGNOSTICS AND COMMAND-LINE AUTOMATION", " 3. MOBILE DIAGNOSTICS AND COMMAND-LINE AUTOMATION"),
        rp(" 5. OFFLINE SPEECH RECOGNITION AND DOCUMENT OCR", " 4. OFFLINE SPEECH RECOGNITION AND DOCUMENT OCR"),
        rp(" 6. MEDIA AUTOMATION, SECURITY, AND SYSTEM TOOLS", " 5. MEDIA AUTOMATION, SECURITY, AND SYSTEM TOOLS"),
        rx(r'^[ \t]*\("(?:2D Room Stitcher|PCB Mapper|Enhance PCB Mapped Image)",\n[^\n]*\),\n', "", re.M)],
    "Red Enclosure.spec": [
        rx(r"'(?:pcb_mapper|pcb_stitch|room_stitcher_2d|room_stitcher_core)', ?")],
}

BACKEND = ["pcb_mapper.py", "pcb_stitch.py", "room_stitcher_2d.py", "room_stitcher_core.py"]


def patch(name, ops):
    p = os.path.join(HERE, name)
    if not os.path.isfile(p):
        print("MISSING  ", name)
        return
    with open(p, "r", encoding="utf-8", newline="") as f:
        raw = f.read()
    crlf = "\r\n" in raw
    text = raw.replace("\r\n", "\n")
    new = text
    for op in ops:
        new = op(new)
    if new == text:
        print("no change", name)
        return
    shutil.copy2(p, p + ".bak_pcb")
    with open(p, "w", encoding="utf-8", newline="") as f:
        f.write(new.replace("\n", "\r\n") if crlf else new)
    print("patched  ", name)


def main():
    for name, ops in EDITS.items():
        patch(name, ops)
    dst = os.path.join(HERE, "removed_features")
    for b in BACKEND:
        s = os.path.join(HERE, b)
        if os.path.isfile(s):
            os.makedirs(dst, exist_ok=True)
            shutil.move(s, os.path.join(dst, b))
            print("moved    ", b, "-> removed_features")
    # leftover scan
    pat = re.compile(r"pcb|room_stitch|roomstitch|stitcher", re.I)
    skip = {"remove_features.py", "patch_paths.py"}
    left = []
    for root, dirs, files in os.walk(HERE):
        dirs[:] = [d for d in dirs if d not in ("removed_features", "build", "dist", "deps", "native_cpp", "models",
                                                  "platform-tools", "scrcpy_tools", "components_store", "__pycache__")]
        for fn in files:
            if fn.endswith(".py") and fn not in skip:
                p = os.path.join(root, fn)
                with open(p, "r", encoding="utf-8", errors="replace") as f:
                    for n, line in enumerate(f, 1):
                        if pat.search(line) and 'c.get("pcb")' not in line and "PCB maps were removed" not in line:
                            left.append(f"{fn}:{n}: {line.strip()[:140]}")
    print()
    if left:
        print("LEFTOVER references (send me this list):")
        print("\n".join(left))
    else:
        print("CLEAN - no reference to PCB / room stitcher left in any .py file")


if __name__ == "__main__":
    main()
