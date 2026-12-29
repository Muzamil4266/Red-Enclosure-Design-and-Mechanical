// Red Enclosure image matching. C ABI v1, caller-owned memory, no file operations.
// All calls are thread-safe. The host passes sin and fma from the platform math library.
#ifdef _WIN32
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C" __attribute__((visibility("default")))
#endif
using U = unsigned long long;
using B = unsigned char;
using Sin = double(*)(double);
using Fma = double(*)(double,double,double);
using Cancel = int(*)();
static constexpr int N=256, pixels=N*N;
static constexpr double pi=3.14159265358979323846;
static int abs_i(int x){return x<0?-x:x;}
static double abs_d(double x){return x<0?-x:x;}
static double max_d(double x,double y){return x>y?x:y;}
API int dup_version(){return 1;}

// White background compositing followed by fixed-point luminance (Pillow RGB -> L).
API int dup_gray(const B* src,int channels,U count,B* dst){
    if(!src||!dst||channels<1||channels>4) return -1;
    for(U i=0;i<count;++i,src+=channels){
        int r=src[0], g=channels>=3?src[1]:r, b=channels>=3?src[2]:r;
        if(channels==4||channels==2){
            int a=src[channels-1];
            r=255-((255-r)*a+127)/255;
            g=255-((255-g)*a+127)/255;
            b=255-((255-b)*a+127)/255;
        }
        dst[i]=B((19595*r+38470*g+7471*b+32768)>>16);
    }
    return 0;
}
static double sinc(double x,Sin sine){
    if(x==0) return 1;
    double v=x*pi;
    return sine(v)/v;
}
// Separable BOX or Lanczos3, 22-bit fixed-point weights and rounding after each axis.
static void axis(const B* src,B* dst,int length,int target,int lines,int stride,int srcStep,int dstStep,
                 bool box,Sin sine,double* raw,int* coeff){
    const double scale=double(length)/target, window=max_d(1.,scale);
    const double radius=(box?0.5:3.)*window;
    for(int k=0;k<target;++k){
        double center=(k+.5)*scale, inv=1./window;
        int left=int(center-radius+.5),right=int(center+radius+.5);
        if(left<0) left=0;
        if(right>length) right=length;
        double total=0;
        for(int i=left;i<right;++i){
            double x=(i-center+.5)*inv;
            double value=box ? double(x>-.5 && x<=.5) :
                (x>=-3. && x<3. ? sinc(x,sine)*sinc(x/3.,sine) : 0.);
            raw[i]=value;
            total+=value;
        }
        for(int i=left;i<right;++i){
            double v=total?raw[i]/total:0;
            coeff[i]=int(v*4194304.+(v<0?-.5:.5));
        }
        for(int row=0;row<lines;++row){
            int sum=1<<21;
            const B* in=src+U(row)*srcStep;
            for(int i=left;i<right;++i) sum+=in[U(i)*stride]*coeff[i];
            int z=sum>>22;
            dst[U(row)*dstStep+U(k)*stride]=B(z<0?0:z>255?255:z);
        }
    }
}
API int dup_resize(const B* src,int w,int h,B* dst,int target,B* scratch,double* raw,int* weights,Sin sine,int adaptive){
    if(w<1||h<1||w>200000000||h>200000000||!src||!dst||!scratch||!raw||!weights||!sine||
       (target!=32 && target!=N)) return -1;
    // Newer Pillow versions choose the shorter intermediate for tall images.
    if(adaptive && w!=target && h>target && h-target>2*(w-target)){
        axis(src,scratch,h,target,w,w,1,1,target==N,sine,raw,weights);
        axis(scratch,dst,w,target,target,1,w,target,target==N,sine,raw,weights);
        return 0;
    }
    if(w!=target){
        axis(src,h==target?dst:scratch,w,target,h,1,w,target,target==N,sine,raw,weights);
        if(h==target) return 0;
        src=scratch;
    }
    if(h!=target) axis(src,dst,h,target,target,target,1,1,target==N,sine,raw,weights);
    else for(int i=0;i<target*target;++i) dst[i]=src[i];
    return 0;
}
#include "basis.h"
API U dup_hash(const B* g,Fma fma_fn){
    // Only the leading 8x8 coefficients of the separable 32x32 DCT-II are needed.
    double tmp[8*32],low[64],sorted[64];
    for(int r=0;r<8;++r) for(int j=0;j<32;++j){
        double acc=0;
        for(int i=0;i<32;++i) acc=fma_fn(basis[r*32+i],double(g[i*32+j]),acc);
        tmp[32*r+j]=acc;
    }
    for(int k=0;k<64;++k){
        // Match the eight-way dot-product reduction of the reference BLAS.
        double partial[8]={};
        for(int i=0;i<32;++i){
            int lane=i%8;
            partial[lane]=fma_fn(tmp[(k/8)*32+i],basis[(k%8)*32+i],partial[lane]);
        }
        for(int length=8;length>1;length/=2)
            for(int j=0;j<length/2;++j) partial[j]=partial[2*j]+partial[2*j+1];
        double acc=partial[0];
        low[k]=acc;
        int pos=k;
        while(pos && sorted[pos-1]>acc){sorted[pos]=sorted[pos-1];--pos;}
        sorted[pos]=acc;
    }
    double median=(sorted[31]+sorted[32])*.5;
    U bits=0;
    for(int k=0;k<64;++k) bits=(bits<<1)|U(low[k]>median);
    return bits;
}
// Three planes: original, 3x3 local maximum and minimum. Clamped edges.
API void dup_signature(B* planes){
    for(int y=0;y<N;++y) for(int x=0;x<N;++x){
        int p=y*N+x;
        B lo=255,hi=0;
        for(int j=y-(y>0);j<=y+(y<N-1);++j)
            for(int i=x-(x>0);i<=x+(x<N-1);++i){
                B v=planes[j*N+i];
                if(v<lo) lo=v;
                if(v>hi) hi=v;
            }
        planes[pixels+p]=hi;
        planes[2*pixels+p]=lo;
    }
}
static int compare_pixels(const B* a,double ar,const B* b,double br,double* out){
    int delta=0,changed=0,worst=0;
    for(int y=0;y<N;y+=16) for(int x=0;x<N;x+=16){
        int tile=0;
        for(int j=y;j<y+16;++j) for(int k=j*N+x;k<j*N+x+16;++k){
            int d=int(a[k])-b[k];
            tile+=d;
            delta+=abs_i(d);
            changed+=int(a[k]-b[k+pixels]>48 || b[k+2*pixels]-a[k]>48 ||
                         b[k]-a[k+pixels]>48 || a[k+2*pixels]-b[k]>48);
        }
        if(abs_i(tile)>worst) worst=abs_i(tile);
    }
    out[0]=abs_d(ar-br)/max_d(1.e-9,max_d(ar,br));
    out[1]=double(delta)/pixels;
    out[2]=double(worst)/256.;
    out[3]=double(changed)/pixels;
    return out[0]<=.02 && out[1]<=8. && out[2]<=8. && out[3]<=.004;
}
static int root(int* p,int i){
    while(p[i]!=i){p[i]=p[p[i]];i=p[i];}
    return i;
}
// At most six differing bits guarantee a shared byte. Use linked buckets to avoid
// allocating Python objects for each of the eight entries per file.
API int dup_candidates(const U* hashes,int n,int* parent,int* links,int* heads,Cancel cancel){
    if(n<0||n>250000000) return -1;
    for(int i=0;i<2048;++i) heads[i]=-1;
    unsigned tick=0;
    for(int i=0;i<n;++i){
        if(!(i%512) && cancel()) return 1;
        parent[i]=i;
        for(int k=0;k<8;++k){
            int h=k*256+int((hashes[i]>>(8*k))&255);
            for(int j=heads[h];j>=0;j=links[8*j+k]){
                if((++tick&65535)==0 && cancel()) return 1;
                U v=hashes[i]^hashes[j];
                // Skip pairs already handled in the first bucket.
                if(k && ((v & 255)==0)) continue;
                for(int t=0;t<6 && v;++t) v&=v-1;
                if(!v){
                    int a=root(parent,i),b=root(parent,j);
                    if(a!=b) parent[a]=b;
                }
            }
            links[8*i+k]=heads[h];heads[h]=i;
        }
    }
    for(int i=0;i<n;++i) parent[i]=root(parent,i);
    return 0;
}
// Rank by original pixel count, then bytes. Random tie order follows the original policy.
API int dup_verify(const B* const* planes,const double* aspect,const U* sizes,int n,
                   int* order,int* owners,U seed,Cancel cancel,U* scores){
    if(n<0||n>250000000) return -1;
    for(int i=0;i<n;++i){
        owners[i]=-1;
        scores[i]=sizes[3*i]*sizes[3*i+1];
        seed ^= seed<<13; seed ^= seed>>7; seed ^= seed<<17;
        int j=int(seed%U(i+1));
        if(j!=i) order[i]=order[j];
        order[j]=i;
    }
    auto better=[&](int a,int b){
        return scores[a]==scores[b]? sizes[3*a+2]>sizes[3*b+2] : scores[a]>scores[b];
    };
    // Stable merge sort, using the output owner array as temporary workspace.
    for(int step=1;step<n;step*=2){
        if(cancel()) return 1;
        for(int i=0;i<n;i+=step*2){
            int l=i,m=(i+step<n?i+step:n),r=m,end=(i+2*step<n?i+2*step:n);
            for(int j=i;j<end;++j)
                owners[j]=(l<m && (r>=end || !better(order[r],order[l])))?order[l++]:order[r++];
        }
        for(int i=0;i<n;++i){order[i]=owners[i];owners[i]=-1;}
    }
    double metrics[4];
    unsigned tick=0;
    for(int k=0;k<n;++k){
        int anchor=order[k];
        if(owners[anchor]!=-1) continue;
        if(cancel()) return 1;
        owners[anchor]=anchor;
        for(int j=k+1;j<n;++j){
            int other=order[j];
            if(owners[other]!=-1) continue;
            if((++tick&31)==0 && cancel()) return 1;
            if(compare_pixels(planes[anchor],aspect[anchor],planes[other],aspect[other],metrics))
                owners[other]=anchor;
        }
    }
    return 0;
}
API int dup_compare(const B* a,double ar,const B* b,double br,double* out){
    return compare_pixels(a,ar,b,br,out);
}
