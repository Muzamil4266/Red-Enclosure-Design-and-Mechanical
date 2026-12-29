"""Run with python Red_Lean_Build_v3.zip inside Red Enclosure's code folder."""
import argparse, ast, csv, hashlib, json, os, re, shutil, sqlite3, subprocess, sys, sysconfig, tempfile, zipfile
from pathlib import Path
from collections import defaultdict
from datetime import datetime
from importlib.metadata import version

APP = 'Red Enclosure'
SPEC = APP + '.spec'
ISS = 'Red_Enclosure_Setup.iss'
MIB = 1024**2
ADB = ('adb.exe','AdbWinApi.dll','AdbWinUsbApi.dll')
NATIVE = ('native_bins/red_core.dll','native_bins/duplicate_engine.dll',
          'native_bins/ocr_engine.dll','native_bins/onnxruntime.dll',
          'ocr_models/det.onnx','ocr_models/rec.onnx','ocr_models/keys.txt')
def check(ok,msg):
    if not ok:
        raise RuntimeError(msg)

def copy(src,dst):
    check(src.is_file() and src.stat().st_size>0, 'Missing or empty file: '+str(src))
    dst.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(src,dst)

def tests(root):
    tree=ast.parse((root/'self_test.py').read_text(encoding='utf-8-sig'))
    values={n.targets[0].id:ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign)
            and isinstance(n.targets[0],ast.Name) and n.targets[0].id in ('PACKAGES','MODULES')}
    modules=sorted(set(values['MODULES']+['self_test','app_paths','red_native','duplicate_native']))
    check(all(x.isidentifier() for x in modules),'Unexpected source name in self_test.py')
    return modules,[x[0] for x in values['PACKAGES']]

def choose_tools(root):
    candidates=[p.parent for p in (root/'scrcpy_tools').rglob('scrcpy.exe')
                if (p.parent/'scrcpy-server').is_file()]
    check(candidates,'Need scrcpy.exe and scrcpy-server together under scrcpy_tools.')
    def key(p):
        m=re.search(r'v(\d+(?:\.\d+)*)',p.name.lower())
        return tuple(map(int,m[1].split('.'))) if m else (0,)
    return max(candidates,key=lambda p:(key(p),str(p)))

def seed_db(src,dst):
    check(src.is_file(),'Missing components.db')
    with sqlite3.connect(src.resolve().as_uri()+'?mode=ro',uri=True) as conn:
        count=conn.execute('select count(*) from components').fetchone()[0]
        check(count>0,'Component database is empty')
        conn.execute('VACUUM INTO ?', (str(dst),))
    conn.close()
    with sqlite3.connect(dst) as db:
        check(db.execute('pragma quick_check').fetchone()==('ok',),'Database integrity failed')
        check(db.execute('select count(*) from components').fetchone()[0]==count,'Component count changed')
    db.close()
    print('Components:',count,'| compacted seed: %.1f MiB'%(dst.stat().st_size/MIB))

def stage(root,work):
    modules,packages=tests(root)
    for name in modules+['main']:
        copy(root/(name+'.py'),work/(name+'.py'))
    # Native extension names are selected from application imports, never from a wildcard.
    names={'_red_workers','_red_editor','_red_workspace'}
    for f in work.glob('*.py'):
        for n in ast.walk(ast.parse(f.read_text(encoding='utf-8-sig'))):
            imports=[a.name for a in n.names] if isinstance(n,ast.Import) else (
                [n.module] if isinstance(n,ast.ImportFrom) and n.module else [])
            names.update(x for x in imports if x.startswith('_red_'))
    suffix=sysconfig.get_config_var('EXT_SUFFIX')
    for name in sorted(names):
        copy(root/(name+suffix),work/(name+suffix))
    print('Required native extensions:',', '.join(sorted(names)))
    assets=['realistic_eye.py','components.db']
    def add(src,dest):
        copy(src,work/dest)
        assets.append(dest)
    for name in (*NATIVE,'app_icon.ico','flatten.exe'):
        add(root/name,name)
    seed_db(root/'components.db',work/'components.db')
    tools=choose_tools(root)
    print('Mirroring runtime:',tools)
    # Both discovery functions search platform-tools. Use exactly one matched ADB trio.
    adb=tools if all((tools/x).is_file() for x in ADB) else root/'platform-tools'
    for name in ADB:
        add(adb/name,'platform-tools/'+name)
    for name in ('scrcpy.exe','scrcpy-server'):
        add(tools/name,'platform-tools/'+name)
    for f in sorted(tools.iterdir()):
        lower=f.name.lower()
        if f.is_file() and (re.fullmatch(r'(?:avcodec|avdevice|avfilter|avformat|avutil|swresample|swscale|libusb|sdl2|sdl3|libwinpthread|libgcc_s_seh|libstdc\+\+|libiconv|zlib1|libhidapi)[\d.-]*\.dll',lower)
                            or lower.startswith(('license','copying','notice')) or lower=='icon.png'):
            add(f,'platform-tools/'+f.name)
    for f in (root/'platform-tools').glob('*'):
        if f.name.lower().startswith(('notice','license','copying')) and f.is_file():
            add(f,'platform-tools/adb-'+f.name)
    manifest=dict(assets=assets,modules=modules,packages=packages,extensions=sorted(names))
    (work/'runtime.json').write_text(json.dumps(manifest,indent=2),encoding='utf8')
    return manifest

def remove_staged_caches(bundle):
    # Frozen imports can create caches after COLLECT. Only inspect this temporary output.
    for file in list(bundle.rglob('*')):
        parts=file.relative_to(bundle).as_posix().casefold().split('/')
        if file.is_file() and file.suffix.casefold() in ('.pyc','.pyo') and (
                '__pycache__' in parts or any(x.endswith(('.dist-info','.egg-info')) for x in parts)):
            check(bundle.resolve() in file.resolve().parents,'Unexpected external cache path')
            file.unlink()
    for folder in sorted(bundle.rglob('__pycache__'),key=lambda x:len(x.parts),reverse=True):
        if folder.is_dir() and not folder.is_symlink() and not any(folder.iterdir()):
            folder.rmdir()

def audit(bundle,manifest,out):
    internal=bundle/'_internal'
    problems=[]
    def require(ok,message):
        if not ok:
            problems.append(message)
    require((bundle/(APP+'.exe')).is_file(),'No main executable')
    for rel in manifest['assets']:
        require((internal/rel).is_file(),'Missing asset '+rel)
    for name in manifest['extensions']:
        require(len(list(internal.glob(name+'*.pyd')))==1,'Missing or ambiguous extension '+name)
    require(any((internal/'faster_whisper'/'assets').glob('*.onnx')),'Whisper voice detector missing')
    groups=defaultdict(int)
    duplicates=defaultdict(list)
    files=[]
    for f in bundle.rglob('*'):
        if not f.is_file():continue
        name=f.relative_to(bundle).as_posix()
        parts=name.lower().split('/')
        require(not set(parts)&{'native_cpp','saved_projects','recordings','__pycache__','scrcpy_tools',
              'screen_recorder.py','paths.json','scrcpy_paths.json','self_test_report.txt','model.bin',
              'ffmpeg.exe','ffprobe.exe','torch','paddle','paddleocr','scipy','matplotlib','sklearn',
              'pandas','pyqt5','pyqt6','pyside6'},'Unexpected content: '+name)
        require(not name.lower().endswith(('.pdb','.obj','.cpp','.a','.lib','.bak','.onnx.data.tmp')),
              'Unneeded build input: '+name)
        if parts[0]=='_internal':
            require(parts[1] not in ('models','settings.json','audio_to_text_models.json','audio_to_text_settings.json'),
                  'Local user state in bundle: '+name)
        size=f.stat().st_size
        files.append((size,name))
        groups[parts[1] if len(parts)>1 else parts[0]]+=size
        if size>=MIB:
            with f.open('rb') as stream:
                duplicates[hashlib.file_digest(stream,'sha256').hexdigest()].append((size,name))
    total=sum(groups.values())
    with (out/'files.csv').open('w',newline='',encoding='utf-8-sig') as fp:
        writer=csv.writer(fp);writer.writerow(['bytes','relative_path']);writer.writerows(sorted(files,reverse=True))
    report=['Installed payload (before uninstaller and user data): %.2f MiB'%(total/MIB),'','By top-level file or directory']
    report+=['%9.2f MiB  %s'%(v/MIB,k) for k,v in sorted(groups.items(),key=lambda t:-t[1])]
    report+=['','Identical files of at least 1 MiB (review only, paths may be required)']
    report+=['%.2f MiB each  %s'%(g[0][0]/MIB,' | '.join(x[1] for x in g)) for g in duplicates.values() if len(g)>1]
    (out/'size.txt').write_text('\n'.join(report)+'\n',encoding='utf8')
    print('\n'.join(report[:18]))
    if problems:
        (out/'audit_errors.txt').write_text('\n'.join(problems),encoding='utf8')
        raise RuntimeError('Bundle audit found %d problem(s). See audit_errors.txt\n'%len(problems)
                           +'\n'.join(problems[:12]))
    return total

def run(args,cwd,log,env=None,timeout=None):
    print('Running',args[0],*args[1:],flush=True)
    with log.open('wb') as fp:
        proc=subprocess.run([str(x) for x in args],cwd=cwd,stdout=fp,stderr=subprocess.STDOUT,env=env,timeout=timeout)
    if proc.returncode:
        print(log.read_text(encoding='utf8',errors='replace')[-2400:])
        raise RuntimeError('Command failed. See '+str(log))

def smoke(bundle,work,out):
    env=dict(os.environ, LOCALAPPDATA=str(work/'profile'),APPDATA=str(work/'roaming'),
             PYTHONNOUSERSITE='1',HF_HOME=str(work/'hf'),HF_HUB_OFFLINE='1')
    for k in ('PYTHONHOME','PYTHONPATH','RE_NATIVE_BIN_DIR','RE_OCR_MODELS_DIR','ADB','SCRCPY_SERVER_PATH'):
        env.pop(k,None)
    env['PATH']=os.pathsep.join([str(Path(os.environ['SystemRoot'])/'System32'),os.environ['SystemRoot']])
    exe=bundle/(APP+'.exe')
    for n in ('adb','scrcpy'):
        run([bundle/'_internal'/'platform-tools'/(n+'.exe'),'--version' if n=='scrcpy' else 'version'],
             bundle,out/(n+'.log'),env,45)
    report=work/'profile'/APP/'self_test_report.txt'
    try:
        run([exe,'--self-test'],bundle,out/'frozen.log',env,420)
    finally:
        if report.exists():shutil.copyfile(report,out/report.name)
    check(report.exists() and 'PASS: 0 failure(s)' in report.read_text(encoding='utf8'),'Frozen self-test failed')
    probe=work/'check_runtime.py'
    probe.write_text("""from pathlib import Path
import sys
from PIL import Image
import ocr_imaging, glcontext.wgl, av, fitz
from huggingface_hub import snapshot_download
from faster_whisper.vad import get_vad_model
get_vad_model()
im=Image.new('RGB',(120,100),'white')
assert ocr_imaging.process_page(im,2,'auto').size==im.size
doc=fitz.open()
page=doc.new_page()
page.insert_text((50,80),'Red Enclosure PDF test')
data=doc.tobytes()
doc.close()
with fitz.open(stream=data,filetype='pdf') as reopened:
    assert 'Red Enclosure PDF test' in reopened[0].get_text()
    assert reopened[0].get_pixmap().width>0
Path(__file__).with_suffix('.ok').write_text('ok')
""",encoding='utf8')
    run([exe,probe],bundle,out/'probe.log',env,180)
    check(probe.with_suffix('.ok').is_file(),'Runtime smoke test could not complete')
    print('PASS: frozen app, OCR, voice detector, PDF and bundled phone executables')

def inno():
    candidates=[shutil.which('ISCC.exe')]
    for k in ('LOCALAPPDATA','ProgramFiles(x86)','ProgramFiles'):
        if os.getenv(k):
            base=Path(os.environ[k])
            if k=='LOCALAPPDATA':base/='Programs'
            candidates.append(base/'Inno Setup 6'/'ISCC.exe')
    return next((Path(p) for p in candidates if p and Path(p).is_file()),None)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--folder-only',action='store_true',help='Build the portable folder without Inno Setup')
    args=parser.parse_args()
    check(os.name=='nt' and sys.version_info[:2]==(3,13) and sys.maxsize>2**32,'Use your Windows 64-bit Python 3.13.')
    root=Path.cwd()
    check((root/'main.py').is_file() and (root/'self_test.py').is_file(),'Run in the application code folder.')
    check(version('pyinstaller').split('.')[0]=='6','Use PyInstaller 6.')
    iscc=inno()
    check(args.folder_only or iscc,'Inno Setup 6 not found. Use --folder-only for portable output.')
    out=root/'dist'/datetime.now().strftime('lean-%Y%m%d-%H%M%S')
    out.mkdir(parents=True)
    print('Build reports and output:',out)
    with tempfile.TemporaryDirectory(prefix='re-build-') as tmp:
        work=Path(tmp)
        with zipfile.ZipFile(sys.argv[0]) as z:
            for name in (SPEC,ISS):
                (work/name).write_bytes(z.read(name))
        manifest=stage(root,work)
        shutil.copyfile(work/'runtime.json',out/'runtime.json')
        run([sys.executable,'-E','-m','PyInstaller','--clean','--noconfirm',SPEC],work,out/'build.log')
        bundle=work/'dist'/APP
        remove_staged_caches(bundle)
        audit(bundle,manifest,out)
        smoke(bundle,work,out)
        remove_staged_caches(bundle)
        audit(bundle,manifest,out)
        if not args.folder_only:
            run([iscc,ISS],work,out/'inno.log')
            setup=work/'dist'/'Red_Enclosure_Setup.exe'
            shutil.move(setup,out/setup.name)
            note='Compressed installer: %.2f MiB'%((out/setup.name).stat().st_size/MIB)
            with (out/'size.txt').open('a',encoding='utf8') as fp:fp.write(note+'\n')
            print(note)
        else:
            shutil.move(bundle,out/APP)
    print('PASS. Output:',out)

if __name__=='__main__':
    try:main()
    except Exception as exc:sys.exit('BUILD STOPPED: '+str(exc))
