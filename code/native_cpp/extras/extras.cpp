#define NOMINMAX
#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <set>
#include <sstream>
#include <string>
namespace py = pybind11;
using namespace pybind11::literals;
using namespace std;
using O = py::object;
using S = py::str;
using D = py::dict;
using L = py::list;
using T = py::tuple;
using py::make_tuple;
using py::none;
O mod(const char *name) { return py::module_::import(name); }
string strval(py::handle x) { return S(x).cast<string>(); }
bool yes(py::handle x) {
    int i = PyObject_IsTrue(x.ptr());
    if (i < 0)
        throw py::error_already_set();
    return i;
}
#include "imaging.hpp"
#include "store.hpp"
#include "touch.hpp"
PYBIND11_MODULE(_red_extras, m) {
    bind_store(m);
    bind_touch(m);
    bind_imaging(m);
}
