void on_canvas_press(O a, O event) {
    O c = canvas(a);
    a.attr("_flush_dot")();
    a.attr("clear_hover")();
    a.attr("_stroke_start") = none();
    if (hasattr(a, "text_press") && yes(a.attr("text_press")(event)))
        return;
    a.attr("finish_text_edit")();
    double x = n(c.attr("canvasx")(event.attr("x"))), y = n(c.attr("canvasy")(event.attr("y")));
    a.attr("last_x") = x;
    a.attr("press_x") = x;
    a.attr("last_y") = y;
    a.attr("press_y") = y;
    a.attr("dragging") = false;
    a.attr("box_op") = none();
    a.attr("crop_corner") = none();
    Str mode = strval(a.attr("mode"));
    O tags = c.attr("gettags")("current");
    if (mode == "select" && hasattr(a, "table_press") && !tags.contains("handle") &&
        yes(a.attr("table_press")(x, y)))
        return;
    opt(a, "table_deselect");
    tags = c.attr("gettags")("current");
    if (tags.contains("handle")) {
        a.attr("begin_change")();
        O i = a.attr("selected_item");
        if (tags.contains("box_delete") || tags.contains("delete"))
            a.attr("delete_selected")();
        else if (tags.contains("save"))
            a.attr("save_selected_as_component")();
        else if (tags.contains("spring_w") || tags.contains("spring_len")) {
            a.attr("aa_live")(i);
            spring_begin(a);
            a.attr("box_op") = tags.contains("spring_w") ? "spring_w" : "spring_len";
        } else if (tags.contains("stretchH") || tags.contains("stretchV"))
            a.attr("box_op") = tags.contains("stretchH") ? "stretch_h" : "stretch_v";
        else if (tags.contains("img_rotate")) {
            O xy = c.attr("coords")(i);
            if (len(xy) != 2)
                return;
            a.attr("box_ang") = atan2(y - v(xy, 1), x - v(xy, 0));
            a.attr("rot_start") =
                is_picture(a, i) ? picture_rotation(a, i) : a.attr("item_rotations").attr("get")(i, 0);
            a.attr("box_op") = "img_rotate";
        } else if (tags.contains("box_rotate") || tags.contains("box_resize")) {
            bool rotate = tags.contains("box_rotate");
            a.attr("aa_live")(i);
            if (yes(a.attr("is_spring")(i)))
                spring_begin(a);
            else {
                Bounds b;
                for (auto point : a.attr("box_pts")(i)) {
                    O p = obj(point);
                    b.add(v(p, 0), v(p, 1));
                }
                if (b.empty())
                    return;
                if (rotate) {
                    double cx = (b.l + b.r) / 2, cy = (b.t + b.b) / 2;
                    a.attr("rot_center") = make_tuple(cx, cy);
                    a.attr("box_ang") = atan2(y - cy, x - cx);
                } else
                    a.attr("resize_anchor") = make_tuple(b.l, b.t);
            }
            a.attr("box_op") = rotate ? "rotate" : "resize";
        } else {
            O corners = cornerMap();
            for (auto tag : tags)
                if (corners.contains(tag)) {
                    a.attr("crop_corner") = obj(tag);
                    return;
                }
            if (len(tags) > 1)
                a.attr("handle_action")(at(tags, 1));
        }
        return;
    }
    if (mode == "select") {
        O i = a.attr("pick_item")();
        if (yes(i) &&
            (a.attr("image_refs").contains(i) || yes(a.attr("is_shape")(i)) || is_picture(a, i))) {
            a.attr("selected_item") = i;
            a.attr("dragging") = true;
            a.attr("begin_change")();
            if (yes(a.attr("is_shape")(i)))
                a.attr("aa_live")(i);
        } else
            a.attr("selected_item") = none();
        a.attr("show_handles")();
    } else if (mode == "eraser") {
        a.attr("begin_change")();
        a.attr("erase_at")(x, y);
    } else if (mode == "draw" || mode == "straight_line" || mode == "cable" || mode == "box" ||
               mode == "circle" || mode == "star" || mode == "spring") {
        a.attr("selected_item") = none();
        a.attr("show_handles")();
        a.attr("begin_change")();
        if (mode == "draw" || mode == "straight_line" || mode == "cable")
            a.attr("_stroke_start") = make_tuple(x, y);
        else {
            O id, pen = a.attr("pen_color"), width = a.attr("tool_size");
            if (mode == "spring") {
                O points = a.attr("make_spring_pts")(x, y, x, y + 1, "width"_a = 4);
                id = c.attr("create_line")(*points, "fill"_a = pen, "width"_a = width,
                                           "capstyle"_a = "round", "joinstyle"_a = "round",
                                           "tags"_a = "spring_shape");
            } else {
                O points = mode == "box" ? cast(V{x, y, x, y, x, y, x, y})
                                         : a.attr(mode == "circle" ? "make_circle_pts"
                                                                   : "make_star_pts")(x, y, x, y);
                id = c.attr("create_polygon")(*points, "outline"_a = pen, "fill"_a = "",
                                              "width"_a = width, "tags"_a = mode + "_shape");
            }
            a.attr(("temp_" + mode + "_id").c_str()) = id;
            a.attr("stroke_w")[id] = width;
            a.attr("live").attr("add")(id);
        }
    }
    opt(a, "update_workspace_counter");
}
void on_canvas_drag(O a, O event) {
    O c = canvas(a), i = attr(a, "selected_item"), op = attr(a, "box_op"),
      line = attr(a, "temp_line_id"), start = attr(a, "_stroke_start");
    double x = n(c.attr("canvasx")(event.attr("x"))), y = n(c.attr("canvasy")(event.attr("y")));
    double dx = x - n(a.attr("last_x")), dy = y - n(a.attr("last_y"));
    Str mode = strval(attr(a, "mode"));
    if (yes(attr(a, "_text_sel_active")))
        a.attr("text_drag")(x, y);
    else if (!attr(a, "_table_op").is_none())
        a.attr("table_drag")(x, y);
    else if (is_picture(a, i) && picture_handle_drag(a, x, y)) {
    } else if (op.equal(S("img_rotate")) && a.attr("image_refs").contains(i))
        rotate_drag(a, x, y);
    else if ((op.equal(S("stretch_h")) || op.equal(S("stretch_v"))) && a.attr("image_refs").contains(i))
        stretch_drag(a, dx, dy);
    else if (yes(op) && yes(a.attr("is_shape")(i)))
        box_transform(a, x, y);
    else if (yes(attr(a, "crop_corner")))
        crop_drag(a, dx, dy);
    else if ((mode == "draw" || mode == "straight_line" || mode == "cable") && !start.is_none() &&
             !yes(line)) {
        double sx = v(start, 0), sy = v(start, 1);
        if (std::hypot(x - sx, y - sy) >= 2)
            a.attr("temp_line_id") =
                a.attr(mode == "cable" ? "new_cable_line" : "new_pen_line")(sx, sy, x, y);
    } else if (mode == "draw" && yes(line)) {
        // Tk accepts coordinate pairs at the end of an existing line.
        // Preserve a single canvas item and avoid copying the entire path through Python.
        c.attr("insert")(line, "end", py::make_tuple(x,y));
    } else if ((mode == "straight_line" || mode == "cable") && yes(line)) {
        O p = c.attr("coords")(line);
        c.attr("coords")(line, at(p, 0), at(p, 1), x, y);
    } else if ((mode == "box" || mode == "circle" || mode == "star" || mode == "spring") &&
               yes(attr(a, ("temp_" + mode + "_id").c_str()))) {
        O id = a.attr(("temp_" + mode + "_id").c_str());
        double sx = n(a.attr("press_x")), sy = n(a.attr("press_y"));
        double l = std::min(sx, x), r = std::max(sx, x), t = std::min(sy, y), b = std::max(sy, y),
               mx = (l + r) / 2;
        if (mode == "box")
            c.attr("coords")(id, l, t, r, t, r, b, l, b);
        else {
            O pts = mode == "spring"
                        ? a.attr("make_spring_pts")(mx, t, mx, std::max(b, t + 1),
                                                    "width"_a = std::max(r - l, 4.))
                        : a.attr(mode == "circle" ? "make_circle_pts" : "make_star_pts")(sx, sy, x, y);
            c.attr("coords")(id, *pts);
        }
    } else if (mode == "eraser")
        a.attr("erase_at")(x, y);
    else if (yes(attr(a, "dragging")) && yes(i)) {
        c.attr("move")(i, dx, dy);
        O aid = getattr(a, "aa_ids", D()).attr("get")(i);
        if (yes(aid))
            c.attr("move")(aid, dx, dy);
        a.attr("show_handles")();
    }
    a.attr("last_x") = x;
    a.attr("last_y") = y;
}
void on_canvas_release(O a, O event) {
    if (yes(attr(a, "_text_sel_active"))) {
        a.attr("text_release")();
        return;
    }
    if (!attr(a, "_table_op").is_none()) {
        a.attr("table_release")(event);
        return;
    }
    O dot = none(), start = attr(a, "_stroke_start"), line = attr(a, "temp_line_id");
    bool cable = attr(a, "mode").equal(S("cable"));
    if (!start.is_none() && line.is_none() && !cable) {
        dot = a.attr("new_pen_line")(at(start, 0), at(start, 1), at(start, 0), at(start, 1));
        a.attr("temp_line_id") = dot;
    }
    a.attr("_stroke_start") = none();
    for (Str kind : {"box", "circle", "star", "spring"}) {
        O i = attr(a, ("temp_" + kind + "_id").c_str());
        if (!yes(i))
            continue;
        bool undersized;
        if (kind == "box") {
            O p = a.attr("box_pts")(i);
            undersized = len(p) < 3 || std::abs(v(at(p, 2), 0) - v(at(p, 0), 0)) < 6 ||
                    std::abs(v(at(p, 2), 1) - v(at(p, 0), 1)) < 6;
        } else if (kind == "spring") {
            O p = a.attr("spring_params")(i);
            undersized = !yes(p) || v(p, 2) < 14 || v(p, 5) < 30;
        } else
            undersized = yes(a.attr("too_small")(i));
        if (undersized)
            a.attr("remove_item")(i);
        else
            a.attr("selected_item") = none();
        break;
    }
    if (yes(line) && cable) {
        O p = canvas(a).attr("coords")(line);
        if (len(p) >= 4 && std::hypot(v(p, -2) - v(p, 0), v(p, -1) - v(p, 1)) < 10)
            a.attr("remove_item")(line);
    }
    for (auto key : {"temp_line_id", "temp_box_id", "temp_circle_id", "temp_star_id", "temp_spring_id",
                     "crop_corner", "box_op"})
        a.attr(key) = none();
    a.attr("aa_finish")();
    a.attr("refresh_cables")();
    if (!dot.is_none()) {
        a.attr("_dot_item") = dot;
        a.attr("_dot_job") = a.attr("after")(520, a.attr("_flush_dot"));
    } else
        a.attr("commit_change")();
    a.attr("show_handles")();
    opt(a, "update_workspace_counter");
}
