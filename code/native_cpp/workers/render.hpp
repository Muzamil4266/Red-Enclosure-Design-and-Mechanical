// Render via the same Pillow raster backend as the Tk front end.
static int sampling(int w,int h){
    int ss=4;
    while(ss>1 && 1LL*w*h*ss*ss>5000000)--ss;
    return ss;
}
static O wire(O app,O id){
    auto p=coords(app,id);
    if(p.size()<4)return py::none();
    double x=p[0],y=p[1],u=p[p.size()-2],v=p.back(),L=std::hypot(u-x,v-y);
    O flags=ends(app,id);app.attr("cable_flags")[id]=flags;
    if(L<4)return py::none();
    auto bare=flags.cast<std::array<bool,2>>();
    double w=max(3.,width(app,id,8)),tip=min(w*5,L/3),ux=(u-x)/L,uy=(v-y)/L;
    double a=bare[0]?tip:0,b=bare[1]?L-tip:L,pad=w/2+3;
    double left=min(x,u)-pad,top=min(y,v)-pad;
    int W=int(max(x,u)+pad-left)+1,H=int(max(y,v)+pad-top)+1;
    if(W<=0||H<=0||W>2000||H>2000)return py::none();
    int ss=sampling(W,H);
    auto image=module("PIL.Image").attr("new")("RGBA",py::make_tuple(W*ss,H*ss),py::make_tuple(0,0,0,0));
    auto draw=module("PIL.ImageDraw").attr("Draw")(image);
    auto P=[&](double t,double o){return Point{(x+ux*t-uy*o-left)*ss,(y+uy*t+ux*o-top)*ss};};
    using Color=std::tuple<int,int,int,int>;
    auto rect=[&](double i,double j,double l,double h,Color color){
        draw.attr("polygon")(Points{P(i,l),P(j,l),P(j,h),P(i,h)},"fill"_a=color);
    };
    double ch=w*.225;
    for(int k=0;k<2;++k)if(bare[k]){
        double i=k?b-1:0,j=k?L:a+1;
        rect(i,j,-ch,ch,{206,131,92,255});rect(i,j,-ch*.8,-ch*.15,{250,200,150,255});
        rect(i,j,ch*.4,ch,{185,126,96,255});
    }
    auto base=module("PIL.ImageColor").attr("getrgb")(app.attr("canvas").attr("itemcget")(id,"fill")).cast<vector<int>>();
    auto rgb=[&](int style){
        auto channel=[&](int i){int c=base.at(i);return style==1?int(c+(255-c)*.3):style==2?int(c*.78):c;};
        return Color{channel(0),channel(1),channel(2),255};
    };
    rect(a,b,-w/2,w/2,rgb(0));
    for(int k=0;k<2;++k)if(!bare[k]){
        auto [px,pyy]=P(k?b:a,0);double r=w/2*ss;
        draw.attr("ellipse")(py::make_tuple(px-r,pyy-r,px+r,pyy+r),"fill"_a=rgb(0));
    }
    rect(a,b,-w*.42,-w*.12,rgb(1));rect(a,b,w*.2,w*.5,rgb(2));
    return py::make_tuple(image.attr("resize")(py::make_tuple(W,H),1),left,top);
}
static O raster(O app,O id){
    if(tagged(app,id,"cable_shape"))return wire(app,id);
    auto pts=stroke(app,id);if(pts.size()<2)return py::none();
    double w=max(1.5,width(app,id,1)),pad=w/2+2;
    auto [left,top]=pts.front();double right=left,bottom=top;
    for(auto [x,y]:pts){left=min(left,x);right=max(right,x);top=min(top,y);bottom=max(bottom,y);}
    left-=pad;top-=pad;right+=pad;bottom+=pad;
    int W=int(right-left)+1,H=int(bottom-top)+1;
    if(W<8||H<8||W>2000||H>2000)return py::none();
    int ss=sampling(W,H);
    auto create=module("PIL.Image").attr("new");
    auto mask=create("L",py::make_tuple(W*ss,H*ss),0);
    auto draw=module("PIL.ImageDraw").attr("Draw")(mask);
    for(auto& [x,y]:pts){x=(x-left)*ss;y=(y-top)*ss;}
    draw.attr("line")(pts,"fill"_a=255,"width"_a=max(1,int(std::nearbyint(w*ss))),"joint"_a="curve");
    double r=w*ss/2;
    for(auto [x,y]:{pts.front(),pts.back()})draw.attr("ellipse")(py::make_tuple(x-r,y-r,x+r,y+r),"fill"_a=255);
    auto size=py::make_tuple(W,H);
    auto color=module("PIL.ImageColor").attr("getrgb")(app.attr("canvas").attr("itemcget")(id,mode(app,id)==1?"outline":"fill"));
    auto img=create("RGBA",size,color);
    img.attr("putalpha")(mask.attr("resize")(size,2));
    return py::make_tuple(img,left,top);
}
static O pyramid(py::dict ref,double cw,double ch,double tw,double th){
    O img=ref["pil_img"],levels=ref.attr("get")("_pyr");
    if(levels.is_none() || !levels.attr("get")("src").is(img)){
        levels=py::dict();levels["src"]=img;levels[py::int_(0)]=img;ref["_pyr"]=levels;
    }
    auto [w,h]=img.attr("size").cast<Point>();
    int j=0;
    for(double factor=2;cw/factor>=tw*1.5 && ch/factor>=th*1.5 && min(w,h)/factor>=32;factor*=2){
        ++j;if(!levels.contains(py::int_(j)))levels[py::int_(j)]=levels[py::int_(j-1)].attr("reduce")(2);
    }
    return levels[py::int_(j)];
}
static O component(O app,O id){
    py::dict ref=app.attr("image_refs")[id];
    double scale=num(app.attr("item_scales")[id])*num(ref.attr("get")("base",1));
    auto [w,h]=ref["pil_img"].attr("size").cast<Point>();
    auto [l,t,r,b]=ref.attr("get")("crop",py::make_tuple(0,0,0,0)).cast<std::array<double,4>>();
    int cw=int((1-r)*w)-int(l*w),ch=int((1-b)*h)-int(t*h);
    int tw=max(10,int(cw*scale*num(ref.attr("get")("sx",1))));
    int th=max(10,int(ch*scale*num(ref.attr("get")("sy",1))));
    O img=pyramid(ref,cw,ch,tw,th);
    if(l||t||r||b){
        auto [sw,sh]=img.attr("size").cast<Point>();
        img=img.attr("crop")(py::make_tuple(int(l*sw),int(t*sh),int((1-r)*sw),int((1-b)*sh)));
    }
    bool fast=app.attr("_skip_aa").cast<bool>();
    img=img.attr("resize")(py::make_tuple(tw,th),fast?2:1);
    double angle=std::fmod(num(app.attr("item_rotations")[id]),360.);
    if(angle<0)angle+=360;
    if(angle)img=img.attr("rotate")(angle,"expand"_a=true,"resample"_a=fast?0:3);
    return img;
}
static void register_render(py::module_& m){
    m.def("export_pdf",[](O app,O path){
        auto c=app.attr("canvas").cast<O>();
        auto box=c.attr("bbox")("all");if(box.is_none())return;
        auto [l,t,r,b]=box.cast<std::array<int,4>>();
        int x0=max(0,l-20),y0=max(0,t-20),x1=r+20,y1=b+20;
        int w=integer(c.attr("winfo_width")()),h=integer(c.attr("winfo_height")());
        if(w<=0||h<=0){w=1200;h=800;}
        auto sr=py::str(c.attr("cget")("scrollregion")).attr("split")().cast<vector<string>>();
        require(sr.size()==4,"Missing canvas bounds");
        double sx=std::stod(sr[0]),sy=std::stod(sr[1]),dx=std::stod(sr[2])-sx,dy=std::stod(sr[3])-sy;
        require(dx>0&&dy>0&&x1>x0&&y1>y0,"Invalid canvas bounds");
        auto out=module("PIL.Image").attr("new")("RGB",py::make_tuple(x1-x0,y1-y0),c.attr("cget")("bg"));
        auto grab=module("PIL.ImageGrab").attr("grab");
        auto savedX=c.attr("xview")().cast<Point>().first,savedY=c.attr("yview")().cast<Point>().first;
        auto restore=[&](){c.attr("xview_moveto")(savedX);c.attr("yview_moveto")(savedY);};
        try{
            for(int y=y0;y<y1;y+=h)for(int x=x0;x<x1;x+=w){
                c.attr("xview_moveto")((x-sx)/dx);c.attr("yview_moveto")((y-sy)/dy);
                app.attr("update")();
                int px=integer(c.attr("winfo_rootx")()),pyy=integer(c.attr("winfo_rooty")());
                auto tile=grab(py::make_tuple(px,pyy,px+w,pyy+h));
                out.attr("paste")(tile,py::make_tuple(int(num(c.attr("canvasx")(0)))-x0,int(num(c.attr("canvasy")(0)))-y0));
            }
            out.attr("save")(path,"PDF","resolution"_a=100.);
        }catch(...){restore();throw;}
        restore();
    });
    m.def("wire_image",&wire);m.def("aa_image",&raster);m.def("pyramid",&pyramid);m.def("component",&component);
    m.def("redraw",[](O app,bool all){
        O previous=py::getattr(app,"_red_cables",py::none());
        app.attr("_red_cables")=cables(app);
        try{
            if(all){
                app.attr("_aa_job")=py::none();
                for(auto i:strokes(app))app.attr("aa_render")(i);
            }else for(auto i:app.attr("canvas").attr("find_withtag")("cable_shape")){
                if(!app.attr("live").contains(i) && !ends(app,py::reinterpret_borrow<O>(i)).equal(app.attr("cable_flags").attr("get")(i)))
                    app.attr("aa_render")(i);
            }
        }catch(...){app.attr("_red_cables")=previous;throw;}
        app.attr("_red_cables")=previous;
    });
}
