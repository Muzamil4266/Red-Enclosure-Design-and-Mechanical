O table_by_id(O a, O id) {
    for (auto t : a.attr("_tables"))
        if (obj(t["id"]).equal(id))
            return obj(t);
    return none();
}
Str tag(O t) { return "tbl" + strval(t["id"]); }
O table_origin(O a, O t) {
    O c = canvas(a), bg = c.attr("find_withtag")(tag(t) + "&&tbl_bg");
    if (yes(bg)) {
        O p = c.attr("coords")(at(bg, 0));
        if (len(p) >= 2)
            return make_tuple(at(p, 0), at(p, 1));
    }
    return make_tuple(t["ox"], t["oy"]);
}
D table_new_cell() { return D("text"_a = "", "fill"_a = ""); }
O cell(O t, int r, int k) { return at(at(t["cells"], r), k); }
void table_validate(O, O t) {
    auto dimensions = [&](const char *key, double low, double def) {
        V d;
        for (auto x : get(t, key, L()))
            d.push_back(std::max(low, n(py::float_(obj(x)))));
        if (d.empty())
            d.push_back(def);
        t[key] = cast(d);
        return int(d.size());
    };
    int R = dimensions("rh", 18, 32), C = dimensions("cw", 30, 100);
    O cells = get(t, "cells", L());
    L fixed;
    for (int i = 0; i < R; i++) {
        O row = i < int(len(cells)) ? at(cells, i) : O(L());
        L out;
        for (int j = 0; j < C; j++) {
            O src = py::isinstance<L>(row) && j < int(len(row)) ? at(row, j) : O(D());
            if (!py::isinstance<D>(src))
                src = D();
            O fill = get(src, "fill");
            out.append(
                D("text"_a = S(get(src, "text", S(""))), "fill"_a = (yes(fill) ? fill : O(S("")))));
        }
        fixed.append(out);
    }
    t["cells"] = fixed;
    t.attr("setdefault")("color", "#e74c3c");
    t.attr("setdefault")("tcolor", "#ffffff");
    t["fs"] = std::clamp(integer(get(t, "fs", I(12))), 6, 48);
    for (auto key : {"lw", "ox", "oy"})
        t[key] = py::float_(get(t, key, I(Str(key) == "lw" ? 2 : 0)));
}
O table_handles(O, O t) {
    O xs = t["_xs"], ys = t["_ys"];
    double x = v(xs, 0), y = v(ys, 0), r = v(xs, -1), b = v(ys, -1), mx = (x + r) / 2, my = (y + b) / 2;
    return D("move"_a = make_tuple(x - 20, y - 20, x - 4, y - 4),
             "delete"_a = make_tuple(r + 4, y - 20, r + 20, y - 4),
             "resize"_a = make_tuple(r + 4, b + 4, r + 20, b + 20),
             "addrow"_a = make_tuple(mx - 8, b + 4, mx + 8, b + 20),
             "addcol"_a = make_tuple(r + 4, my - 8, r + 20, my + 8));
}
V offsets(double origin, const V &dims) {
    V result{origin};
    for (double x : dims)
        result.push_back(result.back() + x);
    return result;
}
void table_draw(O a, O t) {
    O c = canvas(a), p = table_origin(a, t), edit = attr(a, "_table_edit");
    Str key = tag(t);
    double zoom = z(a), pad = std::max(2., 5 * zoom);
    double ox = v(p, 0), oy = v(p, 1);
    t["ox"] = ox;
    t["oy"] = oy;
    c.attr("delete")(key);
    int fs = std::max(4, int(std::nearbyint(n(t["fs"]) * zoom)));
    O font = make_tuple("Arial", fs);
    double line = n(a.attr("_line_height")(fs));
    V w = cast<V>(t["cw"]), h = cast<V>(t["rh"]);
    for (auto &u : w)
        u *= zoom;
    for (auto &u : h)
        u *= zoom;
    bool editing = yes(edit) && at(edit, 0).equal(t["id"]);
    D texts;
    for (int r = 0; r < int(h.size()); ++r)
        for (int k = 0; k < int(w.size()); ++k) {
            O text = cell(t, r, k)["text"];
            if (!yes(text) && !(editing && v(edit, 1) == r && v(edit, 2) == k))
                continue;
            O id =
                c.attr("create_text")(0, 0, "text"_a = text, "anchor"_a = "nw", "fill"_a = t["tcolor"],
                                      "font"_a = font, "width"_a = std::max(8, int(w[k] - 2 * pad)),
                                      "tags"_a = py::make_tuple(key, "table_item", "tbl_text"));
            texts[make_tuple(r, k)] = id;
            O b = c.attr("bbox")(id);
            h[r] = std::max(h[r], (yes(b) && yes(text) ? v(b, 3) - v(b, 1) : line) + 2 * pad);
        }
    V xs = offsets(ox, w), ys = offsets(oy, h);
    t["_xs"] = cast(xs);
    t["_ys"] = cast(ys);
    t["_rowpx"] = cast(h);
    t["_texts"] = texts;
    c.attr("create_rectangle")(ox, oy, xs.back(), ys.back(), "outline"_a = "", "fill"_a = "",
                               "tags"_a = py::make_tuple(key, "table_item", "tbl_bg"));
    for (int r = 0; r < int(h.size()); ++r)
        for (int k = 0; k < int(w.size()); ++k) {
            O fill = cell(t, r, k)["fill"];
            if (yes(fill))
                c.attr("create_rectangle")(xs[k], ys[r], xs[k + 1], ys[r + 1], "fill"_a = fill,
                                           "outline"_a = "",
                                           "tags"_a = py::make_tuple(key, "table_item", "tbl_fill"));
        }
    double lw = std::max(1., n(t["lw"]) * zoom);
    auto rule = [&](double x, double y, double r, double b) {
        c.attr("create_line")(x, y, r, b, "fill"_a = t["color"], "width"_a = lw,
                              "capstyle"_a = "projecting",
                              "tags"_a = py::make_tuple(key, "table_item", "tbl_line"));
    };
    for (double y : ys)
        rule(ox, y, xs.back(), y);
    for (double x : xs)
        rule(x, oy, x, ys.back());
    for (auto pair : texts) {
        O rc = obj(pair.first);
        c.attr("coords")(pair.second, xs.at(integer(at(rc, 1))) + pad, ys.at(integer(at(rc, 0))) + pad);
        c.attr("tag_raise")(pair.second);
    }
    if (editing) {
        O id = texts.attr("get")(make_tuple(at(edit, 1), at(edit, 2)));
        if (yes(id)) {
            c.attr("focus")(id);
            c.attr("icursor")(id, a.attr("_table_idx"));
        }
    }
    if (attr(a, "_table_sel").equal(t["id"]))
        a.attr("_table_draw_ui")(t);
}
O table_cell_at(O, O t, double x, double y) {
    auto index = [](O coords, double p) {
        int lo = 0, hi = int(len(coords)) - 1;
        while (lo + 1 < hi) {
            int mid = (lo + hi) / 2;
            if (p >= v(coords, mid))
                lo = mid;
            else
                hi = mid;
        }
        return lo;
    };
    return make_tuple(index(t["_ys"], y), index(t["_xs"], x));
}
O table_hit(O a, double x, double y) {
    O tables = a.attr("_tables");
    for (int j = int(len(tables)) - 1; j >= 0; j--) {
        O t = at(tables, j);
        if (!t.contains("_xs"))
            continue;
        O xs = t["_xs"], ys = t["_ys"];
        if (attr(a, "_table_sel").equal(t["id"])) {
            D handles = table_handles(a, t);
            for (auto pair : handles) {
                O b = obj(pair.second);
                if (x >= v(b, 0) && x <= v(b, 2) && y >= v(b, 1) && y <= v(b, 3))
                    return make_tuple(t, pair.first, none());
            }
        }
        if (x < v(xs, 0) - 5 || y < v(ys, 0) - 5 || x > v(xs, -1) + 5 || y > v(ys, -1) + 5)
            continue;
        for (int k = 1; k < int(len(xs)); k++)
            if (std::abs(x - v(xs, k)) <= 5)
                return make_tuple(t, "col", k);
        for (int k = 1; k < int(len(ys)); k++)
            if (std::abs(y - v(ys, k)) <= 5)
                return make_tuple(t, "row", k);
        if (x >= v(xs, 0) && x <= v(xs, -1) && y >= v(ys, 0) && y <= v(ys, -1))
            return make_tuple(t, "cell", table_cell_at(a, t, x, y));
    }
    return none();
}
void table_finish_edit(O a) {
    O edit = attr(a, "_table_edit");
    if (edit.is_none())
        return;
    O t = table_by_id(a, at(edit, 0)), pre = a.attr("_table_pre");
    bool changed = yes(a.attr("_table_changed"));
    a.attr("_table_edit") = none();
    a.attr("_table_changed") = false;
    a.attr("_table_pre") = none();
    if (!t.is_none())
        table_draw(a, t);
    if (changed && !pre.is_none()) {
        a.attr("pre_state") = pre;
        a.attr("commit_change")();
    }
}
void table_deselect(O a) {
    if (attr(a, "_table_sel").is_none() && attr(a, "_table_edit").is_none())
        return;
    table_finish_edit(a);
    O id = attr(a, "_table_sel");
    a.attr("_table_sel") = none();
    a.attr("_table_cell") = none();
    if (!id.is_none())
        canvas(a).attr("delete")("tbl" + strval(id) + "&&table_ui");
}
void table_begin_edit(O a, O t, int r, int k) {
    a.attr("_table_edit") = make_tuple(t["id"], r, k);
    a.attr("_table_cell") = make_tuple(r, k);
    a.attr("_table_idx") = len(cell(t, r, k)["text"]);
    a.attr("_table_pre") = a.attr("get_history_state")();
    a.attr("_table_changed") = false;
}
void select_table(O a, O t) {
    table_finish_edit(a);
    O prev = attr(a, "_table_sel");
    if (!prev.is_none() && !prev.equal(t["id"]))
        canvas(a).attr("delete")("tbl" + strval(prev) + "&&table_ui");
    a.attr("_table_sel") = obj(t["id"]);
}
void table_select(O a, O t, O rc) {
    select_table(a, t);
    a.attr("_table_cell") = rc;
    table_draw(a, t);
}
void table_goto(O a, O t, int r, int k) {
    select_table(a, t);
    table_begin_edit(a, t, r, k);
    table_draw(a, t);
}
void table_click_cell(O a, O t, O rc, double x, double y) {
    int r = integer(at(rc, 0)), k = integer(at(rc, 1));
    table_goto(a, t, r, k);
    O id = t["_texts"].attr("get")(rc);
    if (yes(id) && yes(cell(t, r, k)["text"]))
        try {
            O c = canvas(a), idx = c.attr("index")(id, S("@{},{}").attr("format")(x, y));
            a.attr("_table_idx") = integer(idx);
            c.attr("icursor")(id, idx);
        } catch (py::error_already_set &) {
        }
}
void table_insert(O a, O rows, O cols) {
    int R = std::clamp(integer(rows), 1, 100), C = std::clamp(integer(cols), 1, 20);
    O c = canvas(a);
    double zoom = z(a), w = std::max(300., n(c.attr("winfo_width")())),
           h = std::max(300., n(c.attr("winfo_height")()));
    double cw = std::clamp(w * .85 / zoom / C, 30., 100.), height = 32 * R * zoom;
    double x = n(c.attr("canvasx")(w / 2)) - cw * C * zoom / 2,
           y = height > h * .8 ? n(c.attr("canvasy")(0)) + 30 : n(c.attr("canvasy")(h / 2)) - height / 2;
    a.attr("finish_text_edit")();
    table_deselect(a);
    if (hasattr(a, "set_mode"))
        a.attr("set_mode")("select");
    a.attr("begin_change")();
    int id = integer(a.attr("_table_next"));
    L cells;
    for (int r = 0; r < R; ++r) {
        L row;
        for (int k = 0; k < C; ++k)
            row.append(table_new_cell());
        cells.append(row);
    }
    D t("id"_a = id, "ox"_a = x, "oy"_a = y, "cw"_a = V(C, cw), "rh"_a = V(R, 32.), "cells"_a = cells,
        "color"_a = getattr(a, "pen_color", S("#e74c3c")), "tcolor"_a = a.attr("_table_text_color")(),
        "fs"_a = 12, "lw"_a = 2.);
    a.attr("_table_next") = id + 1;
    a.attr("_tables").attr("append")(t);
    table_draw(a, t);
    a.attr("commit_change")();
    a.attr("selected_item") = none();
    opt(a, "show_handles");
    a.attr("_table_sel") = id;
    c.attr("focus_set")();
    table_begin_edit(a, t, 0, 0);
    table_draw(a, t);
}
void table_do(O a, O t, O f) {
    table_finish_edit(a);
    a.attr("begin_change")();
    f(t);
    table_draw(a, t);
    a.attr("commit_change")();
}
void row_insert(O, O t, int pos, int src) {
    O sizes = t["rh"];
    sizes.attr("insert")(pos, at(sizes, src));
    L row;
    for (size_t k = 0; k < len(t["cw"]); k++)
        row.append(table_new_cell());
    t["cells"].attr("insert")(pos, row);
}
void col_insert(O, O t, int pos, int src) {
    O sizes = t["cw"];
    sizes.attr("insert")(pos, at(sizes, src));
    for (auto row : t["cells"])
        row.attr("insert")(pos, table_new_cell());
}
void add_axis(O a, O t, int pos, int src, bool row) {
    if (len(t[row ? "rh" : "cw"]) >= (row ? 100 : 20)) {
        a.attr("toast")(row ? "A table can have at most 100 rows"
                            : "A table can have at most 20 columns");
        return;
    }
    table_finish_edit(a);
    a.attr("begin_change")();
    (row ? row_insert : col_insert)(a, t, pos, src);
    table_draw(a, t);
    a.attr("commit_change")();
}
void add_row(O a, O t, int pos, int src) { add_axis(a, t, pos, src, true); }
void add_col(O a, O t, int pos, int src) { add_axis(a, t, pos, src, false); }
void row_delete(O, O t, int r) {
    if (len(t["rh"]) > 1) {
        t["rh"].attr("pop")(r);
        t["cells"].attr("pop")(r);
    }
}
void col_delete(O, O t, int k) {
    if (len(t["cw"]) > 1) {
        t["cw"].attr("pop")(k);
        for (auto row : t["cells"])
            row.attr("pop")(k);
    }
}
double sum(O data) {
    double total = 0;
    for (auto x : data)
        total += n(x);
    return total;
}
void even(O t, const char *key, double minsize) {
    O axis = t[key];
    if (len(axis))
        t[key] = cast(V(len(axis), std::max(minsize, sum(axis) / len(axis))));
}
void rows_even(O, O t) { even(t, "rh", 18); }
void cols_even(O, O t) { even(t, "cw", 30); }
void table_delete(O a, O t) {
    table_finish_edit(a);
    a.attr("begin_change")();
    canvas(a).attr("delete")(tag(t));
    O all = a.attr("_tables");
    if (all.contains(t))
        all.attr("remove")(t);
    if (attr(a, "_table_sel").equal(t["id"])) {
        a.attr("_table_sel") = none();
        a.attr("_table_cell") = none();
    }
    a.attr("commit_change")();
}
void style_cell(O t, int r, int k, Str key, O value) {
    if (key == "fill")
        cell(t, r, k)["fill"] = value;
    else if (key == "fs")
        t["fs"] = std::clamp(integer(t["fs"]) + integer(value), 6, 48);
    else if (key == "color" || key == "tcolor")
        t[key.c_str()] = value;
}
bool table_press(O a, double x, double y) {
    O hit = table_hit(a, x, y);
    if (hit.is_none())
        return false;
    O t = at(hit, 0), arg = at(hit, 2);
    Str k = strval(at(hit, 1));
    double zoom = z(a);
    a.attr("selected_item") = none();
    opt(a, "show_handles");
    canvas(a).attr("focus_set")();
    D op("kind"_a = "noop", "id"_a = t["id"]);
    a.attr("_table_op") = op;
    if (k == "cell")
        table_click_cell(a, t, arg, x, y);
    else if (k == "delete")
        table_delete(a, t);
    else if (k == "addrow" || k == "addcol") {
        int m = len(t[k == "addrow" ? "rh" : "cw"]);
        add_axis(a, t, m, m - 1, k == "addrow");
    } else {
        table_select(a, t, a.attr("_table_cell"));
        a.attr("begin_change")();
        op["kind"] = k;
        op["x0"] = x;
        op["y0"] = y;
        op["moved"] = false;
        if (k == "col") {
            op["j"] = arg;
            op["w0"] = at(t["cw"], integer(arg) - 1);
        }
        if (k == "row") {
            op["i"] = arg;
            op["h0"] = v(t["_rowpx"], integer(arg) - 1) / zoom;
        }
        if (k == "resize") {
            op["ox"] = at(t["_xs"], 0);
            op["oy"] = at(t["_ys"], 0);
            op["W"] = std::max(1., sum(t["cw"]) * zoom);
            op["H"] = std::max(1., sum(t["rh"]) * zoom);
            op["w0"] = L(t["cw"]);
            op["h0"] = L(t["rh"]);
        }
    }
    return true;
}
void table_drag(O a, double x, double y) {
    O op = attr(a, "_table_op");
    if (!yes(op))
        return;
    O t = table_by_id(a, get(op, "id"));
    if (t.is_none())
        return;
    Str kind = strval(op["kind"]);
    if (kind == "noop")
        return;
    double dx = x - val(op, "x0", 0), dy = y - val(op, "y0", 0);
    if (kind == "move") {
        if (dx == 0 && dy == 0)
            return;
        canvas(a).attr("move")(tag(t), dx, dy);
        for (auto key : {"_xs", "_ys"}) {
            V p = cast<V>(t[key]);
            for (double &u : p)
                u += key[1] == 'x' ? dx : dy;
            t[key] = cast(p);
        }
        op["x0"] = x;
        op["y0"] = y;
        op["moved"] = true;
        return;
    }
    if (kind == "col" || kind == "row") {
        bool col = kind == "col";
        int idx = integer(op[col ? "j" : "i"]) - 1;
        O sizes = t[col ? "cw" : "rh"];
        double size = std::max(col ? 30. : 18., n(op[col ? "w0" : "h0"]) + (col ? dx : dy) / z(a));
        if (std::abs(v(sizes, idx) - size) <= 1e-6)
            return;
        sizes[I(idx)] = size;
    } else if (kind == "resize") {
        V w = cast<V>(op["w0"]), h = cast<V>(op["h0"]);
        double kx = std::max(.1, (x - n(op["ox"])) / n(op["W"])),
               ky = std::max(.1, (y - n(op["oy"])) / n(op["H"]));
        for (auto &u : w)
            u = std::max(30., u * kx);
        for (auto &u : h)
            u = std::max(18., u * ky);
        t["cw"] = cast(w);
        t["rh"] = cast(h);
    } else
        return;
    op["moved"] = true;
    table_draw(a, t);
}
void table_release(O a, O) {
    O op = attr(a, "_table_op");
    a.attr("_table_op") = none();
    if (op.is_none() || !op.contains("moved"))
        return;
    if (yes(op["moved"])) {
        O t = table_by_id(a, op["id"]);
        if (!t.is_none())
            table_draw(a, t);
        a.attr("commit_change")();
    } else
        a.attr("pre_state") = none();
}
bool table_double_click(O a, O event) {
    if (!getattr(a, "mode", S("select")).equal(S("select")))
        return false;
    O c = canvas(a);
    if (!table_hit(a, n(c.attr("canvasx")(event.attr("x"))), n(c.attr("canvasy")(event.attr("y"))))
             .is_none())
        return true;
    table_deselect(a);
    return false;
}
O table_key(O a, O e) {
    O edit = attr(a, "_table_edit"), t = yes(edit) ? table_by_id(a, at(edit, 0)) : O(none());
    if (t.is_none()) {
        a.attr("_table_edit") = none();
        return none();
    }
    int r = integer(at(edit, 1)), k = integer(at(edit, 2)), R = len(t["rh"]), C = len(t["cw"]);
    O data = cell(t, r, k), s = data["text"], stop = S("break");
    int end = len(s), i = std::clamp(integer(a.attr("_table_idx")), 0, end),
        flags = integer(e.attr("state"));
    Str key = strval(e.attr("keysym"));
    bool changed = false;
    auto replace = [&](int l, int u, O text) {
        s = obj(s[py::slice(0, l, 1)]) + text + obj(s[py::slice(u, end, 1)]);
        i = l + len(text);
        changed = true;
    };
    if (flags & 4) {
        if (key != "v" && key != "V")
            return none();
        O clip;
        try {
            clip = a.attr("clipboard_get")();
        } catch (py::error_already_set &) {
            return stop;
        }
        if (yes(clip))
            replace(i, i, clip);
    } else if (key == "BackSpace") {
        if (i > 0)
            replace(i - 1, i, S(""));
    } else if (key == "Delete") {
        if (i < end)
            replace(i, i + 1, S(""));
    } else if (key == "Left")
        i = std::max(0, i - 1);
    else if (key == "Right")
        i = std::min(end, i + 1);
    else if (key == "Home")
        i = 0;
    else if (key == "End")
        i = end;
    else if (key == "Up" || key == "Down") {
        int nr = r + (key == "Up" ? -1 : 1);
        if (nr >= 0 && nr < R)
            table_goto(a, t, nr, k);
        return stop;
    } else if (key == "Tab" || key == "ISO_Left_Tab") {
        int next = r * C + k + ((key == "ISO_Left_Tab" || (flags & 1)) ? -1 : 1);
        if (next >= R * C)
            add_row(a, t, R, R - 1);
        if (next >= 0 && next < int(len(t["rh"])) * C)
            table_goto(a, t, next / C, next % C);
        return stop;
    } else if (key == "Escape") {
        table_finish_edit(a);
        return stop;
    } else if (key == "Return")
        replace(i, i, S("\n"));
    else if (yes(e.attr("char")) && yes(e.attr("char").attr("isprintable")()))
        replace(i, i, e.attr("char"));
    else
        return none();
    a.attr("_table_idx") = i;
    O tid = t["_texts"].attr("get")(make_tuple(r, k));
    if (changed) {
        data["text"] = s;
        a.attr("_table_changed") = true;
        // Reuse the active Tk item while the text still occupies the same height.
        if (yes(tid) && len(s) && end) {
            O c = canvas(a), before = c.attr("bbox")(tid);
            c.attr("itemconfig")(tid, "text"_a = s);
            O after = c.attr("bbox")(tid);
            if (yes(before) && yes(after) && v(before, 3) - v(before, 1) == v(after, 3) - v(after, 1)) {
                c.attr("icursor")(tid, i);
                return stop;
            }
        }
        table_draw(a, t);
    } else if (yes(tid))
        canvas(a).attr("icursor")(tid, i);
    return stop;
}
void table_zoom_live(O a) {
    double zoom = z(a), pad = std::max(2., 5 * zoom);
    O c = canvas(a);
    for (auto h : a.attr("_tables")) {
        O t = obj(h);
        c.attr("itemconfig")(tag(t) + "&&tbl_line", "width"_a = std::max(1., n(t["lw"]) * zoom));
        O font = make_tuple("Arial", std::max(4, int(std::nearbyint(n(t["fs"]) * zoom))));
        D texts = get(t, "_texts", D());
        for (auto kv : texts) {
            int k = integer(at(obj(kv.first), 1));
            if (k < int(len(t["cw"])))
                c.attr("itemconfig")(kv.second, "font"_a = font,
                                     "width"_a = std::max(8, int(v(t["cw"], k) * zoom - 2 * pad)));
        }
    }
}
void table_zoom_end(O a) {
    for (auto h : a.attr("_tables"))
        table_draw(a, obj(h));
}
L get_tables_snapshot(O a) {
    L out;
    O copy = mod("copy").attr("deepcopy");
    for (auto h : getattr(a, "_tables", L())) {
        D t = py::reinterpret_borrow<D>(h), row;
        O p = table_origin(a, t);
        for (auto kv : t)
            if (!yes(kv.first.attr("startswith")("_")))
                row[kv.first] = copy(kv.second);
        row["ox"] = at(p, 0);
        row["oy"] = at(p, 1);
        out.append(row);
    }
    return out;
}
L get_tables_state(O a) {
    L out = get_tables_snapshot(a);
    for (auto row : out)
        row["zoom"] = z(a);
    return out;
}
void restore_tables_snapshot(O a, O snap) {
    canvas(a).attr("delete")("table_item", "table_ui");
    L all;
    a.attr("_tables") = all;
    for (auto key : {"_table_sel", "_table_cell", "_table_edit", "_table_op", "_table_pre"})
        a.attr(key) = none();
    a.attr("_table_changed") = false;
    int top = 0;
    if (yes(snap))
        for (auto row : snap)
            try {
                O t = mod("copy").attr("deepcopy")(row), zoom = t.attr("pop")("zoom", none());
                table_validate(a, t);
                if (yes(zoom) && std::abs(n(zoom) - z(a)) > 1e-9) {
                    double f = z(a) / n(zoom);
                    t["ox"] = n(t["ox"]) * f;
                    t["oy"] = n(t["oy"]) * f;
                }
                int id = integer(get(t, "id", I(0)));
                if (!id)
                    id = top + 1;
                t["id"] = id;
                top = std::max(top, id);
                all.append(t);
            } catch (const std::exception &e) {
                py::print("Table restore error:", e.what());
            }
    a.attr("_table_next") = std::max(integer(getattr(a, "_table_next", I(1))), top + 1);
    table_zoom_end(a);
}
void restore_tables_state(O a, O data) { restore_tables_snapshot(a, data); }
