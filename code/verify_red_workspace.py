"""Test installed native workspace methods on an isolated canvas and disposable project folder."""
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace
import json
import tkinter as tk
import tkinter.font
from unittest.mock import Mock
from PIL import Image


def verify(canvas):
    import _red_workspace as native
    import serialization_projects as projects
    from history import HistoryManagerMixin
    from serialization_core import SerializationCoreMixin
    from canvas_tools_zoom_text import CanvasToolsZoomTextMixin

    class Workspace(CanvasToolsZoomTextMixin, HistoryManagerMixin, SerializationCoreMixin,
                    projects.SerializationProjectsMixin):
        def __init__(self):
            self.canvas = canvas
            self.undo_stack, self.redo_stack = [], []
            self.selected_item = self.editing_text = self.pre_state = self.current_project = None
            self._zoom_job = self._autosave_job = None
            self._skip_aa = self._dirty = False
            self.current_zoom_scale = 1.
            self._grid_origin = [0., 0.]
            self.live = set()
            self.image_refs, self.item_scales, self.item_rotations = {}, {}, {}
            self.stroke_w, self.aa_ids, self.aa_tk = {}, {}, {}
            for name in ('show_handles','render_image','schedule_aa_all','after_cancel','clear_hover',
                         'aa_render','title','toast','center_view','_refresh_projects_window',
                         '_show_updated','_saved_notice','univ_zoom_slider','zoom_label'):
                setattr(self, name, Mock())
            self.after = Mock(return_value='timer')
            self.text_meta_reset()

        def stroke_items(self):
            return list(self.stroke_w)

        def is_shape(self, i):
            return 'polygon' == canvas.type(i)

        def is_spring(self, i):
            return 'spring_shape' in canvas.gettags(i)

    assert native.__file__.endswith(('.pyd','.so'))
    a = Workspace()
    assert a._state_is_empty(a.get_state()) and not a.perform_undo()
    a.begin_change()
    i = a.text_create(80, 120, 'Red नमस्ते\nTest', 'white', 14, [[0, 3, 'red']])
    a.commit_change()
    assert len(a._text_hl_rects[i]) == 1
    a._text_begin_edit(i)
    a._text_insert(i, 1, 'ab')
    assert a.text_hl_of(i) == [[0, 5, 'red']]
    a._text_delete(i, 1, 2)
    assert a.text_hl_of(i) == [[0, 3, 'red']]
    a._text_select_word(i, 1)
    assert a._text_selection(i) == (0, 2)
    a.text_set_highlight('blue')
    a.text_size_change(2)
    a.finish_text_edit()
    assert a.get_state()['texts'][0]['size'] == 16
    assert a.perform_undo() and a.get_state()['texts'][0]['size'] == 14
    assert a.perform_redo() and a.get_state()['texts'][0]['hl'] == [[0, 3, 'blue']]
    a.on_universal_slider_zoom('50')
    assert a._zoom_goal == 1.0
    a._zoom_anim_step()
    print('PASS: native text editing, highlighting, undo and redo')
    state = a.get_state()
    for key in ('wires','boxes','circles','stars','springs','cables'):
        state[key] = [dict(coords=[0.,0.,30.,50.,100.,10.], color='red', width=3.)]
    a.set_state(state)
    assert len(a.stroke_items()) == 6
    h = a.get_history_state()
    assert len(h['strokes']) == 6
    a.restore_history_state(h)
    assert len(a.stroke_items()) == 6
    i = canvas.create_image(40, 50, tags='component')
    a.image_refs[i] = dict(path='demo',pil_img=Image.new('RGBA',(32,16)),base=1.)
    a.item_scales[i] = 1.
    a.item_rotations[i] = 30
    h = a.get_history_state()
    a.apply_zoom(2.)
    a._zoom_live_render()
    a.finalize_zoom()
    assert a.item_scales[i] == 2 and a.current_zoom_scale == 2
    assert all(v == 6 for v in a.stroke_w.values())
    expected = a.get_state()['components'][0]
    a.restore_history_state(h)
    got = a.get_state()['components'][0]
    for key in ('x', 'y', 'scale', 'rotation'):
        assert abs(expected[key] - got[key]) < 1e-7
    assert a._apply_zoom_xf(h) == h
    print('PASS: shapes, cables, image snapshots, zoom and history transforms')
    a.set_state(state)
    assert not a.image_refs
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp) / 'test projects'
        projects.PROJECTS_DIR = str(base)
        projects.messagebox = Mock()
        projects.send2trash = Mock()
        try:
            a._project_paths('../outside')
        except ValueError:
            pass
        else:
            raise AssertionError('Unsafe project path accepted')
        assert a._project_safe_name(' A?* B ') == 'A B'
        assert a.autosave_project()
        assert a.current_project == 'Enclosure 001'
        folder, file = a._project_paths(a.current_project)
        expected = a.get_state()
        assert json.loads(Path(file).read_text()) == expected
        assert a.list_projects()[0]['name'] == 'Enclosure 001'
        a.new_project()
        assert not a.autosave_project()
        a.open_project('Enclosure 001')
        assert a.get_state() == expected
        a._ask_project_name = lambda: 'New Project'
        a.save_project()
        assert a.current_project == 'New Project'
        a._choose_import = a._choose_export = lambda: str(base / 'export.json')
        a.save_circuit()
        a.new_project()
        a.load_circuit()
        assert a.get_state() == expected
        a.flush_autosave()
        a._confirm_project_delete = lambda names: False
        a.delete_project('New Project')
        projects.send2trash.assert_not_called()
        a._confirm_project_delete = lambda names: True
        a.delete_projects(['New Project'])
        projects.send2trash.assert_called_once_with(str(base / 'New Project'))
        projects.messagebox.showerror.assert_not_called()
        print('PASS: project save/open, JSON round trip, autosave, path checks and simulated recycling')


def main():
    if not __debug__:
        sys.exit('Run without Python optimization so all checks are enabled.')
    # No real database, project files or recycling operations are used.
    sys.modules['components_data'] = SimpleNamespace(EMBEDDED_COMPONENTS={})
    root = tk.Tk()
    root.withdraw()
    try:
        verify(tk.Canvas(root, width=640, height=480, bg='black'))
    finally:
        root.destroy()


if __name__ == '__main__':
    main()
