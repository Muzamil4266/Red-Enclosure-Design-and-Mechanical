// Tk objects are only accessed by GUI-thread callers.
static V coords(O app,O id){return app.attr("canvas").attr("coords")(id).cast<V>();}
static double width(O app,O id,double fallback){return num(app.attr("stroke_w").attr("get")(id,fallback));}
static bool tagged(O app,O id,const char* tag){
    return py::bool_(id).cast<bool>() && app.attr("canvas").attr("gettags")(id).contains(py::str(tag));
}
static int mode(O app,O id){
    O tags=app.attr("canvas").attr("gettags")(id);
    if(tags.contains("spring_shape"))return 2;
    return tags.contains("box_shape")||tags.contains("circle_shape")||tags.contains("star_shape");
}
static py::list strokes(O app){
    py::list ids;
    for(auto tag:{"wire","box_shape","circle_shape","star_shape","spring_shape","cable_shape"})
        ids.attr("extend")(app.attr("canvas").attr("find_withtag")(tag));
    return ids;
}
static Points points(const V& data){
    Points p;p.reserve(data.size()/2);
    for(size_t i=1;i<data.size();i+=2)p.emplace_back(data[i-1],data[i]);
    return p;
}
static Points stroke(O app,O id){
    auto c=coords(app,id);int n=int(c.size()/2);
    if(!n)return {};
    require(n<=10000000,"Stroke too large");
    int kind=mode(app,id);
    int cap=(!kind && n>=3)?3+(n-2)*(n<300?8:3):n+1;
    V out(2*cap);
    int used=red_path(c.data(),n,kind,out.data(),cap,nullptr);
    require(used>=0 && used<=cap,"Stroke expansion failed");
    out.resize(used*2);return points(out);
}
static bool hit(O app,O id,double x,double y,double radius){
    auto c=coords(app,id);if(c.size()<4)return false;
    double q[]={x,y,radius+width(app,id,2)/2};
    int r=red_path(c.data(),int(c.size()/2),mode(app,id),nullptr,0,q);
    require(r>=0,"Stroke hit test failed");return r==1;
}
static V shape(O app,string kind,double x,double y,double xx,double yy,O size){
    double dx=xx-x,dy=yy-y,r=0,t=0;
    int n=0,turns=0;
    double args[7]={};
    if(kind=="spring"){
        turns=integer(app.attr("SPRING_HALF_TURNS"));
        auto count=1LL*turns*integer(app.attr("SPRING_STEPS"))+1;
        require(count>=2&&count<=1000000,"Invalid spring settings");n=int(count);
        double L=std::hypot(dx,dy);
        if(L<1){dx=0;dy=1;L=1;}
        r=(size.is_none()?max(12.,L*.35):num(size))/2;
        args[0]=x;args[1]=y;args[2]=dx/L;args[3]=dy/L;
        args[4]=r;args[5]=r*num(app.attr("SPRING_TILT"));args[6]=L;
    }else{
        n=integer(size);if(n<=0)return {};
        require(n<=1000000,"Too many shape points");
        args[0]=(x+xx)/2;args[1]=(y+yy)/2;
        args[2]=std::abs(dx)/2;args[3]=std::abs(dy)/2;
        if(kind=="star"){n*=2;args[2]=args[3]=min(args[2],args[3]);}
    }
    V basis(n*2),out(n*2);
    for(int i=0;i<n;++i){
        double scale=1.;
        if(kind=="spring")t=turns*pi*i/(n-1);
        else if(kind=="star"){t=i*pi/(n/2)-pi/2;scale=(i%2)?.4:1;}
        else t=i*2.*pi/n;
        basis[i*2]=scale*std::cos(t);basis[i*2+1]=scale*std::sin(t);
    }
    red_shape(basis.data(),n,args,out.data());return out;
}
static Point corner(O app,O id,double sx,double sy){
    O ref=app.attr("image_refs")[id];
    auto size=ref["pil_img"].attr("size").cast<Point>();
    auto crop=ref.attr("get")("crop",py::make_tuple(0,0,0,0)).cast<std::array<double,4>>();
    double s=num(app.attr("item_scales")[id])*num(ref.attr("get")("base",1.));
    double lx=sx*size.first*(1-crop[0]-crop[2])*s*num(ref.attr("get")("sx",1.))/2;
    double ly=sy*size.second*(1-crop[1]-crop[3])*s*num(ref.attr("get")("sy",1.))/2;
    double angle=num(app.attr("item_rotations")[id])*(pi/180);
    auto p=coords(app,id);
    return {p.at(0)+lx*std::cos(angle)+ly*std::sin(angle),p.at(1)-lx*std::sin(angle)+ly*std::cos(angle)};
}
struct Spring{
    double x,y,ex,ey,L,ux,uy,w=0;
    Spring(const V& c):x(c[0]),y(c[1]),ex(c[c.size()-2]),ey(c.back()){
        L=std::hypot(ex-x,ey-y);if(!L)L=1;
        ux=(ex-x)/L;uy=(ey-y)/L;
        for(size_t i=0;i+1<c.size();i+=2)w=max(w,2*std::abs((c[i]-x)*uy-(c[i+1]-y)*ux));
    }
};
static py::dict cables(O app){
    struct Edge{O id;double a,b;std::array<double,6> row;};
    vector<Edge> edges;
    py::dict result;
    double margin=1;
    for(auto item:app.attr("canvas").attr("find_withtag")("cable_shape")){
        auto id=py::reinterpret_borrow<O>(item);auto c=coords(app,id);
        if(c.size()<4){result[id]=py::make_tuple(true,true);continue;}
        auto x=c[0],u=c[c.size()-2],w=width(app,id,8);
        margin=max(margin,w+1);
        edges.push_back({id,min(x,u),max(x,u),{x,c[1],u,c.back(),w,double(app.attr("stroke_w").contains(id))}});
    }
    std::stable_sort(edges.begin(),edges.end(),[](const Edge& a,const Edge& b){return a.a<b.a;});
    int n=int(edges.size());V bounds(2*n),data;vector<B> flags(2*n);
    data.reserve(n*6);
    for(int i=0;i<n;++i){
        auto& e=edges[i];data.insert(data.end(),e.row.begin(),e.row.end());
        bounds[i]=i?max(bounds[i-1],e.b+margin):e.b+margin;
        bounds[i+n]=e.a-margin;
    }
    if(n)red_cables(data.data(),n,bounds.data(),flags.data());
    for(int i=0;i<n;++i)result[edges[i].id]=py::make_tuple(bool(flags[2*i]),bool(flags[2*i+1]));
    return result;
}
static O ends(O app,O id){
    O batch=py::getattr(app,"_red_cables",py::none());
    if(batch.is_none()||!batch.contains(id))batch=cables(app);
    return batch.attr("get")(id,py::make_tuple(true,true));
}
static O pick(O app,double tol){
    double x=num(app.attr("last_x")),y=num(app.attr("last_y"));
    auto ids=strokes(app);O c=app.attr("canvas"),refs=app.attr("image_refs");
    for(int j=int(ids.size())-1;j>=0;--j){
        O id=ids[j];int k=mode(app,id);
        if(k==2){
            auto pts=coords(app,id);if(pts.size()<6)continue;
            Spring s(pts);double a=(x-s.x)*s.ux+(y-s.y)*s.uy,b=(x-s.x)*s.uy-(y-s.y)*s.ux;
            if(a>=-tol && a<=s.L+tol && std::abs(b)<=s.w/2+tol)return id;
        }else if(k==1 && hit(app,id,x,y,tol))return id;
    }
    for(auto id:c.attr("find_withtag")("current"))if(refs.contains(id))return py::reinterpret_borrow<O>(id);
    py::sequence overlap=c.attr("find_overlapping")(x-tol,y-tol,x+tol,y+tol);
    for(int j=int(overlap.size())-1;j>=0;--j)if(refs.contains(overlap[j]))return overlap[j];
    for(int j=int(ids.size())-1;j>=0;--j){
        O id=ids[j];if(mode(app,id)!=1)continue;
        auto p=coords(app,id);double q[]={x,y};
        if(p.size()>=6 && red_inside(p.data(),int(p.size()/2),q))return id;
    }
    return app.attr("pick_picture")(x,y,tol);
}
static void erase(O app,double x,double y){
    double r=num(app.attr("eraser_size"));bool removed=false;
    for(auto v:strokes(app)){
        O id=py::reinterpret_borrow<O>(v);
        if(hit(app,id,x,y,r)){app.attr("remove_item")(id);removed=true;}
    }
    if(removed)return;
    O c=app.attr("canvas");
    for(auto id:c.attr("find_overlapping")(x-r,y-r,x+r,y+r)){
        auto tags=c.attr("gettags")(id);
        if(tags.contains("bg_grid")||tags.contains("handle")||tags.contains("hover_name")||tags.contains("aa")) continue;
        if(app.attr("image_refs").contains(id)||tags.contains("text_note"))app.attr("remove_item")(id);
    }
}
static void register_canvas(py::module_& m){
    m.def("remove_item",[](O app,O id){
        O c=app.attr("canvas");
        c.attr("delete")(id);
        auto aid=app.attr("aa_ids").attr("pop")(id,py::none());
        if(py::bool_(aid).cast<bool>())c.attr("delete")(aid);
        for(auto name:{"aa_tk","stroke_w","cable_flags","image_refs","item_scales","item_rotations","_picture_items"})
            if(py::hasattr(app,name))app.attr(name).attr("pop")(id,py::none());
        app.attr("live").attr("discard")(id);
        if(id.equal(app.attr("selected_item")))app.attr("selected_item")=py::none();
        if(py::hasattr(app,"update_workspace_counter"))app.attr("update_workspace_counter")();
    });
    m.def("delete_selected",[](O app){
        O id=app.attr("selected_item");
        if(!py::bool_(id).cast<bool>())return;
        app.attr("begin_change")();app.attr("remove_item")(id);
        app.attr("show_handles")();app.attr("commit_change")();
    });
    m.def("corner_point",&corner);m.def("tagged",&tagged);m.def("stroke_items",&strokes);
    m.def("is_shape",[](O app,O id){return py::bool_(id).cast<bool>() && mode(app,id)!=0;});
    m.def("box_pts",[](O app,O id){V c=py::bool_(id).cast<bool>()?coords(app,id):V{};return c.size()<6?Points{}:points(c);});
    m.def("stroke_points",&stroke);m.def("cable_batch",&cables);m.def("cable_ends",&ends);
    m.def("shape",&shape);m.def("pick_item",&pick);m.def("erase_at",&erase);
    m.def("spring_params",[](O app,O id)->O{
        auto p=coords(app,id);if(p.size()<6)return py::none();
        Spring s(p);
        return py::make_tuple(Point{s.x,s.y},Point{s.ex,s.ey},s.w,Point{s.ux,s.uy},Point{s.uy,-s.ux},s.L);
    });
    m.def("too_small",[](O a,O id,double limit){
        auto p=coords(a,id);if(p.size()<6)return true;
        double x=p[0],y=p[1],xx=x,yy=y;
        for(auto pt:points(p)){x=min(x,pt.first);y=min(y,pt.second);xx=max(xx,pt.first);yy=max(yy,pt.second);}
        return max(xx-x,yy-y)<limit;
    });
    m.def("cable_width",[](double tool,double zoom){return max(6.,tool*2+2)*zoom;});
}
