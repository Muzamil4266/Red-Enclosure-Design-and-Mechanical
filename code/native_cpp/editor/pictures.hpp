O registry(O a) { return getattr(a, "_picture_items", D()); }
bool is_picture(O a, O i) { return !i.is_none() && registry(a).contains(i); }
O load_picture(O path) {
    O src = image().attr("open")(path), im;
    try {
        if (yes(attr(src, "is_animated"))) {
            src.attr("seek")(0);
            im = src.attr("copy")();
        } else
            im = mod("PIL.ImageOps").attr("exif_transpose")(src);
        im = im.attr("convert")("RGBA");
    } catch (...) {
        src.attr("close")();
        throw;
    }
    src.attr("close")();
    double w = n(im.attr("width")), h = n(im.attr("height")), k = 2048 / std::max(w, h);
    if (k < 1)
        im = im.attr("resize")(make_tuple(std::max(1, int(w * k)), std::max(1, int(h * k))),
                               image().attr("Resampling").attr("LANCZOS"));
    return im;
}
void place_pictures(O a, O images) {
    a.attr("init_insert_picture")();
    O c = canvas(a);
    double zoom = z(a), w = std::max(200., n(c.attr("winfo_width")())),
           h = std::max(200., n(c.attr("winfo_height")()));
    double left = n(c.attr("canvasx")(0)) + 40, x = left, y = n(c.attr("canvasy")(0)) + 40, row = 0;
    opt(a, "begin_change");
    for (auto p : images) {
        double iw = n(p.attr("width")), ih = n(p.attr("height")),
               k = std::min({1., w * .4 / iw, h * .4 / ih});
        double sw = std::max(1, int(iw * k)), sh = std::max(1, int(ih * k));
        if (x + sw > left + w - 80 && x > left) {
            x = left;
            y += row + 24;
            row = 0;
        }
        a.attr("_add_picture_item")(p, x + sw / 2, y + sh / 2, sw / zoom / iw);
        x += sw + 24;
        row = std::max(row, sh);
    }
    opt(a, "commit_change");
    opt(a, "update_workspace_counter");
}
void open_insert_picture(O a) {
    O paths = a.attr("_choose_pictures")();
    if (!yes(paths))
        return;
    L loaded, failed;
    for (auto h : paths)
        try {
            loaded.append(load_picture(obj(h)));
        } catch (const std::exception &e) {
            failed.append(S("{}: {}").attr("format")(mod("os.path").attr("basename")(h), e.what()));
        }
    if (len(loaded))
        place_pictures(a, loaded);
    a.attr("_picture_notice")(len(loaded), failed);
}
O add_picture_item(O a, O im, double x, double y, double s, O crop, double sx, double sy, int rot,
                   O cache) {
    a.attr("init_insert_picture")();
    O c = canvas(a), id = c.attr("create_image")(x, y, "anchor"_a = "center",
                                                 "tags"_a = make_tuple("inserted_picture"));
    registry(a)[id] =
        D("pil"_a = im, "scale"_a = s, "crop"_a = (yes(crop) ? L(crop) : L(cast(V(4)))), "sx"_a = sx,
          "sy"_a = sy, "rot"_a = (rot % 360 + 360) % 360, "photo"_a = none(), "key"_a = none(),
          "hq"_a = false, "cache"_a = (cache.is_none() ? O(D()) : cache));
    try {
        a.attr("_send_picture_to_back")(id);
        a.attr("_render_picture")(id);
    } catch (...) {
        registry(a).attr("pop")(id, none());
        c.attr("delete")(id);
        throw;
    }
    return id;
}
O picture_size(O a, O r, O zoom) {
    O im = r["pil"], cr = r["crop"];
    double w = n(im.attr("width")), h = n(im.attr("height"));
    int cw = std::max(1, int((1 - v(cr, 2)) * w) - int(v(cr, 0) * w)),
        ch = std::max(1, int((1 - v(cr, 3)) * h) - int(v(cr, 1) * h));
    double s = n(r["scale"]) * (zoom.is_none() ? z(a) : n(zoom));
    double tw = std::max(2., std::trunc(cw * s * n(r["sx"]))),
           th = std::max(2., std::trunc(ch * s * n(r["sy"])));
    double k = std::min(1., 6000 / std::max(tw, th));
    if (!std::isfinite(tw) || !std::isfinite(th))
        throw py::value_error("Invalid picture dimensions");
    return make_tuple(cw, ch, std::max(2, int(tw * k)), std::max(2, int(th * k)));
}
O picture_key(O a, O r) {
    O d = picture_size(a, r, none());
    return make_tuple(at(d, 2), at(d, 3), py::tuple(r["crop"]), r["rot"]);
}
O picture_rotation(O a, O i) {
    O r = registry(a).attr("get")(i);
    return yes(r) ? obj(r["rot"]) : O(I(0));
}
struct Frame {
    double x, y, w, h, co, si;
    Frame(O r, O p, double zoom) : x(v(p, 0)), y(v(p, 1)) {
        O im = r["pil"], cr = r["crop"];
        double s = n(r["scale"]) * zoom / 2, angle = n(r["rot"]) * rad;
        w = n(im.attr("width")) * (1 - v(cr, 0) - v(cr, 2)) * s * n(r["sx"]);
        h = n(im.attr("height")) * (1 - v(cr, 1) - v(cr, 3)) * s * n(r["sy"]);
        co = std::cos(angle);
        si = std::sin(angle);
    }
};
O picture_corner_point(O a, O i, double sx, double sy) {
    Frame f(registry(a)[i], canvas(a).attr("coords")(i), z(a));
    return make_tuple(f.x + sx * f.w * f.co + sy * f.h * f.si, f.y - sx * f.w * f.si + sy * f.h * f.co);
}
O pick_picture(O a, double x, double y, double tol) {
    O c = canvas(a), ids = c.attr("find_withtag")("inserted_picture"), reg = registry(a);
    double zoom = z(a);
    for (int j = int(len(ids)) - 1; j >= 0; --j) {
        O i = at(ids, j), r = reg.attr("get")(i);
        if (r.is_none())
            continue;
        O p = c.attr("coords")(i);
        if (len(p) < 2)
            continue;
        Frame f(r, p, zoom);
        double dx = x - f.x, dy = y - f.y;
        if (std::abs(dx * f.co - dy * f.si) <= f.w + tol && std::abs(dx * f.si + dy * f.co) <= f.h + tol)
            return i;
    }
    return none();
}
void render_picture(O a, O i, bool fast) {
    O r = registry(a).attr("get")(i);
    if (r.is_none())
        return;
    O key = picture_key(a, r), res = image().attr("Resampling"), src = pilCrop(r["pil"], r["crop"]);
    O im =
        src.attr("resize")(make_tuple(at(key, 0), at(key, 1)), res.attr(fast ? "BILINEAR" : "LANCZOS"));
    if (yes(r["rot"]))
        im = im.attr("rotate")(r["rot"], "expand"_a = true,
                               "resample"_a = res.attr(fast ? "NEAREST" : "BICUBIC"));
    O photo = a.attr("_display_picture")(i, im);
    r["photo"] = photo;
    r["key"] = key;
    r["hq"] = !fast;
}
bool picture_on_screen(O a, O i, O r, O zoom) {
    O c = canvas(a), p = c.attr("coords")(i);
    if (len(p) < 2)
        return true;
    O d = picture_size(a, r, zoom);
    double radius = std::hypot(v(d, 2), v(d, 3)) / 2 + 4;
    double x = v(p, 0) - n(c.attr("canvasx")(0)), y = v(p, 1) - n(c.attr("canvasy")(0));
    return x >= -radius && x <= radius + n(c.attr("winfo_width")()) && y >= -radius &&
           y <= radius + n(c.attr("winfo_height")());
}
void rescale_picture(O a, O i, bool fast) {
    O reg = registry(a), r = reg.attr("get")(i);
    if (r.is_none())
        return;
    if (!canvas(a).attr("type")(i).equal(S("image"))) {
        reg.attr("pop")(i, none());
        return;
    }
    if ((fast || yes(r["hq"])) && picture_key(a, r).equal(r["key"]))
        return;
    render_picture(a, i, fast);
}
L rescale_inserted_pictures(O a, bool fast, bool visible) {
    L skipped;
    O reg = registry(a), zoom = py::float_(z(a));
    for (auto id : L(reg)) {
        O i = obj(id), r = reg.attr("get")(i);
        if (r.is_none())
            continue;
        if (visible && !picture_on_screen(a, i, r, zoom))
            skipped.append(i);
        else
            rescale_picture(a, i, fast);
    }
    return skipped;
}
void picture_edited(O a, O i) {
    render_picture(a, i, true);
    O job = attr(a, "_picture_hq_job");
    if (yes(job))
        a.attr("after_cancel")(job);
    a.attr("_picture_hq_job") = a.attr("after")(160, a.attr("_picture_hq_pass"), i);
    a.attr("show_handles")();
}
void picture_hq_pass(O a, O i) {
    a.attr("_picture_hq_job") = none();
    if (is_picture(a, i) && !yes(registry(a)[i]["hq"]))
        rescale_picture(a, i, false);
}
void picture_rotate_drag(O a, O i, double x, double y) {
    O r = registry(a)[i];
    int rot = turn(a, i, x, y);
    if (rot != n(r["rot"])) {
        r["rot"] = rot;
        picture_edited(a, i);
    }
}
void picture_stretch_drag(O a, O i, double dx, double dy) { adjust(a, i, dx, dy, true, false); }
void picture_crop_drag(O a, O i, double dx, double dy) { adjust(a, i, dx, dy, true, true); }
bool picture_handle_drag(O a, double x, double y) {
    O i = a.attr("selected_item"), op = attr(a, "box_op");
    if (!is_picture(a, i))
        return false;
    if (op.equal(S("img_rotate")))
        picture_rotate_drag(a, i, x, y);
    else if (op.equal(S("stretch_h")) || op.equal(S("stretch_v")) || yes(attr(a, "crop_corner")))
        adjust(a, i, x - n(a.attr("last_x")), y - n(a.attr("last_y")), true,
               !op.equal(S("stretch_h")) && !op.equal(S("stretch_v")));
    else
        return false;
    return true;
}
void scale_picture(O a, O i, double f) {
    if (is_picture(a, i)) {
        O r = registry(a)[i];
        r["scale"] = std::clamp(n(r["scale"]) * f, .01, 20.);
        picture_edited(a, i);
    }
}
void delete_picture(O a, O i) {
    if (!is_picture(a, i))
        return;
    opt(a, "begin_change");
    canvas(a).attr("delete")(i);
    registry(a).attr("pop")(i, none());
    if (attr(a, "selected_item").equal(i)) {
        a.attr("selected_item") = none();
        a.attr("show_handles")();
    }
    opt(a, "commit_change");
}
void clear_inserted_pictures(O a) {
    O reg = registry(a);
    if (reg.contains(attr(a, "selected_item")))
        a.attr("selected_item") = none();
    for (auto id : L(reg))
        canvas(a).attr("delete")(id);
    a.attr("_picture_items") = D();
}
O encode_picture(O im) {
    O b = buf();
    bool alpha = v(im.attr("getchannel")("A").attr("getextrema")(), 0) < 255;
    if (alpha)
        im.attr("save")(b, "PNG");
    else
        im.attr("convert")("RGB").attr("save")(b, "JPEG", "quality"_a = 92);
    return make_tuple(alpha ? "png" : "jpeg", encode(b));
}
O decode_picture(O data) {
    return image()
        .attr("open")(mod("io").attr("BytesIO")(mod("base64").attr("b64decode")(data)))
        .attr("convert")("RGBA");
}
L pictures(O a, bool disk) {
    L result;
    D items = registry(a);
    O c = canvas(a);
    for (auto kv : items) {
        O r = obj(kv.second), p = c.attr("coords")(kv.first);
        if (len(p) < 2)
            continue;
        O im = r["pil"], cache = r["cache"];
        D row("x"_a = at(p, 0), "y"_a = at(p, 1), "crop"_a = L(r["crop"]));
        for (auto k : {"scale", "sx", "sy", "rot"})
            row[k] = r[k];
        if (disk) {
            if (!cache.contains("enc"))
                cache["enc"] = encode_picture(im);
            row["anchor"] = "center";
            row["zoom"] = z(a);
            row["base_w"] = n(im.attr("width")) * n(r["scale"]);
            row["base_h"] = n(im.attr("height")) * n(r["scale"]);
            row["format"] = at(cache["enc"], 0);
            row["data"] = at(cache["enc"], 1);
        } else {
            row["pil"] = im;
            row["cache"] = cache;
        }
        result.append(row);
    }
    return result;
}
void restore_pictures(O a, O data, bool disk) {
    clear_inserted_pictures(a);
    if (!yes(data))
        return;
    for (auto h : data)
        try {
            O r = obj(h), im = disk ? decode_picture(r["data"]) : obj(r["pil"]), cache = get(r, "cache");
            double x = n(r["x"]), y = n(r["y"]),
                   s = r.contains("scale") ? n(r["scale"]) : n(r["base_w"]) / n(im.attr("width"));
            if (disk) {
                double prev = std::max(.01, val(r, "zoom", z(a))), ratio = z(a) / prev;
                if (!get(r, "anchor").equal(S("center"))) {
                    x += n(r["base_w"]) * prev / 2;
                    y += n(r["base_h"]) * prev / 2;
                }
                x *= ratio;
                y *= ratio;
                cache = D("enc"_a = make_tuple(get(r, "format", S("png")), r["data"]));
            }
            add_picture_item(a, im, x, y, s, get(r, "crop"), val(r, "sx"), val(r, "sy"),
                             int(val(r, "rot", 0)), cache);
        } catch (const std::exception &e) {
            py::print("Picture restore error:", e.what());
        }
}
L get_inserted_pictures_snapshot(O a) { return pictures(a, false); }
L get_inserted_pictures_state(O a) { return pictures(a, true); }
void restore_inserted_pictures_snapshot(O a, O data) { restore_pictures(a, data, false); }
void restore_inserted_pictures_state(O a, O data) { restore_pictures(a, data, true); }
double zoom_now(O a) { return z(a); }
