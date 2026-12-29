// Existing SQLite schema and image bytes are retained. Serialize access even
// while the SQLite binding releases the GIL during a query.
struct Lock {
    O lock;
    Lock(O l) : lock(l) { lock.attr("acquire")(); }
    ~Lock() { lock.attr("release")(); }
};
O bytes_of(O v) {
    if (!py::isinstance<S>(v))
        return mod("builtins").attr("bytes")(v);
    O b = v.attr("encode")();
    try {
        return mod("base64").attr("b64decode")(b, "validate"_a = true);
    } catch (py::error_already_set &e) {
        if (!e.matches(mod("binascii").attr("Error")))
            throw;
        return b;
    }
}
T info(O raw) {
    try {
        O im = mod("PIL.Image").attr("open")(mod("io").attr("BytesIO")(raw));
        T out = py::make_tuple(im.attr("format"), im.attr("width"), im.attr("height"));
        im.attr("close")();
        return out;
    } catch (py::error_already_set &e) {
        if (!e.matches(PyExc_Exception))
            throw;
        return py::make_tuple(none(), none(), none());
    }
}
string base_name(string n) { return mod("re").attr("sub")(R"( \(\d+\)$)", "", n).cast<string>(); }
string sha(O b) { return mod("hashlib").attr("sha1")(b).attr("hexdigest")().cast<string>(); }
struct Store {
    O db, lock, path, root;
    template <class... A> O sql(const char *q, A... a) {
        return db.attr("execute")(q, py::make_tuple(a...));
    }
    template <class F> void write(F f) {
        Lock l(lock);
        try {
            f();
            db.attr("commit")();
        } catch (...) {
            db.attr("rollback")();
            throw;
        }
    }
    Store(O p, O dir) : path(p), root(mod("pathlib").attr("Path")(dir)) {
        lock = mod("threading").attr("RLock")();
        db = mod("sqlite3").attr("connect")(path, "check_same_thread"_a = false);
        sql("PRAGMA journal_mode=DELETE");
        sql("PRAGMA synchronous=NORMAL");
        db.attr("executescript")(R"SQL(
 CREATE TABLE IF NOT EXISTS components(name TEXT PRIMARY KEY,data BLOB NOT NULL,
 filename TEXT,fmt TEXT,width INTEGER,height INTEGER,position INTEGER NOT NULL,added REAL);
 CREATE INDEX IF NOT EXISTS idx_components_position ON components(position);
 CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY,value TEXT);
 )SQL");
        if (sql("SELECT value FROM meta WHERE key='migrated_keep_all'").attr("fetchone")().is_none())
            migrate();
    }
    bool exists(string n) {
        Lock l(lock);
        return !sql("SELECT 1 FROM components WHERE name=?", n).attr("fetchone")().is_none();
    }
    string unique(string n) {
        Lock l(lock);
        if (!exists(n))
            return n;
        auto b = base_name(n);
        for (int i = 2;; i++) {
            string k = b + " (" + to_string(i) + ")";
            if (!exists(k))
                return k;
        }
    }
    void insert(string n, O b, O file, bool front) {
        T t = info(b);
        O pos = sql(front ? "SELECT COALESCE(MIN(position)-1,0) FROM components"
                          : "SELECT COALESCE(MAX(position)+1,0) FROM components")
                    .attr("fetchone")();
        sql("INSERT OR REPLACE INTO components(name,data,filename,fmt,width,height,position,added) "
            "VALUES(?,?,?,?,?,?,?,?)",
            n, b, file, t[0], t[1], t[2], pos[py::int_(0)], mod("time").attr("time")());
    }
    void migrate() {
        using Key = pair<string, string>;
        map<Key, int> have;
        map<Key, string> claimed;
        int count = 0;
        for (auto row : sql("SELECT name,data FROM components")) {
            T t = py::reinterpret_borrow<T>(row);
            have[{base_name(strval(t[0])), sha(t[1])}]++;
        }
        auto add = [&](string n, O b, string src) {
            Key k{base_name(n), sha(b)};
            if (have[k] > 0) {
                --have[k];
                claimed.emplace(k, "db");
                return;
            }
            if (claimed.count(k) && claimed[k] != src)
                return;
            insert(unique(n), b, none(), false);
            claimed[k] = src;
            count++;
        };
        write([&] {
            O dir = root.attr("joinpath")("components_store"), idx = dir.attr("joinpath")("index.json");
            if (yes(idx.attr("is_file")())) {
                O items = mod("json").attr("loads")(idx.attr("read_bytes")()).attr("get")("items", L());
                for (auto item : items) {
                    L t = py::reinterpret_borrow<L>(item);
                    if (t.size() != 2)
                        throw py::value_error("Invalid legacy component index");
                    O file = dir.attr("joinpath")(t[1]);
                    if (!yes(file.attr("resolve")().attr("is_relative_to")(dir.attr("resolve")())))
                        throw py::value_error("Invalid legacy image path");
                    if (yes(file.attr("is_file")()))
                        add(strval(t[0]), file.attr("read_bytes")(), "store");
                }
            }
            for (auto part : {"components_part1.py", "components_part2.py", "data.py", "data2.py"}) {
                O file = root.attr("joinpath")(part);
                if (!yes(file.attr("is_file")()))
                    continue;
                O f = file.attr("open")("r", "encoding"_a = "utf-8-sig");
                for (auto line : f) {
                    string s = S(line).attr("strip")().attr("rstrip")(",").cast<string>();
                    if (s.empty() || s[0] == '#' || s[0] == '}' || s.find("PART_") == 0)
                        continue;
                    O obj;
                    try {
                        obj = mod("ast").attr("literal_eval")("{" + s + "}");
                    } catch (py::error_already_set &e) {
                        if (e.matches(PyExc_SyntaxError) || e.matches(PyExc_ValueError))
                            continue;
                        throw;
                    }
                    if (!py::isinstance<D>(obj) || py::len(obj) != 1)
                        continue;
                    for (auto kv : obj.cast<D>())
                        if (py::isinstance<S>(kv.first))
                            add(strval(kv.first), bytes_of(py::reinterpret_borrow<O>(kv.second)), part);
                }
                f.attr("close")();
            }
            sql("INSERT OR REPLACE INTO meta(key,value) VALUES('migrated_keep_all',?)",
                to_string(count));
        });
    }
    O raw(string n) {
        Lock l(lock);
        O r = sql("SELECT data FROM components WHERE name=?", n).attr("fetchone")();
        if (r.is_none())
            throw py::key_error(n);
        return r[py::int_(0)];
    }
    string put(string n, O value, bool front, O file, bool replace) {
        O b = bytes_of(value);
        write([&] {
            if (!replace)
                n = unique(n);
            if (file.is_none()) {
                O row = sql("SELECT filename FROM components WHERE name=?", n).attr("fetchone")();
                if (!row.is_none())
                    file = row[py::int_(0)];
            }
            insert(n, b, file, front);
        });
        return n;
    }
    void remove(string n, bool strict = false) {
        write([&] {
            if (strict && !exists(n))
                throw py::key_error(n);
            sql("DELETE FROM components WHERE name=?", n);
        });
    }
    T export_all(O folder, O progress) {
        O os = mod("os"), pathfn = os.attr("path");
        os.attr("makedirs")(folder, "exist_ok"_a = true);
        L rows;
        {
            Lock l(lock);
            rows = sql("SELECT name,filename,fmt FROM components ORDER BY position").attr("fetchall")();
        }
        int written = 0, i = 0;
        L errors;
        set<string> used;
        map<string, string> ext = {{"JPEG", ".jpg"}, {"MPO", ".jpg"}, {"PNG", ".png"}, {"WEBP", ".webp"},
                                   {"BMP", ".bmp"},  {"GIF", ".gif"}, {"TIFF", ".tif"}};
        for (auto row : rows) {
            T t = py::reinterpret_borrow<T>(row);
            auto n = strval(t[0]);
            try {
                O b = raw(n), fmt = t[2];
                if (!yes(fmt))
                    fmt = info(b)[0];
                O base = t[0];
                if (yes(t[1]))
                    base = pathfn.attr("basename")(t[1]);
                string clean = mod("re")
                                   .attr("sub")(R"([<>:"/\\|?*\x00-\x1f])", "_", base)
                                   .attr("strip")(" .")
                                   .cast<string>();
                T parts = pathfn.attr("splitext")(clean.empty() ? "component" : clean);
                string stem = strval(parts[0]), suffix = strval(parts[1]);
                if (suffix.empty())
                    suffix = ext.count(strval(fmt)) ? ext.at(strval(fmt)) : ".img";
                for (int j = 1;; j++) {
                    O dest = pathfn.attr("join")(
                        folder, stem + (j == 1 ? string() : " (" + to_string(j) + ")") + suffix);
                    string key = strval(dest.attr("lower")());
                    if (used.count(key))
                        continue;
                    O f;
                    try {
                        f = mod("builtins").attr("open")(dest, "xb");
                    } catch (py::error_already_set &e) {
                        if (e.matches(PyExc_FileExistsError))
                            continue;
                        throw;
                    }
                    f.attr("write")(b);
                    f.attr("close")();
                    used.insert(key);
                    written++;
                    break;
                }
            } catch (py::error_already_set &e) {
                if (!e.matches(PyExc_Exception))
                    throw;
                errors.append(py::make_tuple(n, strval(e.value())));
            } catch (const std::exception &e) {
                errors.append(py::make_tuple(n, e.what()));
            }
            if (!progress.is_none())
                progress(++i, rows.size());
        }
        return py::make_tuple(written, errors);
    }
};
void bind_store(py::module_ &m) {
    m.def("_image_info", info);
    m.def("_base_name", base_name);
    m.def("_sha", sha);
    m.def("_to_bytes", bytes_of);
    py::class_<Store>(m, "NativeStore")
        .def(py::init<O, O>())
        .def_readonly("_db", &Store::db)
        .def_readonly("_path", &Store::path)
        .def("raw", &Store::raw, "name"_a)
        .def("unique_name", &Store::unique, "name"_a)
        .def("put", &Store::put, "name"_a, "value"_a, "front"_a = false, "filename"_a = none(),
             "replace"_a = false)
        .def(
            "rename",
            [](Store &s, string old, string n) {
                s.write([&] { s.sql("UPDATE components SET name=? WHERE name=?", n, old); });
            },
            "old"_a, "new"_a)
        .def(
            "remove", [](Store &s, string n) { s.remove(n); }, "name"_a)
        .def("__delitem__", [](Store &s, string n) { s.remove(n, true); })
        .def("__contains__", &Store::exists)
        .def("__getitem__",
             [](Store &s, string n) {
                 return mod("base64").attr("b64encode")(s.raw(n)).attr("decode")("ascii");
             })
        .def("__setitem__", [](Store &s, string n, O v) { s.put(n, v, false, none(), true); })
        .def("__iter__",
             [](Store &s) {
                 Lock l(s.lock);
                 L names;
                 for (auto r : s.sql("SELECT name FROM components ORDER BY position"))
                     names.append(r[py::int_(0)]);
                 return py::iter(names);
             })
        .def("__len__",
             [](Store &s) {
                 Lock l(s.lock);
                 return s.sql("SELECT COUNT(*) FROM components")
                     .attr("fetchone")()[py::int_(0)]
                     .cast<int>();
             })
        .def(
            "clear",
            [](Store &) { throw runtime_error("ComponentStore.clear() is disabled; use remove(name)"); })
        .def("export_all", &Store::export_all, "folder"_a, "progress"_a = none());
}
