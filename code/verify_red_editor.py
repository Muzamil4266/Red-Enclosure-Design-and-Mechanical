"""Offline checks. Uses disposable data and replaces recycling with a test double."""
import hashlib
import json
import os
from pathlib import Path
from queue import Queue
import sys
from tempfile import TemporaryDirectory
from threading import Event
from types import SimpleNamespace as NS
from unittest.mock import Mock, patch
from PIL import Image


class Canvas:
    """Small in-memory canvas used only for tests on machines with no display."""
    def __init__(self):
        self.objects = {}
        self.seq = 0

    def __getattr__(self, name):
        if name.startswith('create_'):
            def create(*coords, **opts):
                self.seq += 1
                self.objects[self.seq] = [name[7:], list(coords), opts]
                return self.seq
            return create
        if name in ('bind', 'tag_bind', 'tag_lower', 'tag_raise', 'focus', 'focus_set', 'icursor'):
            return lambda *args, **kwargs: None
        raise AttributeError(name)

    def insert(self, i, index, pair):
        assert index == "end" and len(pair)==2
        self.objects[i][1].extend(pair)

    def coords(self, i, *args):
        if args:
            self.objects[i][1] = list(args)
        return self.objects[i][1].copy() if i in self.objects else []

    def canvasx(self, x): return x
    canvasy = canvasx
    def winfo_width(self): return 800
    def winfo_height(self): return 600
    def type(self, i): return self.objects[i][0] if i in self.objects else None
    def gettags(self, i):
        tags = self.objects[i][2].get('tags', ()) if i in self.objects else ()
        return (tags,) if isinstance(tags, str) else tags

    def find_withtag(self, tag):
        if isinstance(tag, int):
            return [tag] if tag in self.objects else []
        return [i for i in self.objects if all(t in self.gettags(i) for t in tag.split('&&'))]

    def delete(self, *args):
        for tag in args:
            for i in self.find_withtag(tag):
                del self.objects[i]

    def itemconfig(self, tag, **opts):
        for i in self.find_withtag(tag):
            self.objects[i][2].update(opts)

    def move(self, tag, dx, dy):
        for i in self.find_withtag(tag):
            self.objects[i][1] = [u+(dy if j%2 else dx) for j,u in enumerate(self.coords(i))]

    def bbox(self, i):
        xy = self.coords(i)
        return (xy[0],xy[1],xy[0]+10,xy[1]+16) if xy else None

    def cget(self,k): return 'black'


def test_editor(folder, real=None, *, hidden=False):
    from insert_picture import InsertPictureMixin
    from table_tool import TableToolMixin
    from canvas_mouse_events import CanvasMouseEventsMixin
    from canvas_tools_controller import CanvasToolsControllerMixin
    from canvas_graphics_geometry import CanvasGraphicsGeometryMixin

    class Scene(CanvasMouseEventsMixin, CanvasToolsControllerMixin, InsertPictureMixin,
                TableToolMixin, CanvasGraphicsGeometryMixin):
        def __init__(self):
            self.canvas = real if real is not None else Canvas()
            self.mode, self.pen_color, self.tool_size = 'select', 'red', 3
            self.image_refs, self.item_scales, self.item_rotations, self.stroke_w = {}, {}, {}, {}
            self.selected_item = self.box_op = self.crop_corner = None
            self.current_zoom_scale = 1.
            self.live = set()
            for name in ('commit_change','begin_change','show_handles','get_history_state',
                         'finish_text_edit','_flush_dot','aa_finish','refresh_cables',
                         'update_workspace_counter','after_cancel','render_image','center_view','toast'):
                setattr(self,name,Mock())
            self.after = Mock(return_value='timer')
            if hidden:
                self.canvas.winfo_width = self.canvas.winfo_height = lambda: 1
            if real is None:
                self._display_picture = lambda i, im: im
                self._line_height = lambda size: size + 4
            self.init_insert_picture()
            self.init_table_tool()

        def new_pen_line(self, *args): return self.canvas.create_line(*args, tags='wire')
        def remove_item(self, item): self.canvas.delete(item)

    a = Scene()
    c = a.canvas
    path = folder/'picture.png'
    Image.new('RGBA',(120,80),(22,44,11,127)).save(path)
    a._place_pictures([a._load_picture(path)])
    i = next(iter(a._picture_items))
    x,y = c.coords(i)
    assert a.pick_picture(x,y)==i and a.pick_picture(x+501,y+501) is None
    # Unmapped Tk canvases report 1x1 even if their requested size is 800x600.
    # Placement uses a minimum 200px viewport and a 40% width cap.
    viewport = c.winfo_width(), c.winfo_height()
    if viewport[0] <= 200:
        expected_width = 80
    else:
        assert viewport[0] >= 300, ('Unexpected test canvas size', viewport)
        expected_width = 120
    scale = expected_width / 120
    rec = a._picture_items[i]
    assert abs(rec['scale'] - scale) < 1e-10, (viewport, rec['scale'], scale)
    assert a._picture_size(rec)[2:] == (expected_width, int(80 * scale))
    corner = a.picture_corner_point(i,-1,-1)
    expected = (x - expected_width/2, y - 40*scale)
    assert all(abs(u-v)<1e-8 for u,v in zip(corner,expected)), (viewport, corner, expected)

    a.selected_item=i
    a.box_op='stretch_h'
    a._picture_stretch_drag(i,expected_width/4,0)
    assert abs(a._picture_items[i]['sx']-1.25)<1e-9
    a.crop_corner='cropR'
    a._picture_crop_drag(i,-expected_width/8,0)
    assert abs(a._picture_items[i]['crop'][2]-.1)<1e-8
    a._picture_hq_pass(i)
    assert a._picture_items[i]['hq']
    a.scale_picture(i,1.2)
    snap=a.get_inserted_pictures_snapshot()
    data=json.loads(json.dumps(a.get_inserted_pictures_state()))
    assert data[0]['format']=='png'
    a.clear_inserted_pictures()
    a.restore_inserted_pictures_snapshot(snap)
    assert len(a._picture_items)==1
    a.restore_inserted_pictures_state(data)
    assert a.get_inserted_pictures_state()==data
    a._delete_picture(next(iter(a._picture_items)))
    assert not a._picture_items
    print('PASS: inserted pictures, transforms, cache, snapshots and project data')

    a.table_insert(2,2)
    t=a._tables[0]
    initial=a.commit_change.call_count
    for ch in 'RedΩ':
        a.table_key(NS(keysym=ch,char=ch,state=0))
    assert t['cells'][0][0]['text']=='RedΩ'
    a.table_key(NS(keysym='Tab',char='',state=0))
    assert a.commit_change.call_count==initial+1 and a._table_cell==(0,1)
    a.table_finish_edit()
    a._add_row(t,2,1)
    a._add_col(t,2,1)
    assert len(t['cells'])==3 and all(len(row)==3 for row in t['cells'])
    px=t['_xs'][1]
    py=t['_ys'][0]+10
    assert a.table_press(px,py)
    old=t['cw'][0]
    a.table_drag(px+10,py)
    a.table_release()
    assert abs(t['cw'][0]-old-10)<1e-7
    a.table_zoom_live()
    saved=a.get_tables_state()
    a.current_zoom_scale=2
    a.restore_tables_state(saved)
    assert abs(a._tables[0]['ox']-2*saved[0]['ox'])<1e-7
    assert a._tables[0]['cells']==saved[0]['cells']
    a.table_delete(a._tables[0])
    assert not a._tables
    print('PASS: table entry, single undo commit, navigation, resize and zoom restore')

    a.mode='draw'
    a.on_canvas_press(NS(x=10,y=11))
    a.on_canvas_drag(NS(x=30,y=50))
    a.on_canvas_drag(NS(x=45,y=55))
    line=a.temp_line_id
    assert list(c.coords(line))==[10,11,30,50,45,55]
    a.on_canvas_release(None)
    assert a.temp_line_id is None
    a.mode='box'
    a.on_canvas_press(NS(x=90,y=85))
    a.on_canvas_drag(NS(x=20,y=20))
    box=a.temp_box_id
    a.on_canvas_release(None)
    assert c.coords(box)==[20,20,90,20,90,85,20,85]
    a.selected_item=box
    a.box_op='resize'
    a.box_transform(124,128)
    assert c.coords(box)[4:6]==[124,128]
    i=c.create_image(100,100,tags='component')
    a.selected_item=i
    a.image_refs[i]={'pil_img':Image.new('RGBA',(60,50))}
    a.rotate_selected(-15)
    assert a.item_rotations[i]==345
    a.scale_specific_item(i,1.5)
    assert a.item_scales[i]==1.5
    a.crop_corner='cropL'
    a.crop_drag(5,0)
    assert 0<a.image_refs[i]['crop'][0]<.1
    print('PASS: mouse press, drag, release, freehand line, box and component edits')


def test_pdf(folder):
    import _red_workers
    from pdf_duplicate_cleaner import PdfDuplicateCleanerUI, sampled_hash, full_hash
    sub=folder/'sub'
    sub.mkdir()
    keep,copy,edited=folder/'original.pdf',sub/'copy.PDF',folder/'edit.pdf'
    data=b'%PDF-'+bytes(1200000)
    for p in (keep,copy,edited):
        p.write_bytes(data)
    os.utime(keep,(1700000000,1700000000))
    os.utime(copy,(1600000000,1600000000))
    with edited.open('r+b') as stream:
        stream.seek(90000)
        stream.write(b'x')
    os.utime(edited,(1600000000,1600000000))
    ui=object.__new__(PdfDuplicateCleanerUI)
    ui.msg_q=Queue()
    ui.cancel=Event()
    ui.selected_folder=str(folder)
    def result():
        while not ui.msg_q.empty():
            msg=ui.msg_q.get_nowait()
            if msg[0]!='progress':
                assert msg[0]!='error',msg
                return msg
        raise AssertionError('Worker sent no result')
    assert sampled_hash(str(keep),len(data))==sampled_hash(str(edited),len(data))
    assert full_hash(str(keep),ui.cancel)==hashlib.blake2b(data,digest_size=20).hexdigest()
    with patch.object(_red_workers,'recycle_file',return_value=(True,'')) as recycle:
        ui.scan_worker(False)
        msg=result()
        assert msg[0]=='groups' and msg[3:]==(3,3,0),msg
        ui.groups=msg[1]
        assert len(ui.groups[0]['duplicates'])==2
        ui.delete_worker([str(edited),str(keep)])
        assert len(result()[2])==2
        recycle.assert_not_called()
        ui.scan_worker(True)
        ui.groups=result()[1]
        assert ui.groups==[{'original':str(keep),'duplicates':[str(copy)]}],ui.groups
        ui.delete_worker([str(copy)])
        assert result()[1]==[str(copy)]
        recycle.assert_called_once_with(str(copy))
        copy.write_bytes(b'changed')
        ui.delete_worker([str(copy)])
        assert len(result()[2])==1 and recycle.call_count==1
        ui.cancel.set()
        ui.scan_worker(True)
        assert ui.msg_q.empty()
    print('PASS: fast and exact PDF scans, newest copy kept, changed files blocked, cancellation and simulated recycling')


if __name__=='__main__':
    if not __debug__:
        sys.exit('Use Python without -O to run checks.')
    import _red_editor as native
    assert native.__file__.endswith(('.pyd','.so'))
    sys.modules['components_data']=NS(EMBEDDED_COMPONENTS={})
    with TemporaryDirectory() as tmp:
        test_editor(Path(tmp))
        test_editor(Path(tmp), hidden=True)
        print('PASS: full-size and unmapped canvas placement')
        test_pdf(Path(tmp))
        if sys.platform=='win32' or '--tk' in sys.argv:
            import tkinter as tk
            root=tk.Tk()
            root.withdraw()
            try:
                test_editor(Path(tmp),tk.Canvas(root,width=800,height=600,bg='black'))
            finally:
                root.destroy()
    print('PASS: native editor checks complete')
