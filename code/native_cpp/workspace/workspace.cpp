#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#endif
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl/filesystem.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <iomanip>
namespace py = pybind11;
namespace fs = std::filesystem;
using namespace pybind11::literals;
using O = py::object;
using D = py::dict;
using L = py::list;
using S = py::str;
using py::cast;
using py::getattr;
using py::hasattr;
using py::int_;
using py::len;
using py::make_tuple;
using py::none;
O mod(const char *n) { return py::module_::import(n); }
O attr(O a, const char *k) { return getattr(a, k, none()); }
bool yes(py::handle x) {
    int r = PyObject_IsTrue(x.ptr());
    if (r < 0)
        throw py::error_already_set();
    return r;
}
double num(py::handle x) {
    double d = PyFloat_AsDouble(x.ptr());
    if (PyErr_Occurred())
        throw py::error_already_set();
    return d;
}
O at(O a, int i) { return a[int_(i)]; }
O get(O a, const char *k, O d = none()) { return a.attr("get")(k, d); }
double val(O a, const char *k, double d = 1) { return num(get(a, k, py::float_(d))); }
O rows(O st, const char *k) { return get(st, k, L()); }
O obj(py::handle h) { return py::reinterpret_borrow<O>(h); }
O crop(O r) { return get(r, "crop", cast(std::vector<double>(4))); }
void optional(O a, const char *k) {
    if (hasattr(a, k))
        a.attr(k)();
}
void cancel(O a, const char *k) {
    O job = attr(a, k);
    if (yes(job)) {
        try {
            a.attr("after_cancel")(job);
        } catch (py::error_already_set &) {
        }
    }
    a.attr(k) = none();
}
void reset_history(O a) {
    a.attr("undo_stack").attr("clear")();
    a.attr("redo_stack").attr("clear")();
    a.attr("pre_state") = none();
}
struct Shape {
    const char *tag, *group;
};
constexpr Shape shapes[] = {{"wire", "wires"},           {"box_shape", "boxes"},
                            {"circle_shape", "circles"}, {"star_shape", "stars"},
                            {"spring_shape", "springs"}, {"cable_shape", "cables"}};
O capture(O a, bool history) {
    O c = a.attr("canvas"), scales = a.attr("item_scales"), rotations = a.attr("item_rotations"),
      widths = a.attr("stroke_w");
    L components, texts, strokes;
    D state("components"_a = components, "texts"_a = texts);
    if (history) {
        state["strokes"] = strokes;
        state["_xf"] = py::tuple(getattr(a, "_zoom_xf", make_tuple(1., 0., 0.)));
    }
    D refs = a.attr("image_refs");
    for (auto kv : refs) {
        O i = obj(kv.first), r = obj(kv.second), xy = c.attr("coords")(i);
        if (!yes(xy))
            continue;
        D item("path"_a = r["path"], "x"_a = at(xy, 0), "y"_a = at(xy, 1),
               "scale"_a = scales.attr("get")(i, 1.), "rotation"_a = rotations.attr("get")(i, 0),
               "sx"_a = val(r, "sx"), "sy"_a = val(r, "sy"), "crop"_a = L(crop(r)));
        if (history) {
            item["pil_img"] = get(r, "pil_img");
            item["orig_pil"] = get(r, "orig_pil");
            item["base"] = val(r, "base");
        } else
            item["id"] = i;
        components.append(item);
    }
    if (history) {
        for (auto id : a.attr("stroke_items")()) {
            O i = obj(id), type = c.attr("type")(i);
            if (!yes(type))
                continue;
            O tags = c.attr("gettags")(i);
            bool closed = tags.contains("box_shape") || tags.contains("circle_shape") ||
                          tags.contains("star_shape");
            O fill = c.attr("itemcget")(i, "fill");
            strokes.append(D("type"_a = type, "coords"_a = L(c.attr("coords")(i)),
                             "tags"_a = L(tags), "width"_a = widths.attr("get")(i, 2.),
                             "outline"_a = (closed ? c.attr("itemcget")(i, "outline") : fill),
                             "fill"_a = (closed ? fill : O(S("")))));
        }
    } else
        for (auto shape : shapes) {
            L group;
            for (auto id : c.attr("find_withtag")(shape.tag)) {
                O i = obj(id), xy = c.attr("coords")(i);
                if (!yes(xy))
                    continue;
                bool outline = yes(a.attr("is_shape")(i)) && !yes(a.attr("is_spring")(i));
                group.append(D("coords"_a = xy,
                               "color"_a = c.attr("itemcget")(i, outline ? "outline" : "fill"),
                               "width"_a = widths.attr("get")(i, 2.)));
            }
            state[shape.group] = group;
        }
    for (auto id : c.attr("find_withtag")("text_note")) {
        O i = obj(id), xy = c.attr("coords")(i), t = c.attr("itemcget")(i, "text");
        if (!yes(xy) || !yes(t))
            continue;
        D note("x"_a = at(xy, 0), "y"_a = at(xy, 1), "text"_a = t,
               "size"_a = a.attr("text_size_of")(i), "hl"_a = a.attr("text_hl_of")(i));
        note[history ? "fill" : "color"] = c.attr("itemcget")(i, "fill");
        texts.append(note);
    }
    auto extra = [&](const char *k, const char *fn) {
        if (hasattr(a, fn))
            state[k] = a.attr(fn)();
    };
    extra("pictures", history ? "get_inserted_pictures_snapshot" : "get_inserted_pictures_state");
    extra("tables", history ? "get_tables_snapshot" : "get_tables_state");
    if (!history) {
        state["zoom"] = getattr(a, "current_zoom_scale", py::float_(1.));
        state["bg"] = c.attr("cget")("bg");
        state["bg_type"] = getattr(a, "current_bg_type", S("solid"));
    }
    return state;
}
void transform(O st, double f, double dx, double dy, bool legacy) {
    auto move = [&](const char *k, const char *x, const char *y) {
        for (auto h : rows(st, k)) {
            O r = obj(h);
            r[x] = num(r[x]) * f + dx;
            r[y] = num(r[y]) * f + dy;
            if (r.contains("scale") && std::string(k) == "components")
                r["scale"] = num(r["scale"]) * f;
        }
    };
    move("components", "x", "y");
    move("texts", "x", "y");
    if (!legacy) {
        move("pictures", "x", "y");
        move("tables", "ox", "oy");
    }
    auto lines = [&](const char *k) {
        for (auto h : rows(st, k)) {
            O r = obj(h);
            auto coords = cast<std::vector<double>>(r["coords"]);
            for (size_t j = 0; j < coords.size(); ++j)
                coords[j] = coords[j] * f + (j % 2 ? dy : dx);
            r["coords"] = cast(coords);
            if (!legacy || r.contains("width"))
                r["width"] = val(r, "width", 2) * f;
            if (legacy && r.contains("size"))
                r["size"] = num(r["size"]) * f;
        }
    };
    lines("strokes");
    if (legacy)
        for (auto sh : shapes)
            lines(sh.group);
}
O zoom_state(O a, O st) {
    O id = make_tuple(1., 0., 0.), before = get(st, "_xf", id), now = getattr(a, "_zoom_xf", id);
    double old = num(at(before, 0));
    if (!old)
        return st;
    double f = num(at(now, 0)) / old, dx = num(at(now, 1)) - f * num(at(before, 1)),
           dy = num(at(now, 2)) - f * num(at(before, 2));
    if (std::abs(f - 1) < 1e-9 && std::abs(dx) < 1e-6 && std::abs(dy) < 1e-6)
        return st;
    transform(st, f, dx, dy, false);
    st["_xf"] = py::tuple(now);
    return st;
}
void rescale_history(O a, double cx, double cy, double f) {
    for (auto key : {"undo_stack", "redo_stack"})
        for (auto h : a.attr(key))
            transform(obj(h), f, cx * (1 - f), cy * (1 - f), true);
    if (yes(attr(a, "pre_state")))
        transform(a.attr("pre_state"), f, cx * (1 - f), cy * (1 - f), true);
}
void sync_slider(O a) {
    double z = num(a.attr("current_zoom_scale"));
    double v = std::clamp(z < 1 ? 50 * (z - .02) / .98 : 50 + 10 * (z - 1), 0., 100.);
    a.attr("univ_zoom_slider").attr("set")(v);
    a.attr("zoom_label").attr("configure")("text"_a = "Zoom: " + std::to_string(int(v)) + "%");
}
void restore(O a, O st, bool history) {
    if (history)
        st = zoom_state(a, st);
    O c = a.attr("canvas"), lib = mod("components_data").attr("EMBEDDED_COMPONENTS");
    c.attr("delete")("component", "wire", "box_shape", "circle_shape", "star_shape", "spring_shape",
                     "cable_shape", "text_note", "aa", "handle", "inserted_picture", "table_item",
                     "table_ui", "text_hl");
    for (auto k :
         {"image_refs", "item_scales", "item_rotations", "aa_ids", "aa_tk", "stroke_w", "live"})
        if (hasattr(a, k))
            a.attr(k).attr("clear")();
    a.attr("selected_item") = none();
    if (history)
        a.attr("text_meta_reset")();
    else {
        if (yes(get(st, "bg"))) {
            c.attr("configure")("bg"_a = st["bg"]);
            c.attr("delete")("bg_grid");
            O bg = get(st, "bg_type", S("solid"));
            a.attr("current_bg_type") = bg;
            if (bg.equal(S("line_grid")) || bg.equal(S("dot_grid")))
                a.attr("draw_background_grid")(bg.equal(S("line_grid")) ? "line" : "dot");
        }
        a.attr("current_zoom_scale") = val(st, "zoom");
        if (hasattr(a, "univ_zoom_slider"))
            sync_slider(a);
    }
    auto extra = [&](const char *k, const char *fn) {
        if (hasattr(a, fn))
            a.attr(fn)(history ? rows(st, k) : get(st, k));
    };
    extra("pictures",
          history ? "restore_inserted_pictures_snapshot" : "restore_inserted_pictures_state");
    for (auto h : rows(st, "components")) {
        O r = obj(h);
        if (!history && yes(get(r, "pcb")))
            continue;
        O path = r["path"];
        if (!history) {
            if (lib.contains(path))
                a.attr("spawn_embedded_component")(path, lib[path], r["x"], r["y"], r["scale"],
                                                   r["rotation"], get(r, "crop"),
                                                   make_tuple(val(r, "sx"), val(r, "sy")));
            continue;
        }
        O img = get(r, "pil_img"), orig = get(r, "orig_pil");
        if (img.is_none()) {
            O pil = mod("PIL.Image");
            if (lib.contains(path))
                try {
                    O bytes = mod("base64").attr("b64decode")(lib[path]);
                    img =
                        pil.attr("open")(mod("io").attr("BytesIO")(bytes)).attr("convert")("RGBA");
                } catch (py::error_already_set &) {
                }
            if (img.is_none())
                img = pil.attr("new")("RGBA", make_tuple(100, 100), make_tuple(50, 50, 50, 255));
            orig = img.attr("copy")();
        }
        O i = c.attr("create_image")(r["x"], r["y"], "anchor"_a = "center", "tags"_a = "component");
        a.attr("image_refs")[i] =
            D("path"_a = path, "pil_img"_a = img, "orig_pil"_a = orig,
              "base"_a = val(r, "base", std::min(1., 190. / num(img.attr("width")))),
              "crop"_a = L(crop(r)), "sx"_a = val(r, "sx"), "sy"_a = val(r, "sy"));
        a.attr("item_scales")[i] = r["scale"];
        a.attr("item_rotations")[i] = r["rotation"];
        a.attr("render_image")(i);
    }
    auto draw = [&](O r, std::string type, O tags, bool wire, bool cable) {
        if (type != "line" && type != "polygon" && type != "oval")
            return;
        O color = history ? get(r, "outline", S("#e74c3c")) : obj(r["color"]);
        double width = val(r, "width", cable ? 8 : 2);
        D opts("tags"_a = tags, "width"_a = width);
        if (type == "line") {
            opts["fill"] = color;
            opts["capstyle"] = cable ? "butt" : "round";
            if (!cable)
                opts["joinstyle"] = "round";
            if (wire) {
                opts["smooth"] = true;
                opts["splinesteps"] = 64;
            }
        } else {
            opts["outline"] = color;
            opts["fill"] = get(r, "fill", S(""));
        }
        O xy = r["coords"];
        O id = c.attr(("create_" + type).c_str())(*xy, **opts);
        a.attr("stroke_w")[id] = width;
    };
    if (history)
        for (auto h : rows(st, "strokes")) {
            O r = obj(h), tags = py::tuple(r["tags"]);
            draw(r, cast<std::string>(r["type"]), tags, tags.contains("wire"), false);
        }
    else {
        for (auto sh : shapes)
            for (auto h : rows(st, sh.group)) {
                std::string tag = sh.tag;
                draw(obj(h),
                     tag == "wire" || tag == "spring_shape" || tag == "cable_shape" ? "line"
                                                                                    : "polygon",
                     S(tag), tag == "wire", tag == "cable_shape");
            }
        a.attr("text_meta_reset")();
    }
    for (auto h : rows(st, "texts")) {
        O r = obj(h);
        a.attr("text_create")(r["x"], r["y"], r["text"],
                              get(r, "fill", get(r, "color", S("white"))), get(r, "size"),
                              get(r, "hl"));
    }
    extra("tables", history ? "restore_tables_snapshot" : "restore_tables_state");
    if (history)
        a.attr("show_handles")();
    optional(a, "update_workspace_counter");
    if (history)
        a.attr("schedule_aa_all")();
}

#include "projects.hpp"
#include "zoom.hpp"
#include "text.hpp"
O get_history_state(O a) { return capture(a, true); }
O get_state(O a) { return capture(a, false); }
void set_state(O a, O s) { restore(a, s, false); }
void restore_history_state(O a, O s) { restore(a, s, true); }
void begin_change(O a) { a.attr("pre_state") = a.attr("get_history_state")(); }
void schedule_save(O a) {
    a.attr("_dirty") = true;
    cancel(a, "_autosave_job");
    a.attr("_autosave_job") =
        a.attr("after")(mod("history").attr("AUTOSAVE_IDLE_MS"), a.attr("_autosave"));
}
void autosave(O a) {
    a.attr("_autosave_job") = none();
    try {
        a.attr("autosave_project")();
    } catch (const std::exception &e) {
        py::print("Autosave error:", e.what());
    }
}
void flush_autosave(O a) {
    optional(a, "finish_text_edit");
    cancel(a, "_autosave_job");
    if (yes(attr(a, "_dirty")))
        autosave(a);
}
void commit_change(O a) {
    O before = attr(a, "pre_state");
    if (before.is_none())
        return;
    a.attr("undo_stack").attr("append")(before);
    a.attr("redo_stack").attr("clear")();
    a.attr("pre_state") = none();
    a.attr("_schedule_autosave")();
    a.attr("_show_updated")();
}
bool transfer(O a, const char *from, const char *to) {
    optional(a, "table_finish_edit");
    O stack = a.attr(from);
    if (!yes(stack))
        return false;
    O current = a.attr("get_history_state")(), target = at(stack, -1);
    try {
        a.attr("restore_history_state")(target);
    } catch (...) {
        a.attr("restore_history_state")(current);
        throw;
    }
    stack.attr("pop")();
    a.attr(to).attr("append")(current);
    a.attr("_schedule_autosave")();
    return true;
}
bool perform_undo(O a) { return transfer(a, "undo_stack", "redo_stack"); }
bool perform_redo(O a) { return transfer(a, "redo_stack", "undo_stack"); }
O size_of(O a, O i) { return meta(a, i)["size"]; }
void delete_project(O a, O name, O) {
    L names;
    names.append(name);
    delete_projects(a, names);
}
O hit_text(O a, double x, double y) {
    O c = a.attr("canvas"), ids = c.attr("find_overlapping")(x - 2, y - 2, x + 2, y + 2);
    for (int j = int(len(ids)) - 1; j >= 0; --j) {
        O i = at(ids, j);
        if (c.attr("gettags")(i).contains("text_note"))
            return i;
    }
    return none();
}
void redraw_hl(O a, O i) {
    O c = a.attr("canvas");
    if (attr(a, "_text_hl_rects").is_none())
        text_meta_reset(a);
    O rects = a.attr("_text_hl_rects");
    for (auto id : rects.attr("pop")(i, L()))
        c.attr("delete")(id);
    if (!yes(c.attr("type")(i)))
        return;
    O hl = meta(a, i)["hl"];
    if (!yes(hl))
        return;
    O spec = c.attr("itemcget")(i, "font"), fonts = a.attr("_text_fonts"),
      font = fonts.attr("get")(spec);
    if (font.is_none()) {
        font = mod("tkinter.font").attr("Font")("root"_a = c, "font"_a = spec);
        fonts[spec] = font;
    }
    O p = c.attr("coords")(i);
    double x = num(at(p, 0)), y = num(at(p, 1)), height = num(font.attr("metrics")("linespace"));
    L made;
    int start = 0;
    for (auto line : c.attr("itemcget")(i, "text").attr("split")("\n")) {
        O text = obj(line);
        int end = start + len(line);
        auto width = [&](int pos) {
            return num(font.attr("measure")(text[py::slice(0, pos - start, 1)]));
        };
        for (auto entry : hl) {
            O r = obj(entry);
            int l = std::max(index_of(r, 0), start), u = std::min(index_of(r, 1), end);
            if (l >= u)
                continue;
            O id = c.attr("create_rectangle")(
                x + width(l), y, x + width(u), y + height, "fill"_a = at(r, 2), "outline"_a = "",
                "width"_a = 0, "state"_a = "disabled", "tags"_a = make_tuple("text_hl"));
            c.attr("tag_lower")(id, i);
            made.append(id);
        }
        start = end + 1;
        y += height;
    }
    rects[i] = made;
}
PYBIND11_MODULE(_red_workspace, m) {
    m.def("format_time_12h", &format_time_12h);
    m.def("get_history_state", &get_history_state);
    m.def("restore_history_state", &restore_history_state);
    m.def("_apply_zoom_xf", &zoom_state);
    m.def("begin_change", &begin_change);
    m.def("_schedule_autosave", &schedule_save);
    m.def("flush_autosave", &flush_autosave);
    m.def("_autosave", &autosave);
    m.def("commit_change", &commit_change);
    m.def("perform_undo", &perform_undo);
    m.def("perform_redo", &perform_redo);
    m.def("on_two_finger_component_zoom", &wheel);
    m.def("on_universal_slider_zoom", &slider);
    m.def("_sync_zoom_slider", &sync_slider);
    m.def("smooth_zoom", &smooth_zoom);
    m.def("_zoom_anim_step", &step);
    m.def("rescale_history", &rescale_history);
    m.def("_zoom_begin", &zoom_begin);
    m.def("apply_zoom", &apply_zoom);
    m.def("_image_on_screen", &image_visible);
    m.def("_bbox_on_screen", &bbox_visible);
    m.def("_zoom_live_render", &live_render);
    m.def("finalize_zoom", &finalize_zoom);
    m.def("_zoom_bg_pass", &bg_pass);
    m.def("text_meta_reset", &text_meta_reset);
    m.def("_tmeta", &meta);
    m.def("text_size_of", &size_of);
    m.def("text_hl_of", &highlights);
    m.def("_text_font", &font_for);
    m.def("text_create", &text_create);
    m.def("_text_forget", &forget);
    m.def("text_hl_redraw", &redraw_hl);
    m.def("text_hl_gc", &highlight_gc);
    m.def("text_apply_zoom_fonts", &zoom_fonts);
    m.def("_text_at", &hit_text);
    m.def("_text_attrs", &attrs);
    m.def("_text_begin_edit", &begin_edit);
    m.def("_text_insert", &insert_text);
    m.def("_text_delete", &erase_text);
    m.def("_text_delete_selection", &erase_selection);
    m.def("_text_select_word", &select_word);
    m.def("text_copy", &text_copy);
    m.def("text_cut", &text_cut);
    m.def("text_paste", &text_paste);
    m.def("text_select_all", &text_select_all);
    m.def("text_set_highlight", &highlight);
    m.def("text_size_change", &size_change);
    m.def("text_press", &text_press);
    m.def("text_drag", &text_drag);
    m.def("on_canvas_double_click", &on_canvas_double_click);
    m.def("on_text_key", &on_text_key);
    m.def("finish_text_edit", &finish_text_edit);
    m.def("get_state", &get_state);
    m.def("set_state", &set_state);
    m.def("save_circuit", &save_circuit);
    m.def("load_circuit", &load_circuit);
    m.def("_project_safe_name", &safe_name);
    m.def("_project_paths", &paths);
    m.def("_state_is_empty", &empty_state);
    m.def("_project_has_content", &content);
    m.def("list_projects", &list_projects);
    m.def("purge_empty_projects", &purge_empty_projects);
    m.def("save_project", &save_project);
    m.def("_next_auto_name", &next_name);
    m.def("_enforce_projects_limit", &enforce);
    m.def("autosave_project", &autosave_project);
    m.def("new_project", &new_project);
    m.def("clear_workspace", &clear_workspace);
    m.def("delete_project", &delete_project);
    m.def("delete_projects", &delete_projects);
    m.def("open_project", &open_project);
}
