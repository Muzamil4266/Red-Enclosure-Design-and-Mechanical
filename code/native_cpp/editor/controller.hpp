struct Bounds {
    double l = INFINITY, r = -INFINITY, t = INFINITY, b = -INFINITY;
    void add(double x, double y) {
        l = std::min(l, x);
        r = std::max(r, x);
        t = std::min(t, y);
        b = std::max(b, y);
    }
    void box(O p) {
        if (yes(p)) {
            add(v(p, 0), v(p, 1));
            add(v(p, 2), v(p, 3));
        }
    }
    bool empty() const { return l > r; }
};
void center_all_components(O a) {
    O c = canvas(a);
    Bounds box;
    for (auto i : a.attr("image_refs"))
        box.box(c.attr("bbox")(i));
    for (auto tag : {"text_note", "tbl_bg", "inserted_picture"})
        for (auto i : c.attr("find_withtag")(tag))
            box.box(c.attr("bbox")(i));
    for (auto i : a.attr("stroke_items")()) {
        auto xy = cast<V>(c.attr("coords")(i));
        for (size_t j = 1; j < xy.size(); j += 2)
            box.add(xy[j - 1], xy[j]);
    }
    if (box.empty()) {
        a.attr("toast")("Nothing to centre.");
        return;
    }
    double h = n(c.attr("winfo_height")()), dx = 5760 - (box.l + box.r) / 2,
           dy = (h > 1 ? h / 2 : 400) - (box.t + box.b) / 2;
    opt(a, "table_deselect");
    a.attr("begin_change")();
    for (auto tag : {"component", "wire", "box_shape", "circle_shape", "star_shape", "spring_shape",
                     "cable_shape", "text_note", "aa", "table_item", "inserted_picture"})
        c.attr("move")(tag, dx, dy);
    a.attr("commit_change")();
    a.attr("center_view")();
    a.attr("show_handles")();
    a.attr("toast")("🎯 Project moved to centre!");
}
void spring_begin(O a) {
    O p = a.attr("spring_params")(a.attr("selected_item"));
    if (p.is_none())
        return;
    O s = at(p, 0), e = at(p, 1);
    a.attr("spring_init") = make_tuple(s, e, at(p, 2));
    double x = (v(s, 0) + v(e, 0)) / 2, y = (v(s, 1) + v(e, 1)) / 2;
    a.attr("rot_center") = make_tuple(x, y);
    a.attr("box_ang") = std::atan2(n(a.attr("last_y")) - y, n(a.attr("last_x")) - x);
}
void spring_transform(O a, double x, double y) {
    O init = attr(a, "spring_init");
    if (!yes(init))
        return;
    O s = at(init, 0), e = at(init, 1);
    double sx = v(s, 0), sy = v(s, 1), ex = v(e, 0), ey = v(e, 1), w = v(init, 2);
    Str op = strval(a.attr("box_op"));
    if (op == "rotate") {
        O p = a.attr("rot_center");
        double cx = v(p, 0), cy = v(p, 1), ang = std::atan2(y - cy, x - cx) - n(a.attr("box_ang"));
        auto rotate = [&](double &px, double &py) {
            double u = px - cx, q = py - cy;
            px = cx + u * cos(ang) - q * sin(ang);
            py = cy + u * sin(ang) + q * cos(ang);
        };
        rotate(sx, sy);
        rotate(ex, ey);
    } else {
        double length = std::hypot(ex - sx, ey - sy);
        if (!length)
            length = 1;
        double ux = (ex - sx) / length, uy = (ey - sy) / length, tx = sx - uy * w / 2,
               ty = sy + ux * w / 2;
        if (op == "resize" || op == "spring_w")
            w = std::max(n(a.attr("SPRING_MIN_W")), (x - tx) * uy - (y - ty) * ux);
        if (op == "resize" || op == "spring_len")
            length = (x - tx) * ux + (y - ty) * uy;
        length = std::max({length, n(a.attr("SPRING_MIN_L")), w * n(a.attr("SPRING_TILT")) * 1.5});
        sx = tx + uy * w / 2;
        sy = ty - ux * w / 2;
        ex = sx + ux * length;
        ey = sy + uy * length;
    }
    O pts = a.attr("make_spring_pts")(sx, sy, ex, ey, "width"_a = w);
    canvas(a).attr("coords")(a.attr("selected_item"), *pts);
}
void box_transform(O a, double x, double y) {
    O i = a.attr("selected_item"), c = canvas(a);
    if (yes(a.attr("is_spring")(i))) {
        spring_transform(a, x, y);
        a.attr("show_handles")();
        return;
    }
    O p = a.attr("box_pts")(i);
    if (!yes(p))
        return;
    Str op = strval(a.attr("box_op"));
    if (op == "rotate") {
        O ctr = getattr(a, "rot_center", make_tuple(0, 0));
        double cx = v(ctr, 0), cy = v(ctr, 1), ang = atan2(y - cy, x - cx),
               d = ang - n(a.attr("box_ang"));
        a.attr("box_ang") = ang;
        double co = cos(d), si = sin(d);
        V pts;
        pts.reserve(2 * len(p));
        for (auto h : p) {
            O pt = obj(h);
            double u = v(pt, 0) - cx, b = v(pt, 1) - cy;
            pts.push_back(cx + u * co - b * si);
            pts.push_back(cy + u * si + b * co);
        }
        c.attr("coords")(i, *cast(pts));
    } else if (op == "resize") {
        O start = getattr(a, "resize_anchor", at(p, 0));
        double l = v(start, 0), t = v(start, 1);
        x = std::max(x, l + 10);
        y = std::max(y, t + 10);
        if (yes(a.attr("is_box")(i)))
            c.attr("coords")(i, l, t, x, t, x, y, l, y);
        else if (yes(a.attr("is_circle")(i)) || yes(a.attr("is_star")(i))) {
            O pts =
                a.attr(yes(a.attr("is_circle")(i)) ? "make_circle_pts" : "make_star_pts")(l, t, x, y);
            c.attr("coords")(i, *pts);
        }
    }
    a.attr("show_handles")();
}
void save_selected_as_component(O a) {
    O i = a.attr("selected_item");
    if (!yes(i))
        return;
    O base = a.attr("_component_name")();
    if (!yes(base))
        return;
    base = base.attr("strip")().attr("replace")("_", " ");
    O name = base, lib = mod("components_data").attr("EMBEDDED_COMPONENTS"), c = canvas(a);
    for (int j = 1; lib.contains(name); ++j)
        name = S("{} ({})").attr("format")(base, j);
    try {
        Bounds box;
        box.box(c.attr("bbox")(i));
        O im, draw = mod("PIL.ImageDraw"), color = S("#e74c3c");
        double scale = 1, ox = box.l, oy = box.t;
        if (a.attr("image_refs").contains(i)) {
            O r = a.attr("image_refs")[i], res = image().attr("Resampling");
            im = pilCrop(r["pil_img"].attr("copy")(), corners(r));
            double sx = val(r, "sx"), sy = val(r, "sy");
            if (sx != 1 || sy != 1)
                im = im.attr("resize")(make_tuple(std::max(1, int(n(im.attr("width")) * sx)),
                                                  std::max(1, int(n(im.attr("height")) * sy))),
                                       res.attr("LANCZOS"));
            O rot = a.attr("item_rotations").attr("get")(i, 0);
            if (yes(rot))
                im = im.attr("rotate")(rot, "expand"_a = true, "resample"_a = res.attr("BICUBIC"));
            scale = n(a.attr("item_scales").attr("get")(i, 1.)) * val(r, "base");
            if (scale <= 0)
                scale = 1;
        } else {
            O aid = getattr(a, "aa_ids", D()).attr("get")(i);
            if (yes(aid))
                box.box(c.attr("bbox")(aid));
            if (box.empty())
                return;
            ox = box.l - 15;
            oy = box.t - 15;
            O bg = mod("PIL.ImageColor").attr("getrgb")(c.attr("cget")("bg"));
            im = image().attr("new")(
                "RGBA",
                make_tuple(std::max(40, int(box.r - box.l + 30)), std::max(40, int(box.b - box.t + 30))),
                make_tuple(at(bg, 0), at(bg, 1), at(bg, 2), 255));
            O d = draw.attr("Draw")(im);
            bool shape = yes(a.attr("is_shape")(i)), spring = yes(a.attr("is_spring")(i)),
                 line = c.attr("type")(i).equal(S("line"));
            O col =
                c.attr("itemcget")(i, ((shape && !spring) || (!line && !spring)) ? "outline" : "fill");
            if (yes(col))
                color = col;
            V xy = cast<V>(c.attr("coords")(i));
            L pts;
            for (size_t j = 1; j < xy.size(); j += 2)
                pts.append(make_tuple(xy[j - 1] - ox, xy[j] - oy));
            int width = std::max(2, int(n(a.attr("stroke_w").attr("get")(i, 2.))));
            if (line || spring || c.attr("gettags")(i).contains("wire")) {
                if (len(pts) > 1)
                    d.attr("line")(pts, "fill"_a = color, "width"_a = width, "joint"_a = "curve");
            } else if (shape && len(pts) > 2)
                d.attr("polygon")(pts, "outline"_a = color, "width"_a = width);
        }
        O d = draw.attr("Draw")(im);
        for (auto id : c.attr("find_withtag")("text_note")) {
            Bounds bb;
            bb.box(c.attr("bbox")(id));
            if (bb.r < box.l || bb.l > box.r || bb.t > box.b || bb.b < box.t)
                continue;
            O p = c.attr("coords")(id), text = c.attr("itemcget")(id, "text");
            if (yes(p) && yes(text))
                d.attr("text")(make_tuple((v(p, 0) - ox) / scale, (v(p, 1) - oy) / scale), text,
                               "fill"_a = color);
        }
        O b = buf();
        if (im.attr("getbands")().contains("A") || attr(im, "mode").equal(S("P")))
            im.attr("convert")("RGBA").attr("save")(b, "PNG");
        else
            im.attr("convert")("RGB").attr("save")(b, "JPEG", "quality"_a = 92);
        a.attr("thumb_cache")[name] = none();
        a.attr("temp_hidden_components").attr("discard")(name);
        a.attr("save_component_to_module")(name, encode(b));
        a.attr("build_card")(name, b.attr("getvalue")());
        O cards = a.attr("component_cards");
        if (yes(cards))
            cards.attr("insert")(0, cards.attr("pop")());
        a.attr("filter_components")();
    } catch (const std::exception &e) {
        py::print("Error saving component:", e.what());
    }
}
void rotate_selected(O a, double delta) {
    O i = a.attr("selected_item"), r = a.attr("item_rotations");
    if (!a.attr("image_refs").contains(i))
        return;
    double angle = fmod(n(r.attr("get")(i, 0)) + delta, 360.);
    r[i] = angle < 0 ? angle + 360 : angle;
    a.attr("render_image")(i);
}
void rotate_drag(O a, double x, double y) {
    O i = a.attr("selected_item"), r = a.attr("item_rotations");
    if (len(canvas(a).attr("coords")(i)) != 2)
        return;
    int rot = turn(a, i, x, y);
    if (rot != n(r.attr("get")(i, 0))) {
        r[i] = rot;
        a.attr("render_image")(i);
    }
}
void scale_specific_item(O a, O i, double f) {
    if (a.attr("image_refs").contains(i)) {
        O m = a.attr("item_scales");
        m[i] = n(m.attr("get")(i, 1.)) * f;
        a.attr("render_image")(i);
    }
}
void stretch_drag(O a, double dx, double dy) {
    adjust(a, a.attr("selected_item"), dx, dy, false, false);
}
void crop_drag(O a, double dx, double dy) {
    O i = a.attr("selected_item");
    if (a.attr("image_refs").contains(i))
        adjust(a, i, dx, dy, false, true);
}
void handle_action(O a, Str action) {
    if (action == "delete")
        a.attr("delete_selected")();
    else if (action == "save")
        save_selected_as_component(a);
    else if (action == "rotl" || action == "rotr")
        rotate_selected(a, action == "rotl" ? 15 : -15);
    else if (action == "zoomin" || action == "zoomout")
        scale_specific_item(a, a.attr("selected_item"), action == "zoomin" ? 1.15 : .87);
    else if (action == "text") {
        O text = a.attr("_note_label")();
        if (!yes(text))
            return;
        a.attr("begin_change")();
        O i = a.attr("selected_item"), c = canvas(a),
          p = yes(i) ? c.attr("coords")(i) : make_tuple(c.attr("canvasx")(150), c.attr("canvasy")(150));
        c.attr("create_text")(v(p, 0) + 80, v(p, 1), "text"_a = text, "anchor"_a = "nw",
                              "font"_a = make_tuple("Arial", std::max(6, int(12 * z(a))), "bold"),
                              "fill"_a = a.attr("pen_color"), "tags"_a = "text_note");
        a.attr("commit_change")();
        a.attr("update_workspace_counter")();
    }
}
