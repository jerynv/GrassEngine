#pragma once
// Shared by the runtime scatterer, asset authoring tool, and standalone geometry checks.
// All lengths are centimetres. No engine random stream or mutable generator state.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace GrassModel
{
constexpr float Tau = 6.28318530718f;
struct Vec
{
    float x, y, z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    Vec unit() const { return *this*(1.f/std::sqrt(std::max(dot(*this),1e-12f))); }
};
inline Vec cross(Vec a, Vec b)
{
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
constexpr Vec Up{0,0,1};
inline float mix(float a,float b,float t) { return a+(b-a)*t; }
inline float sat(float t) { return std::clamp(t,0.f,1.f); }
inline float smooth(float t) { t=sat(t); return t*t*(3.f-2.f*t); }

inline uint32_t hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
inline float random01(uint32_t key, uint32_t channel)
{
    return float(hash(key+0x9e3779b9u*channel)>>8)*(1.f/16777216.f);
}
inline float noise(float x, float y, uint32_t seed)
{
    const int ix=int(std::floor(x)), iy=int(std::floor(y));
    const float u=smooth(x-ix), v=smooth(y-iy);
    const auto corner=[seed](int i,int j) {
        return random01(uint32_t(i)*0x68bc21ebu+uint32_t(j)*0x02e5be93u+seed,3);
    };
    return mix(mix(corner(ix,iy),corner(ix+1,iy),u),
               mix(corner(ix,iy+1),corner(ix+1,iy+1),u),v);
}

// Local height field shared with the included demonstration terrain.
inline float ground(float x, float y)
{
    const float ridge=smooth((y-300.f)/3800.f);
    return 65.f*std::sin(x*.00105f+y*.00031f)
         + 38.f*std::sin(y*.00165f-x*.00054f)
         + 15.f*std::cos(x*.0024f+y*.00137f)
         + ridge*(310.f+135.f*std::cos(x*.0007f+y*.00092f))
         + 46.f*(noise(x*.0019f,y*.0019f,317)-.5f);
}
inline Vec normal(float x, float y)
{
    return Vec{ground(x-3,y)-ground(x+3,y),ground(x,y-3)-ground(x,y+3),6.f}.unit();
}

struct Patch
{
    float x,y,yaw,spread,height,dry;
};

// Red channel, bilinear filtering and clamped texel centers. This stays
// independent of the streaming state or compression format of the GPU texture.
inline float density(const uint8_t* data,int w,int h,float u,float v)
{
    if (!data || w<1 || h<1) return 1.f;
    const float x=std::clamp(u*w-.5f,0.f,float(w-1)),y=std::clamp(v*h-.5f,0.f,float(h-1));
    const int x0=int(x),y0=int(y),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);
    return mix(mix(data[y0*w+x0],data[y0*w+x1],x-x0),
               mix(data[y1*w+x0],data[y1*w+x1],x-x0),y-y0)/255.f;
}

// A variable number of columns per row preserves the exact requested count even
// for prime counts. In-cell jitter leaves a margin at every cell boundary.
template<class Visit>
void scatter(int count, float ex, float ey, uint32_t seed, Visit&& visit, float centerBias=0)
{
    if (count<=0 || !(ex>0 && ey>0)) return;
    const int rows=std::clamp(int(std::round(std::sqrt(count*double(ey)/ex))),1,count);
    int index=0;
    for (int row=0;row<rows;++row)
    {
        const int cols=int(int64_t(row+1)*count/rows)-index;
        for (int col=0;col<cols;++col,++index)
        {
            const uint32_t key=hash(seed+uint32_t(index));
            const float u=2.f*(col+.16f+.68f*random01(key,0))/cols-1.f;
            const float v=2.f*(row+.16f+.68f*random01(key,1))/rows-1.f;
            // Monotone cubic warp for large valleys. The field boundary is
            // fixed. The local area Jacobian controls the change in tuft width.
            const float r2=std::max(u*u,v*v);
            const float stretch=1.f-centerBias*(1.f-r2);
            const float x=u*stretch*ex, y=v*stretch*ey;
            const float jacobian=stretch*(stretch+2.f*centerBias*r2);
            const float width=1.f+std::min(.79f,1.87f*(jacobian-(1.f-centerBias)*(1.f-centerBias))*centerBias);
            const float wet=noise(x*.0023f,y*.0023f,seed);
            const float dry=sat(.68f*(1-wet)+.44f*noise(x*.009f,y*.009f,seed+1)
                                +.19f*random01(key,6)-.18f);
            const float height=(.70f+.49f*wet+.21f*noise(x*.011f,y*.011f,seed+3))
                                *(.82f+.36f*random01(key,4));
            visit(index,Patch{x,y,Tau*random01(key,2),width*(.92f+.18f*random01(key,3)),height,dry});
        }
    }
}

struct Detail
{
    int blades,segments;
    float width,screen;
};
// Coarse ribbons lose surface area both to thinning and to straightening.
// Widths compensate for both effects. Verify against projected masks as well.
constexpr Detail Levels[]={{72,5,1.f,1.f},{48,3,1.60f,.195f},{28,2,3.01f,.088f},{20,1,6.38f,.041f}};
constexpr int LevelCount=sizeof(Levels)/sizeof(Detail);
// The terminal geometry starts tapering here. It is gone before HISM culls
// the patch. Keep the terrain's replacement detail on the same distance band.
constexpr float FadeStart=.48f;

// Offset from the current contact to a trailing point on its path. Its length
// halves every halfLife seconds once the contact stops. Never bridge teleports.
inline Vec recover(Vec last, Vec step, float radius, float halfLife, float dt)
{
    if (halfLife<=0 || radius<=0 || step.dot(step)>9.f*radius*radius) return {0,0,0};
    const float decay=std::exp2(-std::max(0.f,dt)/halfLife);
    Vec offset=last*decay-step;
    offset.z=0;
    const float length2=offset.dot(offset);
    if (length2<.0625f) return {0,0,0};
    const float limit=2.5f*radius;
    if (length2>limit*limit) offset=offset*(limit/std::sqrt(length2));
    return offset;
}
struct Leaf
{
    Vec root, side, forward;
    float length, radius, start, arc, twist, tint, phase;
    bool seed;
};
inline Leaf makeLeaf(int i, uint32_t species)
{
    const uint32_t k=hash(species*397u+uint32_t(i));
    auto r=[k](int c){ return random01(k,c); };
    // A progressive disk sequence. Each coarser level keeps the same first N roots.
    const float radial=std::sqrt(std::fmod((i+.5f)*.754877666f,1.f))*28.f;
    const float angle=Tau*std::fmod(i*.569840296f,1.f)+.18f*(r(1)-.5f);
    const Vec base{std::cos(angle)*radial,std::sin(angle)*radial,-1.25f};
    const float az=angle+(r(2)-.5f)*3.6f;
    const Vec forward{std::cos(az),std::sin(az),0};
    const bool seed=(i==8 || i==37) && species==1;
    const float length=seed?67.f+12.f*r(3):19.f+32.f*r(3)+7.f*r(4);
    return {base,{-forward.y,forward.x,0},forward,length,
        seed?.23f:.30f+.48f*r(5),seed?.04f:.03f+.41f*r(6),
        seed?.29f:.25f+1.69f*std::pow(r(7),1.65f), (r(8)-.5f)*1.9f,
        seed?.95f:sat(.15f+.64f*r(9)+.12f*r(10)), r(11),seed};
}

struct Vertex
{
    Vec p,normal,tangent;
    float u,t,tint,phase,length,seed;
    // The geometry stores the local root in UV3 for vertex shader rotations.
    float rootX=0, rootY=0;
    // Position and shading coordinates after contracting to the parent mesh.
    // Absolute positions allow both edges of a discarded strip to land on
    // exactly the same point, including with half precision UV storage.
    Vec parent{0,0,0};
    float parentU=0, parentT=0, nextScreen=0;
    Vec parentNormal{0,0,1};
    Vertex toward(const Vertex& target,float screen) const
    {
        Vertex result=*this;
        result.parent=target.p;
        result.parentU=target.u;
        result.parentT=target.t;
        result.nextScreen=screen;
        result.parentNormal=target.normal;
        return result;
    }
};
inline Vertex leafVertex(const Leaf& leaf, float t, float edge, float width)
{
    // Closed form of the integral of a rotating unit tangent. Arc length is
    // independent of bend and sampling resolution.
    const float theta=leaf.start+t*leaf.arc;
    const float radius=leaf.length/leaf.arc;
    const Vec center=leaf.root+leaf.forward*((std::cos(leaf.start)-std::cos(theta))*radius)
                    +Up*((std::sin(theta)-std::sin(leaf.start))*radius);
    const Vec along=leaf.forward*std::sin(theta)+Up*std::cos(theta);
    const Vec face=cross(leaf.side,along);
    const Vec side=leaf.side*std::cos(leaf.twist*t)+face*std::sin(leaf.twist*t);
    const float profile=leaf.seed ? .93f-.37f*t : (1.f-t)*(.80f+1.60f*t);
    const float half=leaf.radius*width*profile;
    // The two edge normals approximate the folded midrib without extra geometry.
    const Vec n=(cross(side,along)+side*(edge*.42f)+Up*.90f).unit();
    return {center+side*(edge*half),n,(side-n*n.dot(side)).unit(),
            .5f+.5f*edge,t,leaf.tint,leaf.phase,leaf.length,leaf.seed?1.f:0.f,
            leaf.root.x,leaf.root.y};
}

template<class AddVertex,class Triangle>
void buildPatch(int level, uint32_t species, AddVertex&& vertex, Triangle&& triangle)
{
    const auto& lod=Levels[level];
    const bool last=level+1==LevelCount;
    const auto& next=Levels[last?level:level+1];
    const float threshold=last?0.f:next.screen;
    for (int i=0;i<lod.blades;++i)
    {
        const Leaf leaf=makeLeaf(i,species);
        // Map both edges to the nearest row of the coarser strip. Consecutive
        // rows may coalesce, but no coarse interval is skipped. Triangles that
        // survive have exactly the next level's vertices, UVs and winding.
        auto ribbon=[&](int j,float edge) {
            const float t=float(j)/lod.segments;
            const Vertex point=leafVertex(leaf,t,edge,lod.width);
            if(last)return vertex(point.toward(point,0));
            if(i>=next.blades)return vertex(point.toward(leafVertex(leaf,t,0,0),threshold));
            const int row=(j*next.segments+lod.segments/2)/lod.segments;
            const auto target=leafVertex(leaf,float(row)/next.segments,
                                          row==next.segments?0.f:edge,next.width);
            return vertex(point.toward(target,threshold));
        };
        int left=-1,right=-1;
        for (int j=0;j<lod.segments;++j)
        {
            const int a=ribbon(j,-1.f);
            const int b=ribbon(j,1.f);
            if (j>0) { triangle(left,right,b); triangle(left,b,a); }
            left=a; right=b;
        }
        triangle(left,right,ribbon(lod.segments,0.f));
        if (!leaf.seed || level>=2) continue;
        // Root each spikelet on the rendered segment, including on the coarse
        // stem whose chord can be noticeably inside the analytical curve.
        for (int g=0;g<(level==0?8:4);++g)
        {
            const int rank=level==0?g:(g/2)*4+(g%2);
            const unsigned key=hash(uint32_t(17*i+rank));
            const float t=.745f+.026f*rank+.008f*random01(key,3);
            const float sign=(g&1)?1.f:-1.f;
            const Vec branch=(leaf.side*sign+leaf.forward*(1.7f*random01(key,2)-.85f)).unit();
            const float height=2.15f+1.32f*random01(key,0);
            const float radius=.14f+.093f*random01(key,4);
            auto kernel=[&](int segments,float d,float w,float fold,float tone) {
                const int row=int(t*segments);
                const Vec low=leafVertex(leaf,float(row)/segments,0,1).p;
                const Vec high=leafVertex(leaf,float(row+1)/segments,0,1).p;
                const Vec root=low+(high-low)*(t*segments-row);
                const Vec stem=(high-low).unit()*height+branch*(.62f+.53f*random01(key,1));
                const Vec tangent=stem.unit();
                const Vec width=cross(tangent,branch).unit();
                const Vec face=cross(width,tangent);
                Vertex point=leafVertex(leaf,t,0,1);
                point.p=root+stem*d+(width*w+face*fold)*radius;
                point.normal=(face+width*(.57f*w)+Up*.29f).unit();
                point.tangent=(tangent-point.normal*tangent.dot(point.normal)).unit();
                point.u=.5f+.48f*w;
                point.t=sat(t+height*d/leaf.length);
                point.tint=sat(.33f+.37f*random01(key,5)+tone);
                return point;
            };
            // The four retained grains lose their ridge and awn. Fold the
            // ridge into edge B to leave the same two triangles as level 1.
            const bool keep=level==0 && rank%4<2;
            auto grain=[&](float d,float w,float fold,float tone) {
                const Vertex v=kernel(lod.segments,d,w,fold,tone);
                if(!keep)return vertex(v.toward(kernel(lod.segments,0,0,0,0),threshold));
                if(d>.9f)return vertex(v.toward(kernel(next.segments,1,0,0,.22f),threshold));
                if(fold>0)return vertex(v.toward(kernel(next.segments,.42f,1,0,.07f),threshold));
                return vertex(v.toward(kernel(next.segments,d,w,fold,tone),threshold));
            };
            const int bottom=grain(0,0,0,-.16f);
            const int a=grain(.42f,-1,0,0), b=grain(.42f,1,0,.07f);
            const int top=grain(1,0,0,.22f);
            if (level==1)
            {
                triangle(bottom,a,b);
                triangle(a,top,b);
                continue;
            }
            // The ridge of a retained spikelet folds onto edge b.
            // Give both the same pigment at their shared endpoint.
            const int rib=grain(.46f,0,.74f,keep?.07f:.17f);
            triangle(bottom,a,rib);
            triangle(bottom,rib,b);
            triangle(a,top,rib);
            triangle(rib,top,b);
            // A fine awn, rendered only when it can span several pixels.
            const int edge=grain(.93f,.41f,.08f,.19f);
            const int awn=grain(1.28f+.28f*random01(key,6),.14f,.08f,.31f);
            triangle(top,awn,edge);
        }
    }
}
}
