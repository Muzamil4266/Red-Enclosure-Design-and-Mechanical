void text_meta_reset(O a) {
    for (auto key : {"_text_meta", "_text_px", "_text_hl_rects"})
        a.attr(key) = D();
    if (!hasattr(a, "_text_fonts"))
        a.attr("_text_fonts") = D();
    if (!hasattr(a, "_text_base_size"))
        a.attr("_text_base_size") = 12;
    a.attr("canvas").attr("delete")("text_hl");
}
O meta(O a, O i) {
    if (!hasattr(a, "_text_meta"))
        text_meta_reset(a);
    O m = a.attr("_text_meta");
    if (!m.contains(i))
        m[i] = D("size"_a = 12, "hl"_a = L());
    return m[i];
}
L highlights(O a, O i) {
    O m = meta(a, i);
    L out;
    for (auto r : m["hl"])
        out.append(L(obj(r)));
    return out;
}
int pixels(O a, double size) { return std::max(4, int(size * num(a.attr("current_zoom_scale")))); }
O font_for(O a, double size) { return make_tuple("Arial", pixels(a, size), "bold"); }
L segment(int start, int end, O color) {
    L out;
    out.append(start);
    out.append(end);
    out.append(color);
    return out;
}
int index_of(O x, int i) { return cast<int>(at(x, i)); }
O text_create(O a, O x, O y, O text, O fill, O size, O hl) {
    int n = yes(size) ? cast<int>(int_(size)) : 12;
    O i = a.attr("canvas").attr("create_text")(x, y, "text"_a = text, "anchor"_a = "nw",
                                               "fill"_a = fill, "tags"_a = "text_note",
                                               "font"_a = font_for(a, n));
    O m = meta(a, i);
    L out;
    if (yes(hl))
        for (auto entry : hl) {
            O r = obj(entry);
            out.append(segment(cast<int>(int_(at(r, 0))), cast<int>(int_(at(r, 1))), at(r, 2)));
        }
    m["size"] = n;
    m["hl"] = out;
    a.attr("_text_px")[i] = pixels(a, n);
    a.attr("text_hl_redraw")(i);
    return i;
}
void forget(O a, O i) {
    for (auto id : getattr(a, "_text_hl_rects", D()).attr("pop")(i, L()))
        a.attr("canvas").attr("delete")(id);
    for (auto key : {"_text_meta", "_text_px"})
        getattr(a, key, D()).attr("pop")(i, none());
}
void highlight_gc(O a) {
    O rects = attr(a, "_text_hl_rects");
    if (yes(rects))
        for (auto i : L(rects))
            if (!yes(a.attr("canvas").attr("type")(i)))
                forget(a, obj(i));
}
void zoom_fonts(O a) {
    if (!hasattr(a, "_text_meta"))
        text_meta_reset(a);
    O c = a.attr("canvas"), px = a.attr("_text_px");
    for (auto i : c.attr("find_withtag")("text_note")) {
        int n = pixels(a, num(meta(a, obj(i))["size"]));
        if (!px.attr("get")(i).equal(int_(n))) {
            px[i] = n;
            c.attr("itemconfig")(i, "font"_a = make_tuple("Arial", n, "bold"));
        }
    }
    for (auto i : L(obj(a.attr("_text_meta"))))
        if (yes(meta(a, obj(i))["hl"]) && yes(c.attr("type")(i)))
            a.attr("text_hl_redraw")(i);
}
O attrs(O a, O i) { return make_tuple(meta(a, i)["size"], highlights(a, i)); }
void begin_edit(O a, O i, O pre) {
    O c = a.attr("canvas");
    a.attr("text_pre") = pre.is_none() ? a.attr("get_history_state")() : pre;
    a.attr("_text_before") = c.attr("itemcget")(i, "text");
    a.attr("_text_attr_before") = attrs(a, i);
    a.attr("editing_text") = i;
    a.attr("_text_look")();
    c.attr("select_clear")();
    c.attr("focus_set")();
    c.attr("focus")(i);
}
void insert_text(O a, O i, int pos, O text) {
    O c = a.attr("canvas"), m = meta(a, i);
    c.attr("insert")(i, pos, text);
    int n = len(text);
    for (auto h : m["hl"]) {
        O r = obj(h);
        int start = index_of(r, 0), end = index_of(r, 1);
        if (start >= pos)
            r[int_(0)] = start + n;
        if (start >= pos || end > pos)
            r[int_(1)] = end + n;
    }
    c.attr("icursor")(i, pos + n);
    a.attr("text_hl_redraw")(i);
}
void erase_text(O a, O i, int first, int last) {
    O c = a.attr("canvas"), m = meta(a, i);
    c.attr("dchars")(i, first, last);
    auto adj = [&](int p) { return p <= first ? p : std::max(first, p - (last - first + 1)); };
    L out;
    for (auto h : m["hl"]) {
        O r = obj(h);
        int s = adj(index_of(r, 0)), e = adj(index_of(r, 1));
        if (s < e)
            out.append(segment(s, e, at(r, 2)));
    }
    m["hl"] = out;
    c.attr("icursor")(i, first);
    a.attr("text_hl_redraw")(i);
}
bool erase_selection(O a, O i) {
    O sel = a.attr("_text_selection")(i);
    if (sel.is_none())
        return false;
    a.attr("canvas").attr("select_clear")();
    erase_text(a, i, index_of(sel, 0), index_of(sel, 1));
    return true;
}
void select_word(O a, O i, int idx) {
    O c = a.attr("canvas"), text = c.attr("itemcget")(i, "text");
    int n = len(text), l = std::min(idx, n - 1), r = l;
    auto space = [&](int pos) { return yes(at(text, pos).attr("isspace")()); };
    c.attr("select_clear")();
    if (!n || space(l)) {
        c.attr("icursor")(i, idx);
        a.attr("_text_anchor") = idx;
        return;
    }
    while (l > 0 && !space(l - 1))
        --l;
    while (r < n - 1 && !space(r + 1))
        ++r;
    c.attr("select_from")(i, l);
    c.attr("select_to")(i, r);
    c.attr("icursor")(i, r + 1);
    a.attr("_text_anchor") = l;
}
void text_copy(O a) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O sel = a.attr("_text_selection")(i);
    if (sel.is_none())
        return;
    O t = a.attr("canvas").attr("itemcget")(i, "text");
    a.attr("clipboard_clear")();
    a.attr("clipboard_append")(t[py::slice(index_of(sel, 0), index_of(sel, 1) + 1, 1)]);
}
void text_cut(O a) {
    O i = a.attr("editing_text");
    if (i.is_none() || a.attr("_text_selection")(i).is_none())
        return;
    text_copy(a);
    erase_selection(a, i);
}
void text_paste(O a) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O t = a.attr("_clipboard_text")().attr("replace")("\r\n", "\n").attr("replace")("\r", "\n");
    if (!yes(t))
        return;
    erase_selection(a, i);
    insert_text(a, i, cast<int>(a.attr("canvas").attr("index")(i, "insert")), t);
}
void text_select_all(O a) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O c = a.attr("canvas");
    int n = len(c.attr("itemcget")(i, "text"));
    if (n) {
        c.attr("select_from")(i, 0);
        c.attr("select_to")(i, n - 1);
        c.attr("icursor")(i, n);
        a.attr("_text_anchor") = 0;
    }
}
void highlight(O a, O color) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O sel = a.attr("_text_selection")(i);
    if (sel.is_none())
        return;
    int l = index_of(sel, 0), u = index_of(sel, 1) + 1;
    L out;
    O m = meta(a, i);
    for (auto h : m["hl"]) {
        O r = obj(h), col = at(r, 2);
        int s = index_of(r, 0), e = index_of(r, 1);
        if (e <= l || s >= u)
            out.append(segment(s, e, col));
        else {
            if (s < l)
                out.append(segment(s, l, col));
            if (e > u)
                out.append(segment(u, e, col));
        }
    }
    if (yes(color))
        out.append(segment(l, u, color));
    out.attr("sort")();
    m["hl"] = out;
    a.attr("canvas").attr("select_clear")();
    a.attr("text_hl_redraw")(i);
}
void size_change(O a, int delta) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O m = meta(a, i);
    int n = std::clamp(cast<int>(m["size"]) + delta, 6, 120);
    m["size"] = n;
    a.attr("_text_base_size") = n;
    a.attr("_text_px")[i] = pixels(a, n);
    a.attr("canvas").attr("itemconfig")(i, "font"_a = font_for(a, n));
    a.attr("text_hl_redraw")(i);
}
void finish_text_edit(O a) {
    optional(a, "table_finish_edit");
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    a.attr("editing_text") = none();
    O c = a.attr("canvas");
    c.attr("select_clear")();
    c.attr("focus")("");
    bool changed = false;
    if (yes(c.attr("type")(i))) {
        O t = c.attr("itemcget")(i, "text");
        if (!yes(t.attr("strip")())) {
            c.attr("delete")(i);
            forget(a, i);
            changed = yes(a.attr("_text_before").attr("strip")());
        } else
            changed =
                !t.equal(a.attr("_text_before")) || !attrs(a, i).equal(a.attr("_text_attr_before"));
    }
    if (changed) {
        a.attr("pre_state") = obj(a.attr("text_pre"));
        a.attr("commit_change")();
    }
    a.attr("update_workspace_counter")();
}
O on_text_key(O a, O event) {
    if (!attr(a, "_table_edit").is_none())
        return a.attr("table_key")(event);
    O i = a.attr("editing_text");
    if (i.is_none())
        return none();
    O c = a.attr("canvas"), key = event.attr("keysym");
    S stop("break");
    if (cast<int>(event.attr("state")) & 4) {
        auto ch = cast<std::string>(key.attr("lower")());
        if (ch == "c") {
            text_copy(a);
            return stop;
        }
        if (ch == "x") {
            text_cut(a);
            return stop;
        }
        if (ch == "v") {
            text_paste(a);
            return stop;
        }
        if (ch == "a") {
            text_select_all(a);
            return stop;
        }
    }
    auto cursor = [&] { return cast<int>(c.attr("index")(i, "insert")); };
    int p = cursor();
    if (key.equal(S("BackSpace"))) {
        if (!erase_selection(a, i) && p > 0)
            erase_text(a, i, p - 1, p - 1);
    } else if (key.equal(S("Delete"))) {
        if (!erase_selection(a, i) && p < int(len(c.attr("itemcget")(i, "text"))))
            erase_text(a, i, p, p);
    } else if (key.equal(S("Left")) || key.equal(S("Right"))) {
        c.attr("select_clear")();
        c.attr("icursor")(i, key.equal(S("Left")) ? std::max(0, p - 1) : p + 1);
    } else if (key.equal(S("Escape")))
        finish_text_edit(a);
    else {
        O ch = event.attr("char");
        if (key.equal(S("Return")))
            ch = S("\n");
        else if (!yes(ch) || !yes(ch.attr("isprintable")()))
            return stop;
        erase_selection(a, i);
        insert_text(a, i, cursor(), ch);
    }
    return stop;
}
O position(O c, O i, O x, O y) { return c.attr("index")(i, S("@{},{}").attr("format")(x, y)); }
void text_drag(O a, O x, O y) {
    O i = a.attr("editing_text");
    if (i.is_none())
        return;
    O c = a.attr("canvas");
    int p = cast<int>(position(c, i, x, y)), anchor = cast<int>(a.attr("_text_anchor"));
    c.attr("icursor")(i, p);
    if (p == anchor)
        c.attr("select_clear")();
    else {
        c.attr("select_from")(i, anchor);
        c.attr("select_to")(i, p > anchor ? p - 1 : p);
    }
}
bool text_press(O a, O e) {
    a.attr("init_text_tools")();
    O c = a.attr("canvas"), x = c.attr("canvasx")(e.attr("x")), y = c.attr("canvasy")(e.attr("y"));
    O hit = a.attr("_text_at")(x, y), editing = a.attr("editing_text");
    if (!editing.is_none()) {
        if (!hit.equal(editing))
            return false;
    } else {
        if (hit.is_none() || !attr(a, "mode").equal(S("select")) ||
            !attr(a, "_table_edit").is_none() || c.attr("gettags")("current").contains("handle"))
            return false;
        a.attr("selected_item") = none();
        a.attr("show_handles")();
        optional(a, "table_deselect");
        begin_edit(a, hit, none());
    }
    O idx = position(c, hit, x, y);
    c.attr("icursor")(hit, idx);
    c.attr("select_clear")();
    a.attr("_text_anchor") = idx;
    a.attr("_text_sel_active") = true;
    a.attr("dragging") = false;
    a.attr("box_op") = none();
    a.attr("crop_corner") = none();
    a.attr("last_x") = x;
    a.attr("last_y") = y;
    return true;
}
void on_canvas_double_click(O a, O e) {
    if (hasattr(a, "table_double_click") && yes(a.attr("table_double_click")(e)))
        return;
    a.attr("init_text_tools")();
    finish_text_edit(a);
    O dot = attr(a, "_dot_item");
    if (!dot.is_none()) {
        cancel(a, "_dot_job");
        a.attr("_dot_item") = none();
        a.attr("remove_item")(dot);
        a.attr("pre_state") = none();
    }
    O c = a.attr("canvas"), x = c.attr("canvasx")(e.attr("x")), y = c.attr("canvasy")(e.attr("y"));
    O items = c.attr("find_withtag")("current"), pre = a.attr("get_history_state")();
    bool existing = yes(items) && c.attr("gettags")(at(items, 0)).contains("text_note");
    O i = existing ? at(items, 0)
                   : text_create(a, x, y, S(""), S("#ffffff"),
                                 getattr(a, "_text_base_size", int_(12)), none());
    begin_edit(a, i, pre);
    if (existing)
        select_word(a, i, cast<int>(position(c, i, x, y)));
    else {
        c.attr("icursor")(i, "end");
        a.attr("_text_anchor") = 0;
    }
    a.attr("_text_sel_active") = true;
    a.attr("update_workspace_counter")();
}
