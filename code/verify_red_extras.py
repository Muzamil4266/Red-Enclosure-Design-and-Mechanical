"""Checks use a disposable database and generated images. No phone required."""
import sys
import io
import base64
import json
import sqlite3
from queue import Queue
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace as NS
from concurrent.futures import ThreadPoolExecutor
import _red_editor as ed
import _red_extras as native
from PIL import Image
import numpy as np
import ocr_imaging as scan
import phone_diag_touch as phone

def check_draw():
    class Canvas:
        def canvasx(self, x):
            return x
        canvasy = canvasx
        def insert(self, i, pos, pair):
            assert i==1 and pos=='end' and len(pair)==2
            self.points.extend(pair)
    for count in (500,1000,2000):
        c=Canvas()
        c.points=[0.,0.,2.,2.]
        a=NS(mode='draw',canvas=c,temp_line_id=1,last_x=2.,last_y=2.,selected_item=None)
        for j in range(count):
            ed.on_canvas_drag(a,NS(x=j+3.5,y=j+3.75))
        assert c.points[4:]==[v for j in range(count) for v in (j+3.5,j+3.75)]
        print('PASS:',count,'freehand updates,',len(c.points)-4,'coordinate values appended, zero full reads')
    if sys.platform=='win32' or '--tk' in sys.argv:
        import tkinter as tk
        root=tk.Tk()
        root.withdraw()
        try:
            c=tk.Canvas(root)
            for fractional in (False,True):
                # Mouse events use widget pixels. Tk converts them to canvas coordinates
                # and can round fractional widget positions before applying the origin.
                i=c.create_line(0,0,2,2,smooth=True,splinesteps=64,tags='wire')
                a=NS(mode='draw',canvas=c,temp_line_id=i,last_x=2.,last_y=2.,selected_item=None)
                expected=[0.,0.,2.,2.]
                for j in range(200):
                    x,y=(j+3.5,j+3.75) if fractional else (j+3,2*j+5)
                    expected.extend((c.canvasx(x),c.canvasy(y)))
                    ed.on_canvas_drag(a,NS(x=x,y=y))
                actual=c.coords(i)
                if actual!=expected:
                    k=next((k for k,(got,want) in enumerate(zip(actual,expected))
                            if got!=want), min(len(actual),len(expected)))
                    raise AssertionError(
                        f"Tk {root.tk.call('info','patchlevel')} {fractional=}, "
                        f"coordinate {k}, expected {expected[k:k+4]}, got {actual[k:k+4]}, "
                        f"total {len(actual)} vs {len(expected)}")
                assert c.find_withtag('wire')==(i,)
                c.delete(i)
        finally:
            root.destroy()
        print('PASS: real Tk smooth lines, integer and fractional event mapping')

def check_touch():
    assert phone.Touch is native.Touch
    device='/dev/input/event1'
    engine=phone.Touch(device,100,200,2,2,[('KEY_VOLUMEUP','Volume Up')])
    assert not engine.result()
    q=Queue()
    def send(*lines):
        for line in lines:
            q.put(line)
    syn='EV_SYN SYN_REPORT 00000000'
    send('EV_ABS ABS_MT_POSITION_X 00000004','EV_ABS ABS_MT_POSITION_Y 00000003',syn,
         '/dev/input/event2: EV_ABS ABS_MT_POSITION_Y 000000c0',syn,
         'EV_ABS ABS_MT_SLOT 00000001','EV_ABS ABS_MT_POSITION_X 0000005f',
         'EV_ABS ABS_MT_POSITION_Y 000000c1',syn,'EV_ABS ABS_MT_TRACKING_ID ffffffff',syn,
         '/dev/input/event2: EV_KEY KEY_VOLUMEUP DOWN')
    cells,keys,dots,pct,peak=engine.poll(q)
    assert cells=={(0,0),(1,1)} and keys=={'KEY_VOLUMEUP'} and len(dots)==1 and peak==2 and pct==50
    assert engine.poll(q)[2] is None and len(engine.untouched())==2
    assert engine.result()['Hardware buttons'][1]=='ok'
    assert engine.result()['Touch screen'][1]=='bad'
    engine.reset()
    assert len(engine.untouched())==4
    print('PASS: batched touch reports, peak contacts, device filtering, buttons and reset')

def check_images(tmp):
    im=Image.fromarray(np.random.default_rng(7).integers(0,256,(144,192,3),dtype=np.uint8))
    p=tmp/'page.png'
    im.save(p)
    exif=Image.Exif()
    exif[274]=6
    im.save(tmp/'rot.jpg',exif=exif)
    assert scan.load_oriented(tmp/'rot.jpg').size==(144,192)
    assert scan.load_oriented(p,90,96).size==(72,96)
    quad=[(.125,.125),(.875,.125),(.875,.875),(.125,.875)]
    assert scan.order_quad(quad[::-1])==quad
    assert scan.crop_to_quad(im,quad).size==(144,108)
    assert scan.crop_to_quad(im,scan.FULL_QUAD) is im
    assert scan.draw_crop_overlay(im,quad).tobytes()!=im.tobytes()
    results=set()
    for filt,_ in scan.FILTERS:
        out=scan.build_scanned(p,quad,filt,0,sharpen=2)
        assert out.size==(144,108) and out.mode=='RGB'
        results.add(out.tobytes())
    assert len(results)==7
    print('PASS: EXIF, rotation, crop, overlay, sharpening and seven OCR filters')
    return p.read_bytes()

def check_store(tmp,raw):
    import app_paths
    from unittest.mock import patch
    # Never point the test import at the user's live database or legacy folders.
    import importlib.util
    spec=importlib.util.spec_from_file_location('_test_components',Path(__file__).with_name('components_data.py'))
    c=importlib.util.module_from_spec(spec)
    (tmp/'components_store').mkdir()
    (tmp/'components_store'/'a.png').write_bytes(raw)
    (tmp/'components_store'/'index.json').write_text(json.dumps({'items':[['A','a.png'],['A','a.png']]}))
    (tmp/'data.py').write_text("'A': '"+base64.b64encode(raw).decode()+"',\n")
    with patch.object(app_paths,'user_path',lambda name:str(tmp/name)):
        c.__file__=str(tmp/'components_data.py')
        source=spec.loader.get_code(spec.name)
        exec(source,c.__dict__)
    s=c.EMBEDDED_COMPONENTS
    assert list(s)==['A','A (2)'] and s.raw('A')==raw
    assert s.put('A',s['A'],front=True,filename='test.png')=='A (3)'
    assert list(s.keys())[0]=='A (3)'
    s.rename('A (3)','B')
    try:
        s.rename('A','B')
    except sqlite3.IntegrityError:
        pass
    else:
        raise AssertionError('rename overwrote an entry')
    assert len(s)==3 and s.raw('B')==raw
    del s['A (2)']
    with ThreadPoolExecutor(3) as pool:
        assert all(v==raw for v in pool.map(s.raw,['A','B']*10))
    folder=tmp/'out'
    folder.mkdir()
    (folder/'test.png').write_bytes(b'existing')
    progress=[]
    assert s.export_all(folder,lambda i,n:progress.append((i,n)))==(2,[])
    assert (folder/'test.png').read_bytes()==b'existing'
    assert (folder/'test (2).png').read_bytes()==raw and progress==[(1,2),(2,2)]
    s._db.close()
    reopened=c.ComponentStore(tmp/'components.db')
    assert list(reopened)==['B','A']
    try:
        reopened.clear()
    except RuntimeError:
        pass
    else:
        raise AssertionError('clear was allowed')
    reopened._db.close()
    print('PASS: legacy import, duplicate naming, rollback, raw bytes, threaded reads, export and reopen')

if __name__=='__main__':
    if not __debug__:
        sys.exit('Use Python without -O.')
    check_draw()
    check_touch()
    with TemporaryDirectory() as temp:
        root=Path(temp)
        check_store(root,check_images(root))
