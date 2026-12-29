void wheel(O a, O event) {
    O i = a.attr("selected_item");
    bool up = num(event.attr("delta")) > 0;
    bool component = yes(i) && a.attr("image_refs").contains(i);
    if (component || yes(a.attr("is_picture")(i))) {
        a.attr("begin_change")();
        a.attr(component ? "scale_specific_item" : "scale_picture")(i, up ? 1.1 : .9);
        a.attr("commit_change")();
    } else if (!yes(i)) {
        double base =
            num(a.attr(yes(attr(a, "_zoom_anim_job")) ? "_zoom_goal" : "current_zoom_scale"));
        a.attr("_zoom_from_slider") = false;
        a.attr("smooth_zoom")(base * (up ? 1.1 : 1 / 1.1));
    }
}
void slider(O a, O value) {
    double v = num(py::float_(value));
    a.attr("_zoom_from_slider") = true;
    a.attr("smooth_zoom")(v < 50 ? .02 + v / 50 * .98 : 1 + (v - 50) / 50 * 5);
}
void smooth_zoom(O a, double target) {
    a.attr("_zoom_goal") = std::clamp(target, .02, 6.);
    if (attr(a, "_zoom_anim_job").is_none())
        a.attr("_zoom_anim_job") = a.attr("after")(1, a.attr("_zoom_anim_step"));
}
void step(O a) {
    a.attr("_zoom_anim_job") = none();
    double goal = num(a.attr("_zoom_goal")), z = num(a.attr("current_zoom_scale")),
           ratio = goal / z;
    double next = std::abs(ratio - 1) < .003 ? goal : z * std::pow(ratio, .35);
    a.attr("apply_zoom")(next);
    if (std::abs(next - goal) > 1e-9)
        a.attr("_zoom_anim_job") = a.attr("after")(16, a.attr("_zoom_anim_step"));
    else if (!yes(attr(a, "_zoom_from_slider")))
        sync_slider(a);
}
void zoom_begin(O a) {
    O c = a.attr("canvas");
    a.attr("_zoom_gen") = cast<int>(getattr(a, "_zoom_gen", int_(0))) + 1;
    a.attr("_zoom_queue") = none();
    O tags = mod("canvas_tools_zoom_text").attr("ZOOM_TAGS"), bb = c.attr("bbox")(*tags);
    double x, y;
    if (yes(bb)) {
        x = (num(at(bb, 0)) + num(at(bb, 2))) / 2;
        y = (num(at(bb, 1)) + num(at(bb, 3))) / 2;
    } else {
        x = num(c.attr("canvasx")(num(c.attr("winfo_width")()) / 2));
        y = num(c.attr("canvasy")(num(c.attr("winfo_height")()) / 2));
    }
    a.attr("_zoom_anchor_pt") = make_tuple(x, y);
    a.attr("_zoom_total") = 1.;
    a.attr("_zoom_font") = none();
    a.attr("clear_hover")();
    c.attr("delete")("handle");
    optional(a, "table_zoom_begin");
    c.attr("itemconfigure")("aa", "state"_a = "hidden");
    for (auto i : a.attr("stroke_items")())
        c.attr("itemconfig")(i, "state"_a = "normal");
}
void apply_zoom(O a, double target) {
    O c = a.attr("canvas");
    target = std::clamp(target, .02, 6.);
    double f = target / num(a.attr("current_zoom_scale"));
    if (std::abs(f - 1) < 1e-6)
        return;
    if (attr(a, "_zoom_job").is_none() || attr(a, "_zoom_anchor_pt").is_none())
        zoom_begin(a);
    O point = a.attr("_zoom_anchor_pt"), xf = getattr(a, "_zoom_xf", make_tuple(1., 0., 0.));
    double x = num(at(point, 0)), y = num(at(point, 1));
    a.attr("current_zoom_scale") = target;
    a.attr("_zoom_total") = num(a.attr("_zoom_total")) * f;
    a.attr("_zoom_xf") = make_tuple(num(at(xf, 0)) * f, num(at(xf, 1)) * f + x * (1 - f),
                                    num(at(xf, 2)) * f + y * (1 - f));
    O origin = attr(a, "_grid_origin");
    if (!origin.is_none()) {
        origin[int_(0)] = x + (num(at(origin, 0)) - x) * f;
        origin[int_(1)] = y + (num(at(origin, 1)) - y) * f;
    }
    c.attr("scale")("all", x, y, f, f);
    a.attr("_zoom_fix_anchors")();
    O scales = a.attr("item_scales"), widths = a.attr("stroke_w");
    for (auto i : a.attr("image_refs"))
        scales[i] = num(scales[i]) * f;
    for (auto i : a.attr("stroke_items")()) {
        double w = num(widths.attr("get")(i, 1.)) * f;
        widths[i] = w;
        c.attr("itemconfig")(i, "width"_a = w);
    }
    a.attr("text_apply_zoom_fonts")();
    if (!yes(attr(a, "_zoom_live_job")))
        a.attr("_zoom_live_job") = a.attr("after")(50, a.attr("_zoom_live_render"));
    cancel(a, "_zoom_job");
    a.attr("_zoom_job") = a.attr("after")(150, a.attr("finalize_zoom"));
}
bool intersects(O c, double l, double t, double r, double b) {
    double x = num(c.attr("canvasx")(0)), y = num(c.attr("canvasy")(0));
    return r >= x && l <= x + num(c.attr("winfo_width")()) && b >= y &&
           t <= y + num(c.attr("winfo_height")());
}
bool image_visible(O a, O i) {
    O c = a.attr("canvas"), r = a.attr("image_refs").attr("get")(i), xy = c.attr("coords")(i);
    if (r.is_none() || len(xy) != 2)
        return true;
    O size = r["pil_img"].attr("size"), cr = crop(r);
    double x = num(at(xy, 0)), y = num(at(xy, 1)),
           s = num(a.attr("item_scales").attr("get")(i, 1.)) * val(r, "base");
    double rad =
        std::hypot(num(at(size, 0)) * (1 - num(at(cr, 0)) - num(at(cr, 2))) * s * val(r, "sx"),
                   num(at(size, 1)) * (1 - num(at(cr, 1)) - num(at(cr, 3))) * s * val(r, "sy")) /
            2 +
        4;
    return intersects(c, x - rad, y - rad, x + rad, y + rad);
}
bool bbox_visible(O a, O i) {
    O c = a.attr("canvas"), b = c.attr("bbox")(i);
    return yes(b) && intersects(c, num(at(b, 0)), num(at(b, 1)), num(at(b, 2)), num(at(b, 3)));
}
void live_render(O a) {
    a.attr("_zoom_live_job") = none();
    O prev = a.attr("_skip_aa"), sel = a.attr("selected_item");
    a.attr("_skip_aa") = true;
    a.attr("selected_item") = none();
    auto reset = [&] {
        a.attr("_skip_aa") = prev;
        a.attr("selected_item") = sel;
    };
    try {
        for (auto i : L(obj(a.attr("image_refs"))))
            if (image_visible(a, obj(i)))
                a.attr("render_image")(i);
        if (hasattr(a, "rescale_inserted_pictures"))
            a.attr("rescale_inserted_pictures")("fast"_a = true, "visible_only"_a = true);
        optional(a, "table_zoom_live");
    } catch (...) {
        reset();
        throw;
    }
    reset();
    optional(a, "grid_refresh");
}
void bg_pass(O a, O gen) {
    O q = attr(a, "_zoom_queue");
    if (!gen.equal(getattr(a, "_zoom_gen", int_(0))) || !yes(q))
        return;
    auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(12);
    while (yes(q) && std::chrono::steady_clock::now() < until) {
        O job = q.attr("popleft")(), kind = at(job, 0), i = at(job, 1);
        try {
            if (kind.equal(S("i"))) {
                if (a.attr("image_refs").contains(i))
                    a.attr("render_image")(i);
            } else if (kind.equal(S("p")))
                a.attr("rescale_picture")(i);
            else if (yes(a.attr("canvas").attr("type")(i)) && !a.attr("live").contains(i))
                a.attr("aa_render")(i);
        } catch (py::error_already_set &e) {
            py::print("Zoom redraw error:", e.what());
        }
    }
    if (yes(q))
        a.attr("after")(3, a.attr("_zoom_bg_pass"), gen);
}
void finalize_zoom(O a) {
    a.attr("_zoom_job") = none();
    cancel(a, "_zoom_live_job");
    a.attr("_zoom_anchor_pt") = none();
    a.attr("_zoom_total") = 1.;
    O gen = getattr(a, "_zoom_gen", int_(0));
    L images, hidden, queue;
    for (auto i : L(obj(a.attr("image_refs")))) {
        if (image_visible(a, obj(i)))
            a.attr("render_image")(i);
        else
            images.append(make_tuple("i", i));
    }
    a.attr("show_handles")();
    optional(a, "table_zoom_end");
    for (auto i : a.attr("stroke_items")())
        (bbox_visible(a, obj(i)) ? queue : hidden).append(make_tuple("s", i));
    if (hasattr(a, "rescale_inserted_pictures"))
        for (auto i :
             a.attr("rescale_inserted_pictures")("fast"_a = false, "visible_only"_a = true))
            queue.append(make_tuple("p", i));
    queue.attr("extend")(images);
    queue.attr("extend")(hidden);
    a.attr("_zoom_queue") = mod("collections").attr("deque")(queue);
    bg_pass(a, gen);
    optional(a, "grid_refresh");
    if (yes(attr(a, "current_project")) || yes(a.attr("image_refs")) ||
        yes(a.attr("stroke_items")()) || yes(attr(a, "_picture_items")))
        a.attr("_schedule_autosave")();
}
