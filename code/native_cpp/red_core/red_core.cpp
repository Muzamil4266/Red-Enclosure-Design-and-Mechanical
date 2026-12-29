// Red Enclosure CPU kernels. Caller owns buffers. No Tk calls or retained pointers.
#if defined(_WIN32)
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C" __attribute__((visibility("default")))
#endif
using U64 = unsigned long long;
using Byte = unsigned char;
API int red_version(){ return 1; }

static bool near_line(double x,double y,double r,const double* a,const double* b){
    double dx=b[0]-a[0], dy=b[1]-a[1], d=dx*dx+dy*dy;
    double t=d ? ((x-a[0])*dx+(y-a[1])*dy)/d : 0;
    t=t<0?0:t>1?1:t;
    double u=x-(a[0]+t*dx), v=y-(a[1]+t*dy);
    return r>=0 && u*u+v*v<=r*r;
}
// Mode 0 smooth pen, 1 closed polygon, 2 open spring.
// With an output buffer, generate points. Without one, stop on first hit.
API int red_path(const double* p,int n,int mode,double* out,int capacity,const double* query){
    if(!p || n<1 || n>10000000 || (!out && !query)) return -1;
    int count=0;
    double last[2]={};
    auto emit=[&](double x,double y){
        double next[2]={x,y};
        if(out){
            if(count>=capacity) return true;
            out[2*count]=x; out[2*count+1]=y;
        }else if(count && near_line(query[0],query[1],query[2],last,next)) return true;
        last[0]=x; last[1]=y; ++count; return false;
    };
    if(!mode && n>=3){
        int steps=n<300?8:3;
        double ax=(p[0]+p[2])/2,ay=(p[1]+p[3])/2;
        if(emit(p[0],p[1]) || emit(ax,ay)) return out?-1:1;
        for(int i=1;i<n-1;++i){
            double x=p[2*i], y=p[2*i+1], bx=(x+p[2*i+2])/2, by=(y+p[2*i+3])/2;
            for(int k=1;k<=steps;++k){
                double t=double(k)/steps,s=1-t;
                if(emit(s*s*ax+2*t*s*x+t*t*bx,s*s*ay+2*t*s*y+t*t*by)) return out?-1:1;
            }
            ax=bx;ay=by;
        }
        if(emit(p[2*n-2],p[2*n-1])) return out?-1:1;
    }else{
        for(int i=0;i<n;++i) if(emit(p[2*i],p[2*i+1])) return out?-1:1;
        if(mode==1 && emit(p[0],p[1])) return out?-1:1;
    }
    return out?count:0;
}
API int red_inside(const double* p,int n,const double* q){
    bool inside=false;
    for(int i=0,j=n-1;i<n;j=i++){
        double x=p[2*i],y=p[2*i+1],xx=p[2*j],yy=p[2*j+1];
        if((y>q[1])!=(yy>q[1]) && q[0]<(xx-x)*(q[1]-y)/(yy-y)+x) inside=!inside;
    }
    return inside;
}
// Cached unit vectors avoid computing trigonometric functions on every mouse move.
API void red_shape(const double* uv,int n,const double* a,double* out){
    for(int i=0;i<n;++i){
        double c=uv[2*i],s=uv[2*i+1];
        if(a[6]){
            double v=a[5]+(a[6]-2*a[5])*i/(n-1)-a[5]*c,h=a[4]*s;
            out[2*i]=a[0]+a[2]*v+a[3]*h;
            out[2*i+1]=a[1]+a[3]*v-a[2]*h;
        }else{
            out[2*i]=a[0]+a[2]*c; out[2*i+1]=a[1]+a[3]*s;
        }
    }
}
// Six doubles per segment: x0,y0,x1,y1,width,width_present.
// Candidates are sorted by left edge. head[] stores prefix maxima of right edges.
API void red_cables(const double* rows,int n,const double* head,Byte* flags){
    for(int i=0;i<n;++i){
        const double* a=rows+6*i;
        for(int end=0;end<2;++end){
            const double x=a[2*end], y=a[2*end+1];
            int lo=0, hi=n;
            while(lo<hi){
                int mid=(lo+hi)/2;
                if(head[mid]<x) lo=mid+1; else hi=mid;
            }
            flags[2*i+end]=1;
            for(int j=lo;j<n;++j){
                const double* b=rows+6*j;
                if(head[n+j]>x) break;
                if(i==j) continue;
                double r=(a[4]+(b[5]?b[4]:a[4]))/2+1;
                if((y<b[1]-r && y<b[3]-r)||(y>b[1]+r && y>b[3]+r)) continue;
                if(near_line(x,y,r,b,b+2)){ flags[2*i+end]=0; break; }
            }
        }
    }
}
// Compare a bounded range of one perceptual-hash bucket. Python checks cancellation between calls.
static int root(int* p,int x){
    while(p[x]!=x){p[x]=p[p[x]];x=p[x];}
    return x;
}
API void red_pairs(const U64* hashes,int* parents,const int* ids,int n,int first,int stop,int limit){
    for(int i=first;i<stop && i<n;++i){
        int a=ids[i];
        for(int j=i+1;j<n;++j){
            int b=ids[j]; U64 v=hashes[a]^hashes[b];
            int left=limit;
            while(v && left>=0){v&=v-1;--left;}
            if(left>=0){
                int ra=root(parents,a),rb=root(parents,b);
                if(ra!=rb) parents[ra]=rb;
            }
        }
    }
}
