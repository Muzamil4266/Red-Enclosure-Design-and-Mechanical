// Project JSON, UTF-8. Use CPython's C string primitives for exact Unicode escaping.
// The encoder walks state directly and emits ASCII without building a second object tree.
class ProjectWriter {
    O quote = mod("_json").attr("encode_basestring_ascii");
    bool pretty;
    std::string text;
    void indent(int depth) {
        if (pretty) {
            text += '\n';
            text.append(2 * depth, ' ');
        }
    }
    void emit(py::handle v, int depth) {
        if (depth > 256)
            throw py::value_error("Project nested too deeply or circular");
        if (v.is_none()) {
            text += "null";
            return;
        }
        if (PyBool_Check(v.ptr())) {
            text += yes(v) ? "true" : "false";
            return;
        }
        if (PyUnicode_Check(v.ptr())) {
            text += cast<std::string>(quote(v));
            return;
        }
        if (PyLong_Check(v.ptr())) {
            text += cast<std::string>(S(int_(obj(v))));
            return;
        }
        if (PyFloat_Check(v.ptr())) {
            double x = num(v);
            if (!std::isfinite(x))
                throw py::value_error("Non-finite project number");
            text += cast<std::string>(py::repr(py::float_(x)));
            return;
        }
        bool dict = PyDict_Check(v.ptr());
        if (!dict && !PyList_Check(v.ptr()) && !PyTuple_Check(v.ptr()))
            throw py::type_error("Unsupported project value");
        text += dict ? '{' : '[';
        bool first = true;
        auto next = [&] {
            if (!first)
                text += ',';
            indent(depth + 1);
            first = false;
        };
        if (dict) {
            for (auto kv : py::reinterpret_borrow<D>(v)) {
                next();
                if (PyUnicode_Check(kv.first.ptr()))
                    emit(kv.first, depth + 1);
                else if (PyLong_Check(kv.first.ptr()))
                    emit(S(kv.first), depth + 1);
                else
                    throw py::type_error("Invalid project key");
                text += pretty ? ": " : ":";
                emit(kv.second, depth + 1);
            }
        } else
            for (auto elem : v) {
                next();
                emit(elem, depth + 1);
            }
        if (!first)
            indent(depth);
        text += dict ? '}' : ']';
    }

  public:
    explicit ProjectWriter(bool spaced) : pretty(spaced) {}
    std::string encode(O state) {
        emit(state, 0);
        return std::move(text);
    }
};
class ProjectReader {
    O scan = mod("_json").attr("scanstring");
    O source;
    Py_ssize_t pos = 0, end;
    [[noreturn]] void bad() const {
        throw py::value_error("Invalid project JSON at character " + std::to_string(pos));
    }
    int peek() const { return pos >= end ? -1 : int(PyUnicode_READ_CHAR(source.ptr(), pos)); }
    bool match(int ch) {
        if (peek() != ch)
            return false;
        ++pos;
        return true;
    }
    void spaces() {
        while (match(' ') || match('\t') || match('\r') || match('\n')) {
        }
    }
    O string() {
        if (!match('"'))
            bad();
        O pair = scan(source, pos, true);
        pos = cast<Py_ssize_t>(at(pair, 1));
        return at(pair, 0);
    }
    bool digit() const { return peek() >= '0' && peek() <= '9'; }
    void digits() {
        if (!digit())
            bad();
        while (digit())
            ++pos;
    }
    O number() {
        Py_ssize_t begin = pos;
        match('-');
        if (!match('0'))
            digits();
        bool floating = match('.');
        if (floating)
            digits();
        if (match('E') || match('e')) {
            floating = true;
            if (!match('-'))
                match('+');
            digits();
        }
        O token = source[py::slice(begin, pos, 1)];
        if (!floating)
            return int_(token);
        py::float_ f(token);
        if (!std::isfinite(num(f)))
            bad();
        return f;
    }
    O value(int depth) {
        if (depth > 256)
            bad();
        spaces();
        if (match('{')) {
            D dict;
            spaces();
            if (match('}'))
                return dict;
            do {
                spaces();
                O key = string();
                spaces();
                if (!match(':'))
                    bad();
                dict[key] = value(depth + 1);
                spaces();
            } while (match(','));
            if (!match('}'))
                bad();
            return dict;
        }
        if (match('[')) {
            L list;
            spaces();
            if (match(']'))
                return list;
            do {
                list.append(value(depth + 1));
                spaces();
            } while (match(','));
            if (!match(']'))
                bad();
            return list;
        }
        if (peek() == '"')
            return string();
        if (digit() || peek() == '-')
            return number();
        for (auto word : {"true", "false", "null"}) {
            if (peek() != word[0])
                continue;
            for (auto p = word; *p; ++p)
                if (!match(*p))
                    bad();
            if (word[0] == 'n')
                return none();
            return py::bool_(word[0] == 't');
        }
        bad();
    }

  public:
    explicit ProjectReader(const std::string &bytes) : source(S(bytes)), end(len(source)) {}
    O decode() {
        match(0xfeff);
        O v = value(0);
        spaces();
        if (pos != end)
            bad();
        return v;
    }
};
