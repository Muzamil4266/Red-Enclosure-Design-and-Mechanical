using Point = pair<double, double>;
using Quad = array<Point, 4>;
const Quad whole = {Point{0, 0}, {1, 0}, {1, 1}, {0, 1}};
O image() { return mod("PIL.Image"); }
O load(O path, double rot, O side) {
    O im = image().attr("open")(path);
    T target = py::make_tuple(side, side);
    if (yes(side) && strval(im.attr("format")) == "JPEG")
        im.attr("draft")("RGB", target);
    im = mod("PIL.ImageOps").attr("exif_transpose")(im).attr("convert")("RGB");
    if (yes(side) && max(im.attr("width").cast<int>(), im.attr("height").cast<int>()) > side.cast<int>())
        im.attr("thumbnail")(target, image().attr("Resampling").attr("LANCZOS"));
    if (fmod(rot, 360) != 0)
        im = im.attr("rotate")(-rot, "expand"_a = true);
    return im;
}
bool full_quad(Quad q) {
    for (int i = 0; i < 4; i++)
        if (abs(q[i].first - whole[i].first) >= .003 || abs(q[i].second - whole[i].second) >= .003)
            return false;
    return true;
}
void scale_quad(O im, Quad &q) {
    int w = im.attr("width").cast<int>(), h = im.attr("height").cast<int>();
    for (auto &[x, y] : q) {
        if (!isfinite(x) || !isfinite(y) || abs(x) > 100 || abs(y) > 100)
            throw py::value_error("Invalid crop");
        x *= w;
        y *= h;
    }
}
O crop(O im, Quad q) {
    if (full_quad(q))
        return im;
    scale_quad(im, q);
    auto dist = [&](int a, int b) { return hypot(q[a].first - q[b].first, q[a].second - q[b].second); };
    int w = max(dist(0, 1), dist(3, 2)), h = max(dist(0, 3), dist(1, 2));
    if (w < 8 || h < 8)
        return im;
    L coords;
    for (int i : {0, 3, 2, 1}) {
        coords.append(q[i].first);
        coords.append(q[i].second);
    }
    return im.attr("transform")(py::make_tuple(w, h), image().attr("Transform").attr("QUAD"), T(coords),
                                image().attr("Resampling").attr("BICUBIC"));
}
O enhance_page(O im, int level) {
    if (level <= 0)
        return im;
    auto hist = im.attr("convert")("L").attr("histogram")().cast<vector<long long>>();
    long long total = 0, sum = 0;
    for (auto v : hist)
        total += v;
    for (int i = 0; i < 256; i++) {
        sum += hist.at(i);
        if (sum < .98 * total)
            continue;
        if (i > 20 && i < 235) {
            double gain = min(1.55, 240. / i);
            L lut;
            int entries = 256 * py::len(im.attr("getbands")());
            for (int j = 0; j < entries; j++)
                lut.append(min(255, int((j % 256) * gain + .5)));
            im = im.attr("point")(lut);
        }
        break;
    }
    double radius = max(.8, max(im.attr("width").cast<int>(), im.attr("height").cast<int>()) / 1500.);
    O mask = mod("PIL.ImageFilter").attr("UnsharpMask");
    im = im.attr("filter")(mask(radius, level == 1 ? 70 : level == 2 ? 120 : 190, 2));
    if (level >= 2)
        im = im.attr("filter")(mask(radius * 5, 15 + 12 * level, 2));
    return im;
}
using U = unsigned char;
template <class V> using Array = py::array_t<V, py::array::c_style | py::array::forcecast>;
O resize_small(O cv, O src, int w, int h, int factor) {
    return cv.attr("resize")(src, py::make_tuple(max(8, w / factor), max(8, h / factor)),
                             "interpolation"_a = cv.attr("INTER_AREA"));
}
O background(O cv, O np, O src, int w, int h, bool sharp) {
    int k = sharp ? 5 : 7, d = sharp ? 4 : 8;
    O small = resize_small(cv, src, w, h, d);
    small = cv.attr("dilate")(small, np.attr("ones")(py::make_tuple(k, k), np.attr("uint8")));
    double s = max(8, min(w, h) / d);
    small =
        cv.attr("GaussianBlur")(small, py::make_tuple(0, 0), sharp ? max(3., s / 25.) : max(2., s * .1));
    return cv.attr("resize")(small, py::make_tuple(w, h), "interpolation"_a = cv.attr("INTER_LINEAR"));
}
Array<float> shade(O cv, O np, Array<float> src) {
    if (src.ndim() != 2)
        throw py::value_error("Expected a brightness plane");
    int h = src.shape(0), w = src.shape(1);
    Array<float> bg = background(cv, np, src, w, h, false).cast<Array<float>>();
    float target = np.attr("percentile")(bg, 92).cast<float>();
    if (bg.size() != src.size())
        throw py::value_error("Background size mismatch");
    auto in = src.data();
    auto out = bg.mutable_data();
    {
        py::gil_scoped_release release;
        for (py::ssize_t i = 0; i < src.size(); i++)
            out[i] = clamp(in[i] * (target / max(out[i], 20.f)), 0.f, 255.f);
    }
    return bg;
}
U byteval(float x) { return U(clamp(x, 0.f, 255.f)); }
O color_page(O im, double white, float gamma, double clahe, float sat, float contrast, float warm,
             bool gray) {
    O cv = mod("cv2"), np = mod("numpy");
    O rgb = np.attr("asarray")(im.attr("convert")("RGB"));
    Array<U> lab = cv.attr("cvtColor")(rgb, cv.attr("COLOR_RGB2LAB")).cast<Array<U>>();
    if (lab.ndim() != 3 || lab.shape(2) != 3)
        throw py::value_error("Expected RGB");
    int h = lab.shape(0), w = lab.shape(1);
    Array<U> light({h, w});
    {
        auto lum = shade(cv, np, cv.attr("extractChannel")(lab, 0).cast<Array<float>>());
        O small = resize_small(cv, lum, w, h, 4);
        double low = np.attr("percentile")(small, 1.).cast<double>();
        float lo = low, range = max(np.attr("percentile")(small, white).cast<double>(), low + 40) - low;
        // Combine level mapping, clipping, gamma and contrast in one traversal.
        auto p = lum.data();
        auto out = light.mutable_data();
        py::gil_scoped_release release;
        for (py::ssize_t i = 0; i < light.size(); i++) {
            float v = clamp((p[i] - lo) * 255.f / range, 0.f, 255.f);
            if (gamma != 1.f)
                v = 255.f * pow(v / 255.f, gamma);
            if (contrast != 1.f)
                v = (v - 128.f) * contrast + 128.f;
            out[i] = byteval(v);
        }
    }
    if (clahe > 0) {
        O eq = cv.attr("createCLAHE")(2.5, py::make_tuple(8, 8)).attr("apply")(light);
        light = cv.attr("addWeighted")(light, 1. - clahe, eq, clahe, 0).cast<Array<U>>();
    }
    if (light.size() * 3 != lab.size())
        throw py::value_error("Lightness size mismatch");
    auto l = light.data();
    auto b = lab.mutable_data();
    {
        py::gil_scoped_release release;
        for (py::ssize_t i = 0; i < light.size(); i++, b += 3) {
            b[0] = l[i];
            b[1] = gray ? 128 : byteval(128.f + (b[1] - 128.f) * sat);
            b[2] = gray ? 128 : byteval(128.f + (b[2] - 128.f) * sat + warm);
        }
    }
    return image().attr("fromarray")(cv.attr("cvtColor")(lab, cv.attr("COLOR_LAB2RGB")));
}
O filter_page(O im, string name) {
    if (name == "auto")
        return color_page(im, 93, 1, .2, 1.12, 1.1, 0, false);
    if (name == "bw")
        return color_page(im, 92, 1.2, .3, 0, 1.2, 0, true);
    if (name == "vibrant")
        return color_page(im, 92, .95, .35, 1.75, 1.25, 0, false);
    if (name == "soft")
        return color_page(im, 97, .8, 0, .9, .95, 4, false);
    if (name != "sharp" && name != "ocv")
        return im;
    O cv = mod("cv2"), np = mod("numpy");
    O g = np.attr("asarray")(mod("PIL.ImageOps").attr("grayscale")(im)), out;
    int w = im.attr("width").cast<int>(), h = im.attr("height").cast<int>();
    if (name == "sharp") {
        O norm = cv.attr("divide")(g, background(cv, np, g, w, h, true), "scale"_a = 255);
        Array<U> lut(256);
        for (int i = 0; i < 256; i++)
            lut.mutable_data()[i] =
                byteval(255.f * pow(clamp((i - 85.f) * 2.125f, 0.f, 255.f) / 255.f, 1.35f));
        out = cv.attr("LUT")(norm, lut);
    } else {
        O sm = cv.attr("medianBlur")(cv.attr("GaussianBlur")(g, py::make_tuple(3, 3), 0), 3);
        out = cv.attr("adaptiveThreshold")(sm, 255, cv.attr("ADAPTIVE_THRESH_GAUSSIAN_C"),
                                           cv.attr("THRESH_BINARY"), max(21, (min(h, w) / 18) | 1), 14);
    }
    return image().attr("fromarray")(out).attr("convert")("RGB");
}
void bind_imaging(py::module_ &m) {
    m.attr("MAX_PHOTOS") = 500;
    m.attr("PREVIEW_MAX") = 2200;
    m.attr("START_FULL") = false;
    m.attr("THUMB") = 96;
    m.attr("FINAL_MAX_SIDE") = 3000;
    m.attr("DET_MAX_SIDE") = 1600;
    m.attr("DEFAULT_FILTER") = "auto";
    m.attr("DEFAULT_SHARPEN") = 2;
    m.attr("FULL_QUAD") = py::cast(whole);
    m.attr("IMAGE_TYPES") =
        py::cast(vector<pair<string, string>>{{"Images", "*.png *.jpg *.jpeg *.bmp *.tiff *.webp"}});
    m.attr("FILTERS") = py::cast(vector<pair<string, string>>{{"original", "Original"},
                                                              {"auto", "Auto"},
                                                              {"bw", "B&W"},
                                                              {"vibrant", "Vibrant"},
                                                              {"soft", "Soft Tone"},
                                                              {"sharp", "Sharp Black"},
                                                              {"ocv", "OCV B&W"}});
    m.attr("SHARPEN_LEVELS") =
        py::cast(vector<pair<string, int>>{{"Off", 0}, {"Low", 1}, {"Medium", 2}, {"High", 3}});
    m.attr("GRAY_FILTERS") = py::make_tuple("bw", "sharp", "ocv");
    m.def("load_oriented", load, "path"_a, "rot"_a = 0, "max_side"_a = none());
    m.def("is_full_quad", full_quad, "quad"_a);
    m.def(
        "order_quad",
        [](Quad q) {
            auto sum = [](Point p, Point b) { return p.first + p.second < b.first + b.second; };
            auto diff = [](Point p, Point b) { return p.second - p.first < b.second - b.first; };
            return Quad{*min_element(q.begin(), q.end(), sum), *min_element(q.begin(), q.end(), diff),
                        *max_element(q.begin(), q.end(), sum), *max_element(q.begin(), q.end(), diff)};
        },
        "pts"_a);
    m.def("crop_to_quad", crop, "img"_a, "quad"_a);
    m.def("enhance", enhance_page, "img"_a, "level"_a);
    m.def("_shade_fix", shade, "cv2"_a, "np"_a, "L"_a);
    m.def("_color_filter", color_page, "img"_a, "white_pct"_a, "gamma"_a, "clahe"_a, "sat"_a,
          "contrast"_a = 1., "warm"_a = 0., "gray"_a = false);
    m.def("apply_filter", filter_page, "img"_a, "name"_a);
    m.def(
        "process_page",
        [](O im, int level, string f) { return filter_page(enhance_page(im, level), f); }, "img"_a,
        "sharpen"_a, "filt"_a);
    m.def(
        "build_scanned",
        [](O path, Quad q, string f, double rot, int level, O side) {
            return filter_page(enhance_page(crop(load(path, rot, side), q), level), f);
        },
        "path"_a, "quad"_a, "filt"_a, "rot"_a, "sharpen"_a = 2, "max_side"_a = none());
    m.def(
        "draw_crop_overlay",
        [](O im, Quad q, O color, int width) {
            scale_quad(im, q);
            L pts = py::cast(q);
            O mask = image().attr("new")("L", im.attr("size"), 0),
              draw = mod("PIL.ImageDraw").attr("Draw");
            draw(mask).attr("polygon")(pts, "fill"_a = 255);
            O out = image().attr("composite")(
                im, mod("PIL.ImageEnhance").attr("Brightness")(im).attr("enhance")(.4), mask);
            pts.append(q[0]);
            draw(out).attr("line")(pts, "fill"_a = color, "width"_a = width);
            return out;
        },
        "img"_a, "quad"_a, "color"_a = "#00e5ff", "width"_a = 3);
}
