// Native scan and verification. Codec calls retain Pillow's EXIF and decoder behavior.
// Native kernels execute with the GIL released. The only callbacks are UI progress and cancellation.
static int adaptive=0;
static double sine(double x){return std::sin(x);}
static double fused(double a,double b,double c){return std::fma(a,b,c);}
static thread_local PyObject* event_ptr=nullptr;
struct CurrentEvent{
    PyObject* prev=event_ptr;
    CurrentEvent(O const& e){event_ptr=e.ptr();}
    ~CurrentEvent(){event_ptr=prev;}
};
static bool stopped(const O& event){return event.attr("is_set")().cast<bool>();}
static int poll_event() noexcept{
    py::gil_scoped_acquire lock;
    try{return event_ptr && stopped(py::reinterpret_borrow<O>(event_ptr));}
    catch(...){return 1;}
}
struct Photo{
    int w=0,h=0;
    U original_w=0,original_h=0,bytes=0,hash=0;
    double ratio=1;
    vector<B> data;
};
static void pixels(Photo& photo,O img,int target){
    auto mode=img.attr("mode").cast<string>();
    if(mode=="P")img=img.attr("convert")(img.attr("info").contains("transparency")?"RGBA":"RGB");
    else if(mode!="RGB"&&mode!="L"&&mode!="LA"&&mode!="RGBA")img=img.attr("convert")("L");
    auto [w,h]=img.attr("size").cast<std::pair<int,int>>();
    int channels=int(py::len(img.attr("getbands")()));
    require(w>0&&h>0&&max(w,h)<=200000000&&channels>=1&&channels<=4,"Unsupported image dimensions");
    py::bytes raw=img.attr("tobytes")();
    auto src=reinterpret_cast<const B*>(PyBytes_AS_STRING(raw.ptr()));
    require(U(w)*h*channels==U(PyBytes_GET_SIZE(raw.ptr())),"Invalid image buffer");
    py::gil_scoped_release unlock;
    photo.w=w;photo.h=h;photo.ratio=double(w)/h;
    vector<B> gray(U(w)*h);
    photo.data.resize(target==32?1024:3*65536);
    require(!dup_gray(src,channels,gray.size(),gray.data()),"Luminance conversion failed");
    vector<B> scratch(U(target)*h);V raw_weights(max(w,h));vector<int> weights(max(w,h));
    require(!dup_resize(gray.data(),w,h,photo.data.data(),target,scratch.data(),raw_weights.data(),weights.data(),sine,adaptive),"Native resize failed");
    if(target==32)photo.hash=dup_hash(photo.data.data(),fused);
    else dup_signature(photo.data.data());
}
static Photo read_photo(O path,bool verify){
    Photo p;
    auto f=module("PIL.Image").attr("open")(path);
    O image;
    try{
        auto [w,h]=f.attr("size").cast<std::pair<U,U>>();p.original_w=w;p.original_h=h;
        int dim=verify?512:256;
        try{f.attr("draft")("RGB",py::make_tuple(dim,dim));}
        catch(py::error_already_set& err){
            if(!err.matches(PyExc_OSError)&&!err.matches(PyExc_ValueError)&&!err.matches(PyExc_NotImplementedError))throw;
        }
        image=module("PIL.ImageOps").attr("exif_transpose")(f);
    }catch(...){f.attr("close")();throw;}
    f.attr("close")();
    if(verify)p.bytes=fs::file_size(path.cast<fs::path>());
    pixels(p,image,verify?256:32);return p;
}
static bool try_read(O path,bool verify,Photo& p){
    try{p=read_photo(path,verify);return true;}
    catch(py::error_already_set& err){
        if(err.matches(PyExc_OSError)||err.matches(PyExc_ValueError)||err.matches(PyExc_SyntaxError)||
           err.matches(module("PIL.Image").attr("DecompressionBombError")))return false;
        throw;
    }catch(const fs::filesystem_error&){return false;}
}
static py::tuple signature(O path){
    auto p=read_photo(path,true);
    return py::make_tuple(p.ratio,py::bytes(reinterpret_cast<const char*>(p.data.data()),p.data.size()));
}
static O compare(py::tuple a,py::tuple b,bool report){
    auto plane=[](py::tuple x){
        require(x.size()==2&&PyBytes_Check(x[1].ptr())&&PyBytes_GET_SIZE(x[1].ptr())==3*65536,"Invalid signature");
        return reinterpret_cast<const B*>(PyBytes_AS_STRING(x[1].ptr()));
    };
    double metrics[4];int yes=dup_compare(plane(a),num(a[0]),plane(b),num(b[0]),metrics);
    if(report)return py::make_tuple(metrics[0],metrics[1],metrics[2],metrics[3]);
    return py::bool_(yes!=0);
}
static py::list candidates(py::dict hashes,O event){
    py::list result;
    if(hashes.empty()||stopped(event))return result;
    require(hashes.size()<250000000,"Too many photos");
    int n=int(hashes.size());
    vector<U> values;vector<O> names;
    for(auto row:hashes){names.push_back(py::reinterpret_borrow<O>(row.first));values.push_back(py::cast<U>(row.second));}
    vector<int> parent(n),links(8*n),heads(2048);
    CurrentEvent watching(event);
    {
        py::gil_scoped_release unlock;
        int rc=dup_candidates(values.data(),n,parent.data(),links.data(),heads.data(),poll_event);
        require(rc>=0,"Invalid candidate input");
        if(rc)parent.clear();
    }
    if(parent.empty())return result;
    vector<int> slot(n,-1);vector<py::list> groups;
    for(int i=0;i<n;i++){
        int& pos=slot.at(parent[i]);
        if(pos<0){pos=int(groups.size());groups.emplace_back();}
        groups[pos].append(names[i]);
    }
    for(auto& g:groups)if(g.size()>1)result.append(g);
    return result;
}
static py::list verify_group(py::iterable paths,O event){
    py::list results;vector<O> names;vector<Photo> images;
    for(auto entry:paths){
        if(stopped(event))return results;
        auto path=py::reinterpret_borrow<O>(entry);
        Photo p;
        if(try_read(path,true,p)){names.push_back(path);images.push_back(std::move(p));}
    }
    int n=int(names.size());if(n<2)return results;
    vector<const B*> planes;V ratios;vector<U> sizes,scores(n);
    vector<int> order(n),owners(n);
    for(auto& p:images){
        planes.push_back(p.data.data());ratios.push_back(p.ratio);
        sizes.insert(sizes.end(),{p.original_w,p.original_h,p.bytes});
    }
    CurrentEvent watching(event);int rc;
    {
        py::gil_scoped_release unlock;
        std::random_device rnd;U seed=(U(rnd())<<32)^rnd();
        rc=dup_verify(planes.data(),ratios.data(),sizes.data(),n,order.data(),owners.data(),seed?seed:1,poll_event,scores.data());
    }
    require(rc>=0,"Native verification failed");
    if(rc)return results;
    vector<py::list> members(n);
    for(int i:order){
        if(owners[i]!=i)members.at(owners[i]).append(py::make_tuple(names[i],py::make_tuple(scores[i],images[i].bytes)));
    }
    for(int i:order)if(members[i].size())
        results.append(py::dict("original"_a=names[i],"original_score"_a=py::make_tuple(scores[i],images[i].bytes),"duplicates"_a=members[i]));
    return results;
}
static py::tuple hash_one(O ui,O path){
    Photo photo;
    if(!stopped(ui.attr("cancel")) && try_read(path,false,photo))return py::make_tuple(path,photo.hash);
    return py::make_tuple(path,py::none());
}
static void scan(O ui){
    auto folder=ui.attr("selected_folder").cast<fs::path>();
    auto extensions=ui.attr("supported_extensions").cast<vector<string>>();
    auto event=ui.attr("cancel").cast<O>();auto send=ui.attr("msg_q").attr("put").cast<O>();
    vector<fs::path> files;
    {
        CurrentEvent watching(event);
        py::gil_scoped_release unlock;
        require(fs::is_directory(folder),"Folder no longer available");
        size_t tick=0;
        auto options=fs::directory_options::skip_permission_denied;
        for(fs::recursive_directory_iterator it(folder,options),end;it!=end;++it){
            const auto& entry=*it;
            if(!(tick++%128)&&poll_event())return;
            std::error_code ec;
            #ifdef _WIN32
            DWORD attrs=GetFileAttributesW(entry.path().c_str());
            if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT)){it.disable_recursion_pending();continue;}
#endif
            if(!entry.is_regular_file(ec)||ec||entry.is_symlink(ec)||ec)continue;
            string ext=entry.path().extension().u8string();
            for(auto& ch:ext)if(ch>='A'&&ch<='Z')ch=char(ch+32);
            if(std::find(extensions.begin(),extensions.end(),ext)!=extensions.end())files.push_back(entry.path());
        }
    }
    size_t n=files.size();
    if(!n){send(py::make_tuple("empty"));return;}
    send(py::make_tuple("progress",0,n,"Scanning image content"));
    vector<U> hashes(n);vector<B> valid(n);
    std::atomic<size_t> next{0};std::atomic<bool> failed{false};
    string reason;size_t done=0;
    auto worker=[&](){
        py::gil_scoped_acquire lock;
        try{
            while(!failed){
                auto i=next.fetch_add(1);
                if(i>=n||stopped(event))break;
                Photo p;
                if(try_read(py::cast(files[i].u8string()),false,p)){valid[i]=1;hashes[i]=p.hash;}
                ++done;
                if(done%5==0||done==n)send(py::make_tuple("progress",done,n,"Scanning image content"));
            }
        }catch(const std::exception& e){reason=e.what();failed=true;}
    };
    {
        py::gil_scoped_release unlock;
        vector<std::thread> threads;
        size_t count=min<size_t>(n,max(2u,min(6u,std::thread::hardware_concurrency())));
        threads.reserve(count);
        try{for(size_t i=0;i<count;++i)threads.emplace_back(worker);}
        catch(...){failed=true;for(auto& t:threads)t.join();throw;}
        for(auto& t:threads)t.join();
    }
    if(failed)throw std::runtime_error(reason);
    if(stopped(event))return;
    py::dict values;
    for(size_t i=0;i<n;++i)if(valid[i])values[py::str(files[i].u8string())]=hashes[i];
    auto clusters=candidates(values,event);py::list groups;
    size_t total=clusters.size(),i=0;
    if(total)send(py::make_tuple("progress",0,total,"Verifying matches"));
    for(auto group:clusters){
        if(stopped(event))return;
        groups.attr("extend")(verify_group(py::reinterpret_borrow<py::iterable>(group),event));
        ++i;if(i%3==0||i==total)send(py::make_tuple("progress",i,total,"Verifying matches"));
    }
    if(!stopped(event))send(py::make_tuple("groups",groups,n));
}
static void register_photos(py::module_& m){
    string probe;for(int x=0;x<17*80;++x)probe+=char((x*x+31*x)%251);
    auto sample=module("PIL.Image").attr("frombytes")("L",py::make_tuple(17,80),py::bytes(probe));
    auto target=py::make_tuple(32,32);
    adaptive=!sample.attr("resize")(target,1).attr("tobytes")().equal(
        sample.attr("resize")(py::make_tuple(32,80),1).attr("resize")(target,1).attr("tobytes")());
    m.def("scan",&scan);m.def("hash_one",&hash_one);
    m.def("phash64",[](O img){Photo p;pixels(p,img,32);return p.hash;});
    m.def("image_hash",[](O path){return read_photo(path,false).hash;});
    m.def("pixel_signature",&signature);
    m.def("signatures_match",[](py::tuple a,py::tuple b){return compare(a,b,false);});
    m.def("signature_metrics",[](py::tuple a,py::tuple b){return compare(a,b,true);});
    m.def("find_candidate_clusters",&candidates);m.def("verify_cluster",&verify_group);
}
