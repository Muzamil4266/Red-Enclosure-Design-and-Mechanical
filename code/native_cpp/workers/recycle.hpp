// The UI supplies confirmed paths only. No permanent delete implementation exists.
using Result=std::pair<bool,string>;
#ifdef _WIN32
template<class T> struct InterfaceRef{
    T* p=nullptr;
    ~InterfaceRef(){if(p)p->Release();}
};
struct Apartment{
    HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
};
#endif
static Result recycle(const fs::path& path){
    std::error_code ec;
    auto p=fs::absolute(path,ec);
    if(ec||!fs::is_regular_file(p,ec)||ec||fs::is_symlink(p,ec)||ec)
        return {false,"File missing or unsupported"};
#ifdef _WIN32
    auto attributes=GetFileAttributesW(p.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES || (attributes&FILE_ATTRIBUTE_REPARSE_POINT) ||
       GetDriveTypeW(p.root_path().c_str())!=DRIVE_FIXED)
        return {false,"Recycle Bin not verified for this location"};
    Apartment apartment;
    if(FAILED(apartment.result))return {false,"Cannot initialize Windows Shell"};
    InterfaceRef<IFileOperation> op; InterfaceRef<IShellItem> item;
    HRESULT hr=CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&op.p));
    // FOFX_RECYCLEONDELETE (Windows 8+) and explicit undo support. Allow system prompts.
    if(SUCCEEDED(hr))hr=op.p->SetOperationFlags(0x00080000u|FOF_ALLOWUNDO|FOF_SILENT);
    if(SUCCEEDED(hr))hr=SHCreateItemFromParsingName(p.c_str(),nullptr,IID_PPV_ARGS(&item.p));
    if(SUCCEEDED(hr))hr=op.p->DeleteItem(item.p,nullptr);
    if(SUCCEEDED(hr))hr=op.p->PerformOperations();
    BOOL aborted=TRUE;
    if(SUCCEEDED(hr))hr=op.p->GetAnyOperationsAborted(&aborted);
    if(FAILED(hr))return {false,"Windows Shell error "+std::to_string(hr)};
    if(aborted)return {false,"Windows cancelled the operation"};
    if(!fs::exists(p,ec)&&!ec)return {true,""};
    return {false,"The file is still present"};
#else
    return {false,"Windows Recycle Bin required"};
#endif
}
static bool unchanged(const fs::path& p,Point score){
    std::error_code ec;
    if(!fs::is_regular_file(p,ec)||ec||fs::is_symlink(p,ec)||ec)return false;
    auto size=fs::file_size(p,ec);return !ec && double(size)==score.second;
}
static void recycle_selected(O ui,py::list requested){
    O send=ui.attr("msg_q").attr("put"),cancel=ui.attr("cancel");
    py::list ok,bad;
    struct Pair{fs::path keep;Point primary,secondary;};
    std::map<fs::path,Pair> allowed;
    for(auto g:ui.attr("duplicate_groups")){
        auto row=py::reinterpret_borrow<py::dict>(g);
        auto keep=row["original"].cast<fs::path>();
        for(auto e:row["duplicates"]){
            auto pair=py::reinterpret_borrow<py::tuple>(e);
            allowed.emplace(pair[0].cast<fs::path>(),Pair{keep,row["original_score"].cast<Point>(),pair[1].cast<Point>()});
        }
    }
    size_t done=0;
    for(auto obj:requested){
        if(stopped(cancel))return;
        auto path=py::cast<fs::path>(obj);
        Result result{false,"File or original changed. Rescan before recycling."};
        auto iter=allowed.find(path);
        if(iter!=allowed.end()){
            auto& pair=iter->second;
            std::error_code ec;
            if(unchanged(path,pair.secondary)&&unchanged(pair.keep,pair.primary)&&
               !fs::equivalent(path,pair.keep,ec)&&!ec){
                Photo a,b;
                if(try_read(py::cast(pair.keep),true,a)&&try_read(py::cast(path),true,b)){
                    double metrics[4];
                    if(dup_compare(a.data.data(),a.ratio,b.data.data(),b.ratio,metrics)&&!stopped(cancel)){
                        py::gil_scoped_release unlock;
                        result=recycle(path);
                    }
                }
            }
        }
        if(result.first)ok.append(obj);else bad.append(py::make_tuple(obj,result.second));
        send(py::make_tuple("progress",++done,requested.size(),"Moving to Recycle Bin"));
    }
    send(py::make_tuple("del_done",ok,bad));
}
static void register_recycle(py::module_& m){
    m.def("recycle_selected",&recycle_selected);
    m.def("recycle_file",&recycle,py::call_guard<py::gil_scoped_release>());
}
