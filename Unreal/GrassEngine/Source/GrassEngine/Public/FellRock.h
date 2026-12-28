#pragma once
// Bake-time geometry in metres. +X faces downslope, +Y follows the contour.
// The origin sits on the ground inside the rock. Coarser meshes retain the harder beds.
#include "GrassModel.h"
#include <array>
#include <cstddef>
#include <unordered_map>
#include <vector>

namespace FellRock
{
using GrassModel::Vec;
enum class Kind { Crag, Boulder, Wall };
constexpr int Crags=5, Boulders=4, Walls=3, Levels=3, Slots=Crags+Boulders+Walls;
constexpr float WallLength=4.f;
constexpr Kind kind(int slot) { return slot<Crags?Kind::Crag:slot<Crags+Boulders?Kind::Boulder:Kind::Wall; }

struct Vertex
{
    Vec p, normal, tangent;
    float u,v; // Face-local metres. The material projects across seams in world space.
    float tint,ambient,lichen,up; // [0,1]. Ambient is 1 on unoccluded faces.
};

namespace Detail
{
using GrassModel::cross;
using GrassModel::hash;
using GrassModel::mix;
using GrassModel::noise;
using GrassModel::random01;
using GrassModel::sat;
using GrassModel::smooth;
using GrassModel::Tau;
using GrassModel::Up;

struct Point { Vec p; float tint,light; };
struct Face { int a,b,c; };
struct Mesh
{
    std::vector<Point> points;
    std::vector<Face> faces;

    int add(Point p) { points.push_back(p); return int(points.size())-1; }
    void bridge(int a,int b,int sides)
    {
        for(int i=0;i<sides;++i)
        {
            const int j=(i+1)%sides;
            auto edge=[&](int u,int v){const Vec d=points[u].p-points[v].p; return d.dot(d);};
            if(edge(a+i,b+j)<edge(a+j,b+i))
            {
                faces.push_back({a+i,b+i,b+j});
                faces.push_back({a+i,b+j,a+j});
            }
            else
            {
                faces.push_back({a+i,b+i,a+j});
                faces.push_back({a+j,b+i,b+j});
            }
        }
    }
    void cap(int a,int b,int sides)
    {
        Vec p{};
        for(int i=0;i<sides;++i) p=p+points[b+i].p;
        const int centre=add({p*(1.f/sides),points[b].tint,points[b].light});
        for(int i=1;i<sides-1;++i)
            faces.push_back({a,a+i,a+i+1});
        for(int i=0;i<sides;++i)
            faces.push_back({centre,b+(i+1)%sides,b+i});
    }

    // Split each shared edge once. Use an extra pass only on long facets
    // where a person can stand close enough to see chips in silhouette.
    void weather(uint32_t seed,float minimum,bool cliff=false)
    {
        std::unordered_map<uint64_t,int> cut;
        cut.reserve(faces.size());
        // Bound the displacement by the altitudes of incident faces so that
        // a long edge running beside a narrow crack cannot seal the gap.
        std::vector<float> radius(points.size(),1.f);
        for(auto f:faces)
        {
            const auto x=points[f.a].p,y=points[f.b].p,z=points[f.c].p;
            const auto a=y-x,b=z-x,c=z-y,area=cross(a,b);
            const float alt=std::sqrt(area.dot(area)/std::max({a.dot(a),b.dot(b),c.dot(c)}));
            for(int i:{f.a,f.b,f.c}) radius[i]=std::min(radius[i],alt);
        }
        auto bisect=[&](int a,int b)
        {
            if(a>b) std::swap(a,b);
            const uint64_t id=(uint64_t(a)<<32)|uint32_t(b);
            auto found=cut.find(id);
            if(found!=cut.end()) return found->second;
            const auto& x=points[a];
            const auto& y=points[b];
            const Vec d=y.p-x.p;
            const float length=std::sqrt(d.dot(d));
            if(length<minimum) return -1;
            // Spend the cuts where the ridge breaks the skyline. The
            // uphill part of the skirt is buried well before the toe.
            if(cliff && x.p.z+y.p.z+.42f*(x.p.x+y.p.x)< -2.47f) return -1;
            if(!cliff && minimum>0 && x.p.z+y.p.z< -2.5f) return -1;
            const uint32_t h=hash(seed+uint32_t(a)*45223u+uint32_t(b)*873u);
            const Vec offset={random01(h,1)-.5f,random01(h,2)-.5f,random01(h,3)-.5f};
            const float amount=std::min({.21f,.38f*length,.46f*radius[a],.46f*radius[b]});
            const Vec p=(x.p+y.p)*.5f+offset*(amount*smooth(.6f*(x.p.z+y.p.z)+1.16f));
            const int mid=add({p,.5f*(x.tint+y.tint),.5f*(x.light+y.light)});
            cut.emplace(id,mid);
            return mid;
        };
        std::vector<Face> split;
        split.reserve(4*faces.size());
        for(auto f:faces)
        {
            int a=bisect(f.a,f.b),b=bisect(f.b,f.c),c=bisect(f.c,f.a);
            if(a<0 && b<0 && c<0) { split.push_back(f); continue; }
            if(a>=0 && b>=0 && c>=0)
            {
                split.push_back({f.a,a,c});
                split.push_back({f.b,b,a});
                split.push_back({f.c,c,b});
                split.push_back({a,b,c});
            }
            else
            {
                // Rotate until AB is split and CA intact. BC can be either.
                while(a<0 || c>=0)
                {
                    f={f.b,f.c,f.a};
                    const int t=a; a=b; b=c; c=t;
                }
                split.push_back({f.a,a,f.c});
                if(b<0) split.push_back({f.b,f.c,a});
                else
                {
                    split.push_back({f.b,b,a});
                    split.push_back({b,f.c,a});
                }
            }
        }
        faces.swap(split);
    }
};

struct Block { float x,y,top,rx,ry; };
struct Dip { float x,y,strike,grade; };
// The hard bed retreats into the slope (-X). The short spurs in front
// break up the longer joints on the main face.
constexpr Block Beds[Crags][7]={
    {{-.9f,-1.9f,1.9f,1.f,1.f},{-.58f,-.37f,3.1f,1.22f,.91f},{-.8f,.97f,2.77f,1.13f,.6f},{-.93f,2.06f,1.38f,1.1f,.68f},
     {.69f,-1.35f,.67f,.88f,1.56f},{.56f,.13f,1.63f,.86f,.48f},{.7f,1.52f,.62f,.87f,1.12f}},
    {{-1.11f,-1.3f,2.12f,.95f,1.74f},{-1.2f,1.21f,2.59f,.87f,1.28f},{-.43f,2.3f,1.9f,.92f,.8f},{.24f,-2.21f,1.74f,.8f,.77f},
     {.29f,-.17f,1.52f,.9f,1.55f},{.49f,1.67f,.89f,.62f,1.2f},{1.25f,-.32f,.46f,.65f,1.96f}},
    {{-.9f,-1.43f,1.94f,1.f,1.6f},{-.68f,.65f,3.09f,1.42f,1.16f},{-.85f,2.22f,2.56f,1.02f,.81f},{.72f,-1.85f,1.f,.96f,.82f},
     {.53f,-.44f,2.1f,.77f,.82f},{1.f,.9f,1.91f,.6f,.79f},{.55f,1.9f,.78f,.69f,.69f}},
    {{-.76f,-2.1f,1.61f,1.f,.69f},{-.55f,-1.2f,2.6f,1.27f,.56f},{-.77f,-.14f,2.88f,1.22f,.64f},{-.32f,1.21f,2.08f,1.4f,.93f},
     {-.37f,2.45f,.8f,1.22f,.72f},{.84f,-1.34f,.94f,.81f,.86f},{1.09f,.2f,1.6f,.62f,.65f}},
    {{-1.2f,-2.08f,2.27f,.99f,1.12f},{-.72f,-.22f,1.63f,1.29f,.96f},{-1.22f,1.05f,2.43f,.86f,.71f},{-1.f,2.2f,2.14f,1.12f,.9f},
     {.4f,-1.5f,1.17f,.97f,1.48f},{.8f,.16f,.38f,.93f,1.06f},{.32f,1.62f,1.88f,.79f,1.12f}}
};
constexpr Dip Dips[Crags]={{-.14f,.12f,.08f,.13f},{.04f,-.12f,-.22f,.17f},{-.27f,-.25f,.1f,-.11f},{.025f,.34f,-.09f,-.21f},{-.08f,-.11f,.1f,.15f}};

// A joint between two tilted cuts. The lower face splays into the soil,
// the top loses chips on exposed edges and differential erosion cuts into
// the softer band between beds. Each corner has its own weathering depth.
inline void block(Mesh& mesh,Vec centre,Vec half,uint32_t seed,Kind type,int level)
{
    const bool crag=type==Kind::Crag,wall=type==Kind::Wall,rock=type==Kind::Boulder;
    const int sides=crag?6:(wall && level>0?4:8);
    const bool cut=crag && level<2;
    const bool toe=level<2 && (!wall || !level);
    const int rings=(wall?2:3)+(cut?3:0)+(toe?1:0);
    auto r=[seed](int i){return random01(seed,i);};
    const float seam=.39f+.39f*r(1),dipY=.44f*(r(2)-.5f),dipX=.39f*(r(3)-.5f);
    const float tint=.18f+.64f*r(4);
    const float lean=(r(5)-.5f)*(crag?.47f:wall?.14f:.41f);
    const float shear=(r(6)-.5f)*(crag?.38f:wall?.16f:.34f);
    const float tilt=wall?.28f:crag?.29f:.56f;
    const int start=int(mesh.points.size()),firstFace=int(mesh.faces.size());
    const bool mirror=crag && r(18)<.5f;
    mesh.points.resize(start+sides*rings);
    for(int i=0;i<sides;++i)
    {
        float u,side;
        if(rock)
        {
            // Fallen blocks have lost their corners unevenly.
            const float angle=Tau*(i+.34f*(r(10+i)-.5f)+r(23))/sides;
            u=std::cos(angle)*(.96f+.3f*r(i+39));
            side=std::sin(angle)*(.88f+.41f*r(i+57));
        }
        else if(crag)
        {
            // A six-sided section with two broad cleavage faces.
            const float sign=i<3?1.f:-1.f;
            const float inset=(i%3==2)?.17f*r(10+i):.37f+.74f*r(10+i);
            u=sign*(i%3==2?-1.f:i%3==1?1-inset:1.f);
            side=sign*(i%3==1?1.f:1-inset);
            if(mirror) side=-side;
        }
        else
        {
            // Clip the four corners of each hand-laid stone in the near mesh.
            const int k=sides==8?i/2:i;
            const float inset=sides==8?.19f+.38f*r(10+i):0.f;
            const bool trimX=i%2!=k%2;
            u=(k==0 || k==3?1.f:-1.f)*(trimX?1-inset:1);
            side=(k<2?1.f:-1.f)*(trimX?1:1-inset);
        }
        const float cap=1+tilt*(u*(r(8)-.5f)+side*(r(9)-.5f))+.09f*(r(i+61)-.5f);
        const float shoulder=cap-(crag?.36f:.57f)*(.36f+1.12f*r(23+i));
        for(int row=0;row<rings;++row)
        {
            float t=0,span=1,light=.77f;
            if(row==rings-1)
            {
                t=cap;
                span=wall?.91f:crag?.88f-.45f*r(51+i):.42f+.31f*r(51+i);
                light=1.f;
            }
            else if(row==rings-2 && !wall)
            {
                t=shoulder;
                span=crag?.86f+.22f*r(i+76):.73f+.41f*r(i+76);
                light=1.f;
            }
            else if(toe && row==1)
            {
                t=crag?-.49f+.19f*side+.12f*u-.17f*r(93+i):wall?-.24f-.49f*r(i+94):-.38f-.26f*r(i+94);
                span=crag?.98f+.34f*(r(i+61)-.5f):rock?.95f+.23f*r(103+i):1.f;
            }
            else if(cut && row>1)
            {
                // Two lips and a recessed seam. Leave the protected side intact.
                const float lip=std::clamp(seam+dipY*side+dipX*u+.09f*(r(i+31)-.5f),.16f,.88f);
                const float exposed=sat(.66f+.47f*u+(r(7)-.5f)*side+.53f*(r(43+i)-.5f));
                const float delta=(row-3)*(.055f+.052f*r(i+94));
                t=mix(-.16f,shoulder,lip+delta);
                const float groove=row==3?exposed:0;
                span=1.02f+.21f*(r(i+40+row*9)-.5f)-.31f*groove;
                light=.96f-.64f*groove;
            }
            else if(rock && level==2)
            {
                // Retain the widest part of the buried toe as the base.
                t=-.83f;
                span=.94f+.23f*r(103+i);
            }
            else
            {
                t=-1;
                span=crag?1.06f:wall?.9f:.67f;
            }
            const float x=u*span+lean*t+.072f*(r(i+131)-.5f);
            const float y=side*span+shear*t+.067f*(r(i+151)-.5f);
            mesh.points[start+row*sides+i]={centre+Vec{half.x*x,half.y*y,half.z*t},tint,light};
        }
    }
    for(int j=1;j<rings;++j) mesh.bridge(start+(j-1)*sides,start+j*sides,sides);
    mesh.cap(start,start+(rings-1)*sides,sides);
    if(mirror)
        for(int f=firstFace;f<int(mesh.faces.size());++f) std::swap(mesh.faces[f].a,mesh.faces[f].b);
}

inline void crag(Mesh& mesh,uint32_t seed,int variant,int level)
{
    const uint32_t fold=hash(seed+10); // Independent of the number of foreground fragments.
    for(const auto& b:Beds[variant])
    {
        const float base=-2.33f-.86f*std::max(0.f,b.x);
        const Vec centre{b.x,b.y,(b.top+base)*.5f};
        block(mesh,centre,{b.rx,b.ry,centre.z-base},seed++,Kind::Crag,level);
    }
    // Smaller pieces of the three front spurs have slipped downslope.
    if(level<2)
    {
        for(int i=4;i<7;++i)
        {
            const auto& b=Beds[variant][i];
            const float z=.69f*b.top-.6f;
            const Vec c{b.x+.72f*b.rx,b.y+.51f*b.ry*(2*random01(seed,i)-1),z};
            block(mesh,c,{.51f,.39f*b.ry,.92f},seed++,Kind::Boulder,level);
        }
    }
    const auto& dip=Dips[variant];
    for(auto& v:mesh.points)
    {
        const Vec p=v.p;
        const float q=p.z-.22f*p.y;
        const float f=2.f*noise(.7f*p.y,.66f*q,fold)-1;
        const float h=2.f*noise(.66f*p.x-.28f*q,.91f*p.y,fold+1)-1;
        v.p.x+=dip.x*p.z+dip.strike*p.y+.23f*f+.11f*h;
        v.p.y+=.13f*h-.06f*f;
        v.p.z+=.08f*f+.048f*h;
        v.p.y+=dip.y*p.z;
        v.p.z+=dip.grade*p.y-.22f*p.x;
    }
}

inline void boulder(Mesh& mesh,uint32_t seed,int variant,int level)
{
    constexpr Vec sizes[Boulders]={{.84f,.64f,.63f},{.98f,.53f,.36f},{.66f,.69f,.7f},{.8f,.53f,.54f}};
    const Vec s=sizes[variant];
    block(mesh,{0,0,s.z*.34f},s,seed,Kind::Boulder,level);
    const float a=variant%2?.16f:-.21f;
    const float b=variant/2?.29f:-.21f;
    for(auto& v:mesh.points)
    {
        const Vec p=v.p;
        v.p.x+=a*p.z+.12f*p.y;
        v.p.y+=b*p.z-.10f*p.x;
        v.p.z-=a*p.y+b*p.x*.34f;
    }
}

// The core closes gaps between the facing stones and alone carries the
// silhouette beyond the last transition. Nominal 4 m sections interlock
// by 8 cm so a small turn along a field boundary leaves no daylight.
inline void wall(Mesh& mesh,uint32_t seed,int level)
{
    const float scale=level==2?1.f:.75f;
    constexpr float extent=.5f*WallLength+.04f;
    for(int i=0;i<=4;++i)
    {
        const float y=(i*.5f-1.f)*extent;
        const float z=.99f+.095f*random01(seed,i);
        const float tone=level==2?.425f:.065f;
        for(float s:{1.f,-1.f})
        {
            const Point foot{{s*.343f*scale,y,-.32f},tone,.45f};
            const Point top{{s*.228f*scale,y,z*scale},tone,.74f};
            mesh.add(s>0?foot:top);
            mesh.add(s>0?top:foot);
        }
        if(i) mesh.bridge(4*i,4*(i-1),4);
    }
    mesh.cap(16,0,4);
    if(level==2) return;

    // Broad footings and increasingly small stones. Continuous displacement
    // of adjoining faces leaves the four courses bedded against one another.
    constexpr float beds[]={-.10f,.29f,.58f,.81f,1.03f};
    constexpr int count[]={6,8,9,14};
    const uint32_t key=seed;
    const auto core=mesh.points.size();
    for(int row=0;row<4;++row)
    {
        const float span=2*extent/count[row];
        float start=-extent;
        for(int i=1;i<=count[row];++i)
        {
            ++seed;
            const float end=(i+(i<count[row]?.69f*(random01(seed,1)-.5f):0))*span-extent;
            const float rise=row==3?.14f*(random01(seed,4)-.5f):0;
            const Vec pos{.038f*(random01(seed,7)-.5f),.5f*(start+end),.5f*(beds[row]+beds[row+1]+rise)};
            const Vec half{.34f-.039f*row+.061f*random01(seed,2),.527f*(end-start),.558f*(beds[row+1]-beds[row]+rise)};
            block(mesh,pos,half,seed,Kind::Wall,level);
            start=end;
        }
    }
    for(auto i=core;i<mesh.points.size();++i)
    {
        auto& p=mesh.points[i].p;
        const float bed=noise(2.7f*p.y,2.3f*p.z,key);
        const float chip=noise(3.1f*p.z,3.3f*p.y,key+1);
        p.x+=.081f*(chip-.5f);
        p.y+=.043f*(bed-.5f);
        p.z+=.135f*(bed-.5f)+.053f*(chip-.5f);
    }
}

// Project the mesh along a Fibonacci sphere of incident directions. Binning
// actual vertices lets narrow fissures occlude samples on their floor.
// One bit per direction is shared by all normals at a split vertex.
constexpr int Rays=32;
inline std::array<Vec,Rays> sky()
{
    std::array<Vec,Rays> result{};
    for(int i=0;i<Rays;++i)
    {
        const float z=1-(i+.5f)*(2.f/Rays);
        const float r=std::sqrt(1-z*z);
        result[i]={r*std::cos(i*2.39996f),r*std::sin(i*2.39996f),z};
    }
    return result;
}

inline std::vector<uint32_t> exposure(const Mesh& mesh,const std::array<Vec,Rays>& dirs)
{
    constexpr int Bins=32;
    std::vector<uint32_t> visible(mesh.points.size(),~uint32_t(0));
    std::vector<Vec> p(mesh.points.size());
    std::vector<int> next(p.size());
    float radius=.01f;
    for(const auto& v:mesh.points) radius=std::max(radius,v.p.dot(v.p));
    const float step=.49f*Bins/std::sqrt(radius);
    auto bin=[=](float x){return int(Bins*.5f+step*x);};
    for(int i=0;i<Rays;++i)
    {
        const auto d=dirs[i],u=cross(d,Up).unit(),v=cross(d,u);
        std::array<int,Bins*Bins> grid;
        grid.fill(-1);
        for(int j=0;j<int(p.size());++j)
        {
            const Vec q=mesh.points[j].p;
            p[j]={q.dot(u),q.dot(v),q.dot(d)};
            auto& head=grid[bin(p[j].x)+Bins*bin(p[j].y)];
            next[j]=head;
            head=j;
        }
        for(auto f:mesh.faces)
        {
            const auto a=p[f.a],b=p[f.c],c=p[f.b];
            const auto ab=b-a,ac=c-a,n=cross(ab,ac);
            if(n.z<=0) continue;
            const int xmin=bin(std::min({a.x,b.x,c.x})),xmax=bin(std::max({a.x,b.x,c.x}));
            const int ymin=bin(std::min({a.y,b.y,c.y})),ymax=bin(std::max({a.y,b.y,c.y}));
            for(int y=ymin;y<=ymax;++y) for(int x=xmin;x<=xmax;++x)
                for(int k=grid[y*Bins+x];k>=0;k=next[k])
                {
                    const Vec r=p[k]-a;
                    const float h=r.x*ac.y-r.y*ac.x,t=ab.x*r.y-ab.y*r.x;
                    if(h>=0 && t>=0 && h+t<=n.z && n.dot(r)<-.004f*n.z)
                        visible[k]&=~(1u<<i);
                }
        }
    }
    return visible;
}

template<class Add,class Triangle>
void emit(const Mesh& mesh,uint32_t seed,Add add,Triangle tri)
{
    const auto dirs=sky();
    const auto mask=exposure(mesh,dirs);
    // Cluster incident triangles by their normals before emitting indices.
    // Agree on broad planes without smoothing across the edges of a joint.
    struct Patch { Vec sum; int id; };
    std::vector<std::vector<Patch>> patches(mesh.points.size());
    auto faces=mesh.faces;
    auto group=[&](int point,Vec normal)
    {
        auto& list=patches[point];
        for(int i=0;i<int(list.size());++i)
        {
            if(list[i].sum.unit().dot(normal)<.86f) continue;
            list[i].sum=list[i].sum+normal;
            return i;
        }
        list.push_back({normal,0});
        return int(list.size())-1;
    };
    for(auto& f:faces)
    {
        const auto a=mesh.points[f.a].p;
        const Vec normal=cross(mesh.points[f.c].p-a,mesh.points[f.b].p-a).unit();
        f.a=group(f.a,normal);
        f.b=group(f.b,normal);
        f.c=group(f.c,normal);
    }
    for(int j=0;j<int(mesh.points.size());++j)
    {
        const auto& a=mesh.points[j];
        const Vec p=a.p;
        Vec avg{};
        for(const auto& patch:patches[j]) avg=avg+patch.sum;
        for(auto& patch:patches[j])
        {
            const auto n=(patch.sum.unit()+avg.unit()*.16f).unit();
            const auto t=cross(n,std::abs(n.z)<.86f ? Up : Vec{1,0,0}).unit();
            float visible=0,all=0;
            for(int i=0;i<Rays;++i)
            {
                const float w=sat(n.dot(dirs[i]));
                all+=w;
                if(mask[j]&(1u<<i)) visible+=w;
            }
            const float light=sat((.08f+.92f*visible/all)*a.light);
            const float stain=noise(p.y+1.3f*p.z,p.x-.56f*p.y,seed+67);
            const float lichen=light*sat(.26f+.55f*n.z+.8f*(stain-.5f));
            patch.id=add(Vertex{p,n,t,p.dot(t),p.dot(cross(n,t)),a.tint,light,lichen,sat(n.z)});
        }
    }
    for(std::size_t j=0;j<faces.size();++j)
    {
        const auto a=mesh.faces[j],f=faces[j];
        tri(patches[a.a][f.a].id,patches[a.b][f.b].id,patches[a.c][f.c].id);
    }
}
}

// Call add(vertex) for each unique corner. Pass its returned index to face
// in Unreal's clockwise winding. Slot ranges follow the order of Kind.
template<class Add,class Triangle>
void build(int slot,int level,Add add,Triangle face)
{
    using namespace Detail;
    if(slot<0 || slot>=Slots || level<0 || level>=Levels) return;
    const auto seed=hash(7564u+uint32_t(slot));
    Mesh mesh;
    const auto type=kind(slot);
    switch(type)
    {
        case Kind::Crag: crag(mesh,seed,slot,level); break;
        case Kind::Boulder: boulder(mesh,seed,slot-Crags,level); break;
        case Kind::Wall: wall(mesh,seed,level); break;
    }
    if(type!=Kind::Wall)
    {
        // Cut between the joints before warping the exposed beds. All
        // detail levels still evaluate the same field at shared corners.
        if(type==Kind::Crag && level==0)
        {
            mesh.weather(seed,0.f,true);
            mesh.weather(seed+17,.615f,true);
        }
        for(auto& v:mesh.points)
        {
            const Vec p=v.p;
            const float u=p.y+.43f*p.z-.15f*p.x,q=p.z-.22f*p.y+.34f*p.x;
            const float joint=1-std::abs(2*noise(1.7f*u,.9f*q,seed+301)-1);
            const float ledge=1-std::abs(2*noise(.93f*p.x,2.1f*q,seed+413)-1);
            const float chip=noise(2.24f*p.x+q,2.23f*u,seed+1131);
            v.p.x+=.17f*(joint-.7f)+.095f*(chip-.5f)-.088f*(ledge-.6f);
            v.p.y+=.105f*(ledge-.74f)-.13f*(chip-.5f);
            v.p.z+=.14f*(chip-.48f)+.115f*(joint-.67f);
            if(type==Kind::Crag)
            {
                const float cut=1.f-std::abs(2.f*noise(1.1f*p.y-.41f*p.x,2.17f*q,seed+453)-1);
                const float fissure=smooth((.42f-cut)*2.65f);
                v.p.x+=.088f*(joint-.7f)-.126f*fissure;
                v.p.y+=.068f*(ledge-.68f)+.064f*(cut-.7f);
                v.p.z+=.083f*(chip-.58f)-.084f*fissure;
                v.light*=1.f-.42f*fissure;
            }
        }
        if(level==0 && type==Kind::Boulder)
        {
            mesh.weather(seed,0.f);
            mesh.weather(seed+17,.52f);
        }
    }
    emit(mesh,seed,add,face);
}
}
