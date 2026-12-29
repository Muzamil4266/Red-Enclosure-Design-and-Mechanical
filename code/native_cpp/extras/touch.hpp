// Track every SYN_REPORT, including brief contacts between UI refreshes.
struct Touch {
    struct Finger {
        long long x = -1, y = -1;
    };
    map<unsigned, Finger> slots;
    unsigned current = 0;
    int w, h, cols, rows, peak = 0;
    string device;
    set<pair<int, int>> touched, pending;
    vector<pair<double, double>> dots;
    vector<pair<string, string>> keys;
    set<string> pressed, changed;
    bool dirty = false;
    Touch(string dev, int width, int height, int c, int r, vector<pair<string, string>> k)
        : w(width), h(height), cols(c), rows(r), device(dev), keys(k) {
        if (w <= 0 || h <= 0 || cols <= 0 || rows <= 0)
            throw py::value_error("Invalid touch layout");
    }
    void frame() {
        dirty = true;
        dots.clear();
        for (auto &[id, f] : slots) {
            if (f.x < 0 || f.y < 0)
                continue;
            double x = clamp(double(f.x) / w, 0., 1.), y = clamp(double(f.y) / h, 0., 1.);
            pair<int, int> cell{min(cols - 1, int(x * cols)), min(rows - 1, int(y * rows))};
            if (touched.insert(cell).second)
                pending.insert(cell);
            dots.emplace_back(x, y);
        }
        peak = max(peak, int(dots.size()));
    }
    void feed(const string &line) {
        istringstream in(line);
        string ev, code, val, extra;
        if (!(in >> ev))
            return;
        if (ev.back() == ':') {
            ev.pop_back();
            bool other = ev != device;
            if (!(in >> ev) || (other && ev != "EV_KEY"))
                return;
        }
        if (!(in >> code >> val) || in >> extra)
            return;
        if (ev == "EV_KEY") {
            if (val == "DOWN" || val == "down")
                for (auto &k : keys)
                    if (k.first == code && pressed.insert(code).second)
                        changed.insert(code);
            return;
        }
        if (ev == "EV_SYN" && code == "SYN_REPORT") {
            frame();
            return;
        }
        if (ev != "EV_ABS")
            return;
        unsigned num = 0;
        auto end = val.data() + val.size();
        auto result = from_chars(val.data(), end, num, 16);
        if (result.ec != errc() || result.ptr != end)
            return;
        if (code == "ABS_MT_SLOT")
            current = num;
        else if (code == "ABS_MT_TRACKING_ID") {
            if (num == 0xffffffffu)
                slots.erase(current);
            else
                slots.try_emplace(current);
        } else if (code == "ABS_MT_POSITION_X")
            slots[current].x = num;
        else if (code == "ABS_MT_POSITION_Y")
            slots[current].y = num;
    }
    double pct() const { return touched.size() * 100. / cols / rows; }
    T flush() {
        O positions = none();
        if (dirty)
            positions = py::cast(dots);
        T out = py::make_tuple(pending, changed, positions, pct(), peak);
        pending.clear();
        changed.clear();
        dirty = false;
        return out;
    }
    void reset() {
        touched.clear();
        pending.clear();
        peak = 0;
        dots.clear();
        dirty = true;
    }
    D result() {
        D out;
        if (touched.empty() && pressed.empty())
            return out;
        double p = pct();
        string note = p >= 98 ? "" : "  (if you did not sweep the whole screen, repeat the test)";
        out["Touch screen"] = py::make_tuple(strval(S("{:.0f}").attr("format")(p)) +
                                                 " % of screen zones responded, up to " +
                                                 to_string(peak) + " fingers at once" + note,
                                             p >= 98   ? "ok"
                                             : p >= 85 ? "warn"
                                                       : "bad");
        if (!keys.empty()) {
            string parts;
            bool missing = false;
            for (auto &[key, label] : keys) {
                bool ok = pressed.count(key);
                if (!ok)
                    missing = true;
                if (!parts.empty())
                    parts += ", ";
                parts += label + (ok ? " ✅" : " ❌ not pressed");
            }
            out["Hardware buttons"] = py::make_tuple(parts, missing ? "warn" : "ok");
        }
        return out;
    }
};
void bind_touch(py::module_ &m) {
    m.def("select_touch", [](O devices) {
        O best = none();
        double area = 0;
        for (auto d : devices) {
            double x = d["max_x"].cast<double>(), y = d["max_y"].cast<double>();
            if (x > 0 && y > 0 && (x + 1) * (y + 1) > area) {
                best = py::reinterpret_borrow<O>(d);
                area = (x + 1) * (y + 1);
            }
        }
        return best;
    });
    m.def("touch_reader", [](O a) {
        try {
            L args;
            args.append("-s");
            args.append(a.attr("serial"));
            args.append("shell");
            args.append("getevent");
            args.append("-l");
            O proc = a.attr("adb").attr("popen")(args);
            a.attr("proc") = proc;
            O read = proc.attr("stdout").attr("readline");
            while (!yes(a.attr("_stop"))) {
                O b = read();
                if (!yes(b))
                    break;
                a.attr("lines").attr("put")(b.attr("decode")("utf-8", "replace").attr("strip")());
            }
            if (yes(a.attr("_stop")))
                proc.attr("terminate")();
        } catch (py::error_already_set &e) {
            if (!e.matches(PyExc_Exception))
                throw;
            a.attr("lines").attr("put")("!ERR " + strval(e.value()));
        }
    });
    m.def("touch_cleanup",
          [](O a) { a.attr("adb").attr("shell")(a.attr("serial"), "pkill getevent", 8); });
    py::class_<Touch>(m, "Touch")
        .def(py::init<string, int, int, int, int, vector<pair<string, string>>>())
        .def("feed", &Touch::feed)
        .def("flush", &Touch::flush)
        .def("reset", &Touch::reset)
        .def("result", &Touch::result)
        .def("untouched",
             [](Touch &t) {
                 vector<pair<int, int>> cells;
                 for (int i = 0; i < t.cols; i++)
                     for (int j = 0; j < t.rows; j++)
                         if (!t.touched.count({i, j}))
                             cells.emplace_back(i, j);
                 return cells;
             })
        .def("poll", [](Touch &t, O q) {
            O empty = mod("queue").attr("Empty");
            for (int i = 0; i < 400; i++) {
                try {
                    t.feed(q.attr("get_nowait")().cast<string>());
                } catch (py::error_already_set &e) {
                    if (e.matches(empty))
                        break;
                    throw;
                }
            }
            return t.flush();
        });
}
