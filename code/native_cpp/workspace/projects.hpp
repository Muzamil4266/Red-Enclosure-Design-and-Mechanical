#include "project_json.hpp"
// Project persistence. Resolve the live setting, including changes made after startup.
O projects() { return mod("serialization_projects"); }
fs::path root() { return cast<fs::path>(projects().attr("PROJECTS_DIR")); }
O pathstr(const fs::path &p) { return S(cast(p)); }
bool linked(const fs::path &p) {
    if (fs::is_symlink(p))
        return true;
#ifdef _WIN32
    auto flags = GetFileAttributesW(p.c_str());
    if (flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_REPARSE_POINT))
        return true;
#endif
    return false;
}
fs::path folder(O name) {
    fs::path n = cast<fs::path>(name);
    std::string s = cast<std::string>(name);
    if (n.empty() || n.has_parent_path() || n.has_root_path() || n == "." || n == ".." ||
        s.find_first_of("/\\:") != s.npos || s.find('\0') != s.npos || s.back() == '.' ||
        s.back() == ' ')
        throw py::value_error("Invalid project folder");
    fs::path d = root() / n;
    if (linked(d) || linked(d / "circuit.json"))
        throw py::value_error("Linked project folder or file");
    return d;
}
O paths(O, O name) {
    auto d = folder(name);
    return make_tuple(pathstr(d), pathstr(d / "circuit.json"));
}
std::string safe_name(O, O name) {
    std::string result;
    if (!yes(name))
        return result;
    for (unsigned char ch : cast<std::string>(S(name))) {
        if (ch == ' ' && result.empty())
            continue;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '_' || ch == '-' || ch == ' ')
            result += ch;
    }
    while (!result.empty() && result.back() == ' ')
        result.pop_back();
    return result;
}
bool empty_state(O st) {
    if (!py::isinstance<D>(st))
        return true;
    for (auto kv : py::reinterpret_borrow<D>(st)) {
        auto v = kv.second;
        if ((py::isinstance<L>(v) || py::isinstance<D>(v)) && yes(v))
            return false;
    }
    return true;
}
O read_json(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open " + p.u8string());
    std::string data((std::istreambuf_iterator<char>(in)), {});
    if (in.bad())
        throw std::runtime_error("Project read failed");
    return ProjectReader(data).decode();
}
void write_json(const fs::path &p, O st, bool pretty = false) {
    auto text = ProjectWriter(pretty).encode(st);
    O os = mod("os"),
      pair = mod("tempfile")
                 .attr("mkstemp")(
                     "dir"_a = pathstr(p.parent_path().empty() ? fs::path(".") : p.parent_path()),
                     "prefix"_a = ".red-");
    O fd = at(pair, 0), tmp = at(pair, 1);
    try {
        O file = os.attr("fdopen")(fd, "wb");
        fd = none();
        try {
            if (cast<size_t>(file.attr("write")(py::bytes(text))) != text.size())
                throw std::runtime_error("Short write");
            file.attr("flush")();
            os.attr("fsync")(file.attr("fileno")());
        } catch (...) {
            file.attr("close")();
            throw;
        }
        file.attr("close")();
        os.attr("replace")(tmp, pathstr(p));
    } catch (...) {
        if (!fd.is_none())
            os.attr("close")(fd);
        std::error_code ec;
        fs::remove(cast<fs::path>(tmp), ec);
        throw;
    }
}
bool content(O a, O file) {
    O cache = attr(a, "_proj_content_cache");
    if (cache.is_none()) {
        cache = D();
        a.attr("_proj_content_cache") = cache;
    }
    try {
        O stat = mod("os").attr("stat")(file);
        O key = make_tuple(stat.attr("st_mtime_ns"), stat.attr("st_size")),
          hit = cache.attr("get")(file);
        if (yes(hit) && at(hit, 0).equal(key))
            return yes(at(hit, 1));
        O st = read_json(cast<fs::path>(file));
        if (!py::isinstance<D>(st))
            return true;
        bool result = !empty_state(st);
        cache[file] = make_tuple(key, result);
        return result;
    } catch (const std::exception &) {
        return true;
    }
}
double modified(const fs::path &p) {
    return num(mod("os").attr("stat")(pathstr(p)).attr("st_mtime"));
}
L list_projects(O a) {
    std::vector<std::pair<double, O>> items;
    L result;
    if (fs::is_directory(root()))
        for (auto &entry : fs::directory_iterator(root())) {
            auto d = entry.path(), p = d / "circuit.json";
            if (!linked(d) && fs::is_regular_file(p) && !linked(p) && fs::file_size(p) &&
                content(a, pathstr(p)))
                items.emplace_back(modified(p), pathstr(d.filename()));
        }
    std::stable_sort(items.begin(), items.end(),
                     [](auto &x, auto &y) { return x.first > y.first; });
    for (auto &v : items)
        result.append(D("modified"_a = v.first, "name"_a = v.second));
    return result;
}
void purge_empty_projects(O a) {
    if (!fs::is_directory(root()))
        return;
    for (auto &entry : fs::directory_iterator(root()))
        try {
            auto d = entry.path(), p = d / "circuit.json";
            if (!entry.is_directory() || linked(d) || linked(p) || !fs::is_regular_file(p))
                continue;
            if (std::distance(fs::directory_iterator(d), fs::directory_iterator()) != 1)
                continue;
            if (!fs::file_size(p) || !content(a, pathstr(p))) {
                fs::remove(p);
                fs::remove(d);
            }
        } catch (const std::exception &) {
        }
}
void recycle(const fs::path &d) { projects().attr("send2trash")(pathstr(fs::absolute(d))); }
void enforce(O, O keep) {
    if (!fs::is_directory(root()))
        return;
    auto limit = cast<uintmax_t>(projects().attr("MAX_PROJECTS_BYTES"));
    using Item = std::tuple<double, fs::path, uintmax_t>;
    std::vector<Item> entries;
    uintmax_t total = 0;
    for (auto &e : fs::directory_iterator(root())) {
        auto d = e.path(), p = d / "circuit.json";
        if (linked(d) || !e.is_directory() || linked(p) || !fs::is_regular_file(p))
            continue;
        uintmax_t size = 0;
        for (auto it = fs::recursive_directory_iterator(d);
             it != fs::recursive_directory_iterator(); ++it) {
            if (linked(it->path())) {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file())
                size += it->file_size();
        }
        entries.emplace_back(modified(p), d, size);
        total += size;
    }
    if (total <= limit)
        return;
    std::sort(entries.begin(), entries.end());
    for (auto &[stamp, d, size] : entries) {
        if (total <= limit)
            break;
        if (!keep.is_none() && pathstr(d.filename()).equal(keep))
            continue;
        try {
            recycle(d);
            total -= size;
        } catch (const std::exception &) {
            break;
        }
    }
}
std::string next_name(O) {
    auto base = root();
    for (unsigned n = 1;; n++) {
        std::ostringstream digits;
        digits << std::setfill('0') << std::setw(3) << n;
        std::string name = "Enclosure " + digits.str();
        if (!fs::exists(base / name) && !fs::exists(base / ("Circuit " + digits.str())))
            return name;
    }
}
bool window(O a) {
    O w = attr(a, "_proj_win");
    return yes(w) && yes(w.attr("winfo_exists")());
}
void title(O a, O name) {
    S t = projects().attr("APP_TITLE");
    a.attr("title")(yes(name) ? t + S(" - ") + S(name) : t);
}
void save_as(O a, O st, O name) {
    std::string base = safe_name(a, name);
    if (base.empty()) {
        projects()
            .attr("messagebox")
            .attr("showerror")("Error", "Please enter a valid project name.");
        return;
    }
    O old = attr(a, "current_project"), safe = S(base);
    for (int i = 1; fs::exists(folder(safe)) && !safe.equal(old); ++i)
        safe = S(base + " (" + std::to_string(i) + ")");
    auto d = folder(safe);
    fs::create_directories(d);
    write_json(d / "circuit.json", st, true);
    if (yes(attr(a, "_auto_project")) && yes(old) && !old.equal(safe)) {
        try {
            auto draft = folder(old);
            if (fs::is_regular_file(draft / "circuit.json") && !fs::equivalent(draft, d))
                recycle(draft);
        } catch (const std::exception &) {
            py::print("Previous draft retained.");
        }
    }
    a.attr("_auto_project") = false;
    a.attr("_dirty") = false;
    a.attr("current_project") = safe;
    title(a, safe);
    a.attr("_enforce_projects_limit")(safe);
    a.attr("_saved_notice")(safe);
    if (window(a))
        a.attr("_refresh_projects_window")();
}
bool autosave_project(O a) {
    O st = a.attr("get_state")();
    if (empty_state(st)) {
        a.attr("_dirty") = false;
        return false;
    }
    O safe = attr(a, "current_project");
    bool fresh = !yes(safe);
    if (fresh)
        safe = S(next_name(a));
    auto d = folder(safe);
    fs::create_directories(d);
    write_json(d / "circuit.json", st);
    if (fresh) {
        a.attr("current_project") = safe;
        a.attr("_auto_project") = true;
        title(a, safe);
    }
    a.attr("_dirty") = false;
    a.attr("_enforce_projects_limit")(safe);
    if (window(a))
        a.attr("_refresh_projects_window")();
    return true;
}
void flush_before(O a) {
    optional(a, "flush_autosave");
    if (yes(attr(a, "_dirty")))
        throw std::runtime_error("Autosave failed. Current workspace retained.");
}
void new_project(O a) {
    flush_before(a);
    a.attr("set_state")(D());
    reset_history(a);
    a.attr("_dirty") = false;
    a.attr("_auto_project") = false;
    a.attr("current_project") = none();
    title(a, none());
    a.attr("center_view")();
}
void load(O a, O name, fs::path p) {
    flush_before(a);
    O st = read_json(p);
    if (!py::isinstance<D>(st))
        throw py::value_error("Invalid project JSON");
    for (auto key :
         {"components", "wires", "boxes", "circles", "stars", "springs", "cables", "texts"})
        if (st.contains(key) && !py::isinstance<L>(st[key]))
            throw py::value_error("Invalid project collection");
    double z = val(st, "zoom");
    if (!std::isfinite(z) || z <= 0)
        throw py::value_error("Invalid zoom");
    O previous = a.attr("get_state")(), prevdir = attr(a, "_state_dir");
    a.attr("_state_dir") = pathstr(p.parent_path());
    try {
        a.attr("set_state")(st);
    } catch (...) {
        a.attr("_state_dir") = prevdir;
        a.attr("set_state")(previous);
        throw;
    }
    a.attr("_state_dir") = prevdir;
    reset_history(a);
    a.attr("_dirty") = false;
    a.attr("_auto_project") = false;
    a.attr("current_project") = name;
    title(a, name);
    optional(a, "schedule_aa_all");
    if (name.is_none()) {
        optional(a, "_schedule_autosave");
        a.attr("toast")("📂 Circuit file loaded!");
    } else if (window(a))
        a.attr("_proj_win").attr("destroy")();
}
void open_project(O a, O safe) {
    try {
        load(a, safe, folder(safe) / "circuit.json");
    } catch (const std::exception &e) {
        projects()
            .attr("messagebox")
            .attr("showerror")("Error", std::string("Open failed: ") + e.what());
    }
}
void delete_projects(O a, O names) {
    L items(names), failed;
    if (!len(items) || !yes(a.attr("_confirm_project_delete")(items)))
        return;
    for (auto h : items) {
        O name = obj(h);
        try {
            recycle(folder(name));
        } catch (const std::exception &e) {
            failed.append(S(name) + S(": ") + S(e.what()));
            continue;
        }
        if (hasattr(a, "_proj_vars"))
            a.attr("_proj_vars").attr("pop")(name, none());
        if (name.equal(attr(a, "current_project"))) {
            cancel(a, "_autosave_job");
            a.attr("_dirty") = false;
            a.attr("current_project") = none();
            a.attr("_auto_project") = false;
            title(a, none());
        }
    }
    a.attr("_refresh_projects_window")();
    if (len(failed))
        a.attr("_delete_error")(failed);
}
void save_project(O a) {
    try {
        O st = a.attr("get_state")();
        if (empty_state(st)) {
            if (hasattr(a, "toast"))
                a.attr("toast")("Workspace is empty - nothing to save");
            return;
        }
        O name = a.attr("_ask_project_name")();
        if (yes(name))
            save_as(a, st, name);
    } catch (const std::exception &e) {
        projects().attr("messagebox").attr("showerror")("Save Error", e.what());
    }
}
void clear_workspace(O a) {
    if (empty_state(a.attr("get_state")())) {
        if (hasattr(a, "toast"))
            a.attr("toast")("Workspace is already empty");
        return;
    }
    if (!yes(a.attr("_confirm_clear")()))
        return;
    a.attr("new_project")();
    if (hasattr(a, "toast"))
        a.attr("toast")("🧹 Workspace cleared");
}
void save_circuit(O a) {
    O p = a.attr("_choose_export")();
    if (!yes(p))
        return;
    try {
        write_json(cast<fs::path>(p), a.attr("get_state")());
        a.attr("toast")("💾 Circuit file saved successfully!");
    } catch (const std::exception &e) {
        py::print("Save error:", e.what());
    }
}
void load_circuit(O a) {
    O p = a.attr("_choose_import")();
    if (!yes(p))
        return;
    try {
        load(a, none(), cast<fs::path>(p));
    } catch (const std::exception &e) {
        py::print("Load error:", e.what());
    }
}
O format_time_12h(O ts) {
    O t = mod("time").attr("localtime")(ts);
    int h = cast<int>(t.attr("tm_hour"));
    return S("{}-{:02d}-{:02d}  {}:{:02d} {}")
        .attr("format")(t.attr("tm_year"), t.attr("tm_mon"), t.attr("tm_mday"),
                        h % 12 ? h % 12 : 12, t.attr("tm_min"), h < 12 ? "AM" : "PM");
}
