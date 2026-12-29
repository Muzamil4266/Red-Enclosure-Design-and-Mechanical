"""Build the C++ workers for the exact interpreter running this file."""
import ctypes
import os
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import sysconfig


def build():
    src=Path(__file__).resolve().parent
    root=src.parents[1]
    compiler=shutil.which("g++")
    if not compiler:
        sys.exit("MinGW-w64 g++ is not on PATH. Open CMD with your WinLibs bin directory on PATH.")
    include=Path(sysconfig.get_path("include"))
    if not (include/"Python.h").is_file():
        sys.exit("Install the development headers for the Python used by this CMD window.")
    if platform.python_implementation()!="CPython" or struct.calcsize("P")!=8 or sysconfig.get_config_var("Py_GIL_DISABLED"):
        sys.exit("Use the regular 64-bit CPython build.")
    output=root/("_red_editor"+sysconfig.get_config_var("EXT_SUFFIX"))
    command=[compiler,"-std=c++17","-finput-charset=UTF-8","-fexec-charset=UTF-8","-O1","-ffp-contract=off","-shared","-DNDEBUG",
             "-I"+str(include),"-I../workers/include","editor.cpp","-o",str(output)]
    if os.name=="nt":
        target=subprocess.check_output([compiler,"-dumpmachine"],text=True).strip()
        if not target.startswith("x86_64") or "mingw" not in target:
            sys.exit("Expected a 64-bit MinGW-w64 compiler, found "+target)
        dll=ctypes.create_unicode_buffer(32768)
        getname=ctypes.windll.kernel32.GetModuleFileNameW
        getname.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p,ctypes.c_uint]
        if not getname(sys.dllhandle,dll,len(dll)):
            sys.exit("Cannot locate the active Python DLL.")
        command+=["-Wa,-mbig-obj","-static","-static-libgcc","-static-libstdc++","-pthread",
                  dll.value,"-lole32","-lshell32","-luuid","-s"]
    else:
        command+=["-fPIC","-fvisibility=hidden","-pthread","-ldl"]
    print("Building",output.name,"with",compiler,flush=True)
    subprocess.run(command,cwd=src,check=True)
    print("Built",output.name,flush=True)


if __name__=="__main__":
    build()
