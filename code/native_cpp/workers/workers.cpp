// C++ host for Red Enclosure's two required native engines.
#ifdef _WIN32
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#else
#include <dlfcn.h>
#endif
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl/filesystem.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <thread>
#include <vector>
namespace py=pybind11;
namespace fs=std::filesystem;
using namespace pybind11::literals;
using O=py::object;
using U=unsigned long long;
using B=unsigned char;
using V=std::vector<double>;
using Point=std::pair<double,double>;
using Points=std::vector<Point>;
using Cancel=int(*)();
using Sin=double(*)(double);
using Fma=double(*)(double,double,double);
using std::vector;
using std::string;
using std::min;
using std::max;
using py::make_tuple;
static constexpr double pi=3.14159265358979323846;
static void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
static double num(py::handle x){return py::cast<double>(x);}
static int integer(py::handle x){return py::cast<int>(x);}
static O module(const char* name){return py::module_::import(name);}
struct Library {
#ifdef _WIN32
    HMODULE h;
    Library(const fs::path& p):h(LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32)){
        if(!h) throw std::runtime_error("Cannot load "+p.u8string()+" (Windows "+std::to_string(GetLastError())+")");
    }
    void* get(const char* key){return reinterpret_cast<void*>(GetProcAddress(h,key));}
#else
    void* h;
    Library(const fs::path& p):h(dlopen(p.c_str(),RTLD_NOW|RTLD_LOCAL)){if(!h)throw std::runtime_error(dlerror());}
    void* get(const char* key){return dlsym(h,key);}
#endif
    template<typename T> T symbol(const char* key){
        auto address=get(key);
        if(!address)throw std::runtime_error(string("Missing native export: ")+key);
        return reinterpret_cast<T>(address);
    }
};
static int (*red_path)(const double*,int,int,double*,int,const double*);
static int (*red_inside)(const double*,int,const double*);
static void (*red_shape)(const double*,int,const double*,double*);
static void (*red_cables)(const double*,int,const double*,B*);
static int (*dup_gray)(const B*,int,U,B*);
static int (*dup_resize)(const B*,int,int,B*,int,B*,double*,int*,Sin,int);
static U (*dup_hash)(const B*,Fma);
static void (*dup_signature)(B*);
static int (*dup_compare)(const B*,double,const B*,double,double*);
static int (*dup_candidates)(const U*,int,int*,int*,int*,Cancel);
static int (*dup_verify)(const B* const*,const double*,const U*,int,int*,int*,U,Cancel,U*);
static void load(){
    auto sys=module("sys");
    auto root=py::hasattr(sys,"_MEIPASS")?sys.attr("_MEIPASS").cast<fs::path>():
              module("importlib.util").attr("find_spec")("red_native").attr("origin").cast<fs::path>().parent_path();
    auto bin=fs::absolute(root)/"native_bins";
#ifdef _WIN32
    Library canvas(bin/"red_core.dll"),dup(bin/"duplicate_engine.dll");
#else
    Library canvas(bin/"red_core.so"),dup(bin/"duplicate_engine.so");
#endif
    require(canvas.symbol<int(*)()>("red_version")()==1 && dup.symbol<int(*)()>("dup_version")()==1,"Red Enclosure native ABI mismatch");
#define LOAD(lib,fn) fn=lib.symbol<decltype(fn)>(#fn)
    LOAD(canvas,red_path);LOAD(canvas,red_shape);LOAD(canvas,red_inside);LOAD(canvas,red_cables);
    LOAD(dup,dup_gray);LOAD(dup,dup_resize);LOAD(dup,dup_hash);LOAD(dup,dup_signature);
    LOAD(dup,dup_compare);LOAD(dup,dup_candidates);LOAD(dup,dup_verify);
#undef LOAD
}
#include "canvas.hpp"
#include "render.hpp"
#include "photos.hpp"
#include "recycle.hpp"
PYBIND11_MODULE(_red_workers,m){
    load();
    register_canvas(m);
    register_render(m);
    register_photos(m);
    register_recycle(m);
}
