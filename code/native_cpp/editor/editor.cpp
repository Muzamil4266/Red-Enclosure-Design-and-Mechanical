// Red Enclosure editor. Each call runs on its caller's thread.
// Tk operations remain on the UI thread. File workers only communicate via queues.
#define NOMINMAX
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#endif
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl/filesystem.h>
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <numeric>
#include <map>
#include <fstream>
#include <filesystem>
namespace py = pybind11;
namespace fs = std::filesystem;
using namespace pybind11::literals;
using O = py::object;
using L = py::list;
using D = py::dict;
using I = py::int_;
using S = py::str;
using V = std::vector<double>;
using Str = std::string;
using py::cast;
using py::getattr;
using py::hasattr;
using py::len;
using py::make_tuple;
using py::none;
O mod(const char *k) { return py::module_::import(k); }
O obj(py::handle h) { return py::reinterpret_borrow<O>(h); }
bool yes(py::handle h) {
    int b = PyObject_IsTrue(h.ptr());
    if (b < 0)
        throw py::error_already_set();
    return b;
}
O attr(O a, const char *k) { return getattr(a, k, none()); }
O get(O r, const char *k, O d = none()) { return r.attr("get")(k, d); }
O at(O r, int k) { return r[I(k)]; }
double n(py::handle v) {
    double x = PyFloat_AsDouble(v.ptr());
    if (PyErr_Occurred())
        throw py::error_already_set();
    return x;
}
double v(O r, int k) { return n(at(r, k)); }
int integer(py::handle h) { return cast<int>(I(obj(h))); }
double val(O r, const char *k, double d = 1) { return n(get(r, k, py::float_(d))); }
void opt(O a, const char *k) {
    if (hasattr(a, k))
        a.attr(k)();
}
O canvas(O a) { return a.attr("canvas"); }
double z(O a) {
    O x = attr(a, "current_zoom_scale");
    return yes(x) ? std::max(.01, n(x)) : 1.;
}
Str strval(O x) { return cast<Str>(S(x)); }
constexpr double rad = 3.14159265358979323846 / 180.;
O cornerMap() { return mod("canvas_graphics_geometry").attr("CORNERS"); }
O corners(O r) { return get(r, "crop", cast(V(4))); }
O image() { return mod("PIL.Image"); }
O buf() { return mod("io").attr("BytesIO")(); }
O encode(O b) { return mod("base64").attr("b64encode")(b.attr("getvalue")()).attr("decode")("ascii"); }
O pilCrop(O im, O crop) {
    double w = n(im.attr("width")), h = n(im.attr("height"));
    if (!v(crop, 0) && !v(crop, 1) && !v(crop, 2) && !v(crop, 3))
        return im;
    return im.attr("crop")(make_tuple(int(v(crop, 0) * w), int(v(crop, 1) * h),
                                      int((1 - v(crop, 2)) * w), int((1 - v(crop, 3)) * h)));
}
int turn(O a, O item, double x, double y) {
    O p = canvas(a).attr("coords")(item);
    double angle = std::atan2(y - v(p, 1), x - v(p, 0));
    return (int(std::nearbyint(n(a.attr("rot_start")) - (angle - n(a.attr("box_ang"))) / rad)) % 360 +
            360) %
           360;
}
// Pictures and embedded components share local-axis stretch and crop calculations.
void adjust(O a, O i, double dx, double dy, bool picture, bool cropping) {
    O r = a.attr(picture ? "_picture_items" : "image_refs")[i], im = r[picture ? "pil" : "pil_img"],
      old = corners(r);
    double s =
        picture ? n(r["scale"]) * z(a) : n(a.attr("item_scales").attr("get")(i, 1.)) * val(r, "base");
    double angle = rad * (picture ? n(r["rot"]) : n(a.attr("item_rotations").attr("get")(i, 0)));
    double co = std::cos(angle), si = std::sin(angle), lx = dx * co - dy * si, ly = dx * si + dy * co;
    double w = n(im.attr("width")) * s * val(r, "sx"), h = n(im.attr("height")) * s * val(r, "sy");
    double l = v(old, 0), t = v(old, 1), right = v(old, 2), b = v(old, 3), mx = 0, my = 0;
    if (w <= 0 || h <= 0)
        return;
    if (cropping) {
        O dir = cornerMap().attr("get")(a.attr("crop_corner"), make_tuple(0, 0, ""));
        if (v(dir, 0) < 0)
            l += lx / w;
        else if (v(dir, 0) > 0)
            right -= lx / w;
        if (v(dir, 1) < 0)
            t += ly / h;
        else if (v(dir, 1) > 0)
            b -= ly / h;
        auto bound = [](double x, double other) { return std::max(0., std::min(x, .9 - other)); };
        l = bound(l, right);
        right = bound(right, l);
        t = bound(t, b);
        b = bound(b, t);
        mx = ((l - v(old, 0)) - (right - v(old, 2))) * w / 2;
        my = ((t - v(old, 1)) - (b - v(old, 3))) * h / 2;
        r["crop"] = cast(V{l, t, right, b});
    } else {
        bool horizontal = attr(a, "box_op").equal(S("stretch_h"));
        const char *k = horizontal ? "sx" : "sy";
        double cur = horizontal ? w * (1 - l - right) : h * (1 - t - b);
        if (cur <= 0)
            return;
        double size = std::max(10., cur + (horizontal ? lx : ly));
        r[k] = val(r, k) * size / cur;
        (horizontal ? mx : my) = (size - cur) / 2;
    }
    canvas(a).attr("move")(i, mx * co + my * si, -mx * si + my * co);
    a.attr(picture ? "_picture_edited" : "render_image")(i);
}
#include "pictures.hpp"
#include "controller.hpp"
#include "mouse.hpp"
#include "tables.hpp"
#include "pdf.hpp"
#include "bindings.hpp"
