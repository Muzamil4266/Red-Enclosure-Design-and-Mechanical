// Keep the application's BLAKE2b formats. Only files sharing a size are hashed.
using Size = unsigned long long;
constexpr Size piece = 65536, full_limit = 8 * piece, block_size = 1048576;
bool cancelled(O stop) { return !stop.is_none() && yes(stop.attr("is_set")()); }
bool plain(const fs::path &p) {
    std::error_code ec;
    if (fs::is_symlink(p, ec) || ec)
        return false;
#ifdef _WIN32
    auto flags = GetFileAttributesW(p.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
#endif
    return true;
}
O digest_pdf(O path, Size size, bool sample, O stop) {
    O hash = mod("hashlib").attr("blake2b")("digest_size"_a = (sample ? 16 : 20));
    fs::path p = cast<fs::path>(path);
    std::ifstream file;
    {
        py::gil_scoped_release release;
        file.open(p, std::ios::binary);
    }
    if (!file)
        throw std::runtime_error("Cannot read PDF");
    if (sample)
        hash.attr("update")(I(size).attr("to_bytes")(8, "little"));
    bool sparse = sample && size > full_limit;
    std::vector<char> bytes(sparse ? piece : block_size);
    for (int j = 0; !sparse || j < 8; ++j) {
        if (cancelled(stop))
            return none();
        std::streamsize count;
        {
            py::gil_scoped_release release;
            if (sparse)
                file.seekg(std::min(Size(j * ((size - piece) / 7.)), size - piece));
            file.read(bytes.data(), bytes.size());
            count = file.gcount();
        }
        if (file.bad() || (sparse && count != piece) || (!file.eof() && file.fail()))
            throw std::runtime_error("PDF changed while reading");
        if (count)
            hash.attr("update")(py::bytes(bytes.data(), count));
        if (!sparse && file.eof())
            break;
    }
    return hash.attr("hexdigest")();
}
O sampled_hash(O p, Size size) { return digest_pdf(p, size, true, none()); }
O full_hash(O p, O stop) { return digest_pdf(p, 0, false, stop); }
O keeper_key(O path, long long size, double mtime) { return make_tuple(-mtime, -size, len(path), path); }
O recycle_file(O p) { return mod("_red_workers").attr("recycle_file")(p); }
O pdf_job(O task) {
    O stop = at(task, 3);
    if (cancelled(stop))
        return none();
    try {
        return digest_pdf(at(task, 0), cast<Size>(at(task, 1)), yes(at(task, 2)), stop);
    } catch (const std::exception &) {
        return none();
    }
}
struct PDF {
    O path;
    Size size;
    double time;
};
using Bucket = std::vector<size_t>;
void pdf_scan(O a, bool exact) {
    O send = a.attr("msg_q").attr("put"), stop = a.attr("cancel");
    if (cancelled(stop))
        return;
    send(make_tuple("progress", 0, 1, "Step 1/3: listing PDFs and checking sizes"));
    std::vector<PDF> files;
    std::map<Size, Bucket> sizes;
    D meta, stamps;
    int total = 0, bad = 0;
    O stat = mod("os").attr("stat");
    std::vector<fs::path> stack{cast<fs::path>(a.attr("selected_folder"))};
    while (!stack.empty()) {
        auto base = stack.back();
        stack.pop_back();
        std::error_code ec;
        fs::directory_iterator it(base, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (cancelled(stop))
                return;
            auto p = it->path();
            try {
                if (!plain(p))
                    continue;
                if (it->is_directory()) {
                    stack.push_back(p);
                    continue;
                }
                if (!it->is_regular_file())
                    continue;
                O path = S(cast(p));
                if (!yes(path.attr("lower")().attr("endswith")(".pdf")))
                    continue;
                O st = stat(path);
                Size size = cast<Size>(st.attr("st_size"));
                ++total;
                if (!size)
                    continue;
                double time = n(st.attr("st_mtime"));
                meta[path] = make_tuple(size, time);
                stamps[path] = make_tuple(st.attr("st_size"), st.attr("st_mtime_ns"), st.attr("st_dev"),
                                          st.attr("st_ino"));
                sizes[size].push_back(files.size());
                files.push_back({path, size, time});
            } catch (const std::exception &) {
                ++bad;
            }
        }
        if (ec)
            ++bad;
    }
    if (!total) {
        send(make_tuple("empty"));
        return;
    }
    Bucket work;
    for (auto &pair : sizes)
        if (pair.second.size() > 1)
            work.insert(work.end(), pair.second.begin(), pair.second.end());
    size_t candidates = work.size();
    std::vector<Bucket> matches;
    for (int stage = 0; stage < 2 && !work.empty(); ++stage) {
        const char *label = stage ? "Step 3/3: full hash (exact)" : "Step 2/3: sampled hash";
        send(make_tuple("progress", 0, work.size(), label));
        std::map<std::pair<Size, Str>, Bucket> hashes;
        O pool = mod("concurrent.futures").attr("ThreadPoolExecutor")("max_workers"_a = 2);
        try {
            O fn = mod("_red_editor").attr("pdf_job");
            for (size_t start = 0; start < work.size() && !cancelled(stop); start += 32) {
                L tasks;
                for (size_t j = start; j < std::min(start + 32, work.size()); ++j) {
                    auto &f = files[work[j]];
                    tasks.append(make_tuple(f.path, f.size, stage == 0, stop));
                }
                size_t j = start;
                for (auto digest : pool.attr("map")(fn, tasks)) {
                    if (cancelled(stop))
                        break;
                    size_t id = work[j++];
                    if (digest.is_none())
                        ++bad;
                    else
                        hashes[{files[id].size, cast<Str>(digest)}].push_back(id);
                    if (stage || j % 10 == 0 || j == work.size())
                        send(make_tuple("progress", j, work.size(), label));
                }
            }
        } catch (...) {
            pool.attr("shutdown")();
            throw;
        }
        pool.attr("shutdown")();
        if (cancelled(stop))
            return;
        work.clear();
        for (auto &pair : hashes) {
            auto &ids = pair.second;
            if (ids.size() < 2)
                continue;
            if (!stage && exact && pair.first.first > full_limit)
                work.insert(work.end(), ids.begin(), ids.end());
            else
                matches.push_back(std::move(ids));
        }
    }
    auto savings = [&](const Bucket &b) { return files[b.front()].size * (b.size() - 1); };
    std::stable_sort(matches.begin(), matches.end(),
                     [&](auto &l, auto &r) { return savings(l) > savings(r); });
    L groups;
    for (auto &ids : matches) {
        std::sort(ids.begin(), ids.end(), [&](auto l, auto r) {
            auto &x = files[l];
            auto &y = files[r];
            if (x.time != y.time)
                return x.time > y.time;
            if (len(x.path) != len(y.path))
                return len(x.path) < len(y.path);
            return x.path < y.path;
        });
        L dup;
        for (size_t j = 1; j < ids.size(); j++)
            dup.append(files[ids[j]].path);
        groups.append(D("original"_a = files[ids.front()].path, "duplicates"_a = dup));
    }
    a.attr("_pdf_stamps") = stamps;
    send(make_tuple("groups", groups, meta, total, candidates, bad));
}
void scan_worker(O a, bool exact) {
    try {
        pdf_scan(a, exact);
    } catch (const std::exception &e) {
        a.attr("msg_q").attr("put")(make_tuple("error", e.what()));
    }
}
bool same_pdf(O x, O y, O stop) {
    auto px = cast<fs::path>(x), pyth = cast<fs::path>(y);
    if (!plain(px) || !plain(pyth) || !fs::is_regular_file(px) || !fs::is_regular_file(pyth) ||
        fs::equivalent(px, pyth))
        return false;
    std::ifstream l(px, std::ios::binary), r(pyth, std::ios::binary);
    if (!l || !r)
        return false;
    std::vector<char> u(block_size), w(block_size);
    Size checked = 0;
    while (!cancelled(stop)) {
        py::gil_scoped_release release;
        l.read(u.data(), u.size());
        r.read(w.data(), w.size());
        auto count = l.gcount();
        if (l.bad() || r.bad() || count != r.gcount() ||
            !std::equal(u.begin(), u.begin() + count, w.begin()))
            return false;
        checked += count;
        if (l.eof() || r.eof())
            return checked > 0 && l.eof() && r.eof();
        if (!l || !r)
            return false;
    }
    return false;
}
void delete_worker(O a, O requested) {
    O send = a.attr("msg_q").attr("put"), stop = a.attr("cancel"),
      stamps = getattr(a, "_pdf_stamps", D());
    D allowed;
    L ok, bad;
    size_t done = 0;
    for (auto g : a.attr("groups"))
        for (auto p : g["duplicates"])
            allowed[p] = obj(g["original"]);
    auto unchanged = [&](O p) {
        O st = mod("os").attr("stat")(p);
        O now =
            make_tuple(st.attr("st_size"), st.attr("st_mtime_ns"), st.attr("st_dev"), st.attr("st_ino"));
        return stamps.contains(p) && now.equal(stamps[p]);
    };
    for (auto h : requested) {
        if (cancelled(stop))
            break;
        O p = obj(h), keep = allowed.attr("get")(p);
        try {
            if (keep.is_none() || !unchanged(keep) || !unchanged(p) || !same_pdf(keep, p, stop) ||
                !unchanged(keep) || !unchanged(p))
                throw std::runtime_error("File changed or contents differ. Rescan in Exact mode.");
            if (cancelled(stop))
                break;
            O result = recycle_file(p);
            if (yes(at(result, 0)))
                ok.append(p);
            else
                bad.append(make_tuple(p, at(result, 1)));
        } catch (const std::exception &e) {
            bad.append(make_tuple(p, e.what()));
        }
        send(make_tuple("progress", ++done, len(requested), "Moving to Recycle Bin"));
    }
    send(make_tuple("del_done", ok, bad));
}
void removed_paths(O a, O ok) {
    py::set moved(ok);
    L remaining;
    for (auto h : a.attr("groups")) {
        O g = obj(h);
        L left;
        for (auto p : g["duplicates"])
            if (!moved.contains(p))
                left.append(p);
        if (len(left)) {
            g["duplicates"] = left;
            remaining.append(g);
        }
    }
    a.attr("groups") = remaining;
    for (auto p : moved)
        a.attr("checked").attr("pop")(p, none());
}
