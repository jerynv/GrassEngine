#include "FellRock.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <map>

namespace
{
using FellRock::Kind;
using FellRock::Vertex;
using GrassModel::Vec;
using GrassModel::cross;
using Tri=std::array<int,3>;
constexpr int Width=96;
using Mask=std::array<bool,Width*Width>;

struct Mesh
{
    std::vector<Vertex> points;
    std::vector<Tri> faces;
    Mesh(int slot,int level)
    {
        // An external builder may have allocated other vertices first.
        FellRock::build(slot,level,[&](Vertex p)
        {
            assert(std::isfinite(p.p.dot(p.p)) && std::isfinite(p.u) && std::isfinite(p.v));
            assert(std::abs(p.normal.dot(p.normal)-1)<1e-4f);
            assert(std::abs(p.tangent.dot(p.tangent)-1)<1e-4f);
            assert(std::abs(p.tangent.dot(p.normal))<1e-4f);
            for(float value:{p.tint,p.ambient,p.lichen,p.up}) assert(value>=0 && value<=1);
            points.push_back(p);
            return int(points.size())-1+37;
        },[&](int a,int b,int c){ faces.push_back({a-37,b-37,c-37}); });
    }

    bool matches(const Mesh& other) const
    {
        auto fields=[](const Vertex& v)
        {
            return std::array<float,15>{v.p.x,v.p.y,v.p.z,v.normal.x,v.normal.y,v.normal.z,
                v.tangent.x,v.tangent.y,v.tangent.z,v.u,v.v,v.tint,v.ambient,v.lichen,v.up};
        };
        if(points.size()!=other.points.size() || faces!=other.faces) return false;
        for(std::size_t i=0;i<points.size();++i)
            if(fields(points[i])!=fields(other.points[i])) return false;
        return true;
    }

    // A sharp crease duplicates normals, never positions. After welding those
    // corners, each edge must be traversed twice in opposite directions.
    void check(Kind kind,int level) const
    {
        assert(!points.empty() && !faces.empty());
        constexpr int budget[][3]={{5200,800,250},{340,80,48},{1900,600,48}};
        assert(int(faces.size())<=budget[int(kind)][level]);
        std::map<std::array<float,3>,int> ids;
        std::map<std::pair<int,int>,int> edges;
        std::vector<int> weld;
        float low=0,high=0,left=0,right=0,dark=1,bright=0;
        for(auto v:points)
        {
            const Vec p=v.p;
            const auto key=std::array<float,3>{p.x,p.y,p.z};
            weld.push_back(ids.emplace(key,int(ids.size())).first->second);
            low=std::min(low,p.z);
            high=std::max(high,p.z);
            left=std::min(left,p.y);
            right=std::max(right,p.y);
            dark=std::min(dark,v.ambient);
            bright=std::max(bright,v.ambient);
        }
        assert(low<-.1f && high>.3f && bright-dark>.13f);
        if(kind==Kind::Crag) assert(low< -2 && high>2.4f && right-left>5.f);
        if(kind==Kind::Wall) assert(left<-.5f*FellRock::WallLength && right>.5f*FellRock::WallLength);
        double volume=0;
        for(auto f:faces)
        {
            for(int i:f) assert(i>=0 && i<int(points.size()));
            const auto a=points[f[0]].p,b=points[f[1]].p,c=points[f[2]].p;
            const auto normal=cross(c-a,b-a);
            volume+=normal.dot(a)/6.;
            assert(normal.dot(normal)>1e-10f);
            for(int i=0;i<3;++i)
            {
                assert(points[f[i]].normal.dot(normal.unit())>.6f);
                ++edges[{weld[f[i]],weld[f[(i+1)%3]]}];
            }
        }
        assert(volume>.12);
        for(auto [key,n]:edges)
            assert(n==1 && edges.at({key.second,key.first})==1);
    }

    // Project the exposed silhouette at the same size before and after an
    // LOD change. Ignore the skirt below a representative slope.
    Mask silhouette(Kind kind,int view) const
    {
        const float angle=view*2.399963f;
        const float c=std::cos(angle),s=std::sin(angle);
        const float scale=Width/(kind==Kind::Crag?11.f:kind==Kind::Wall?5.1f:3.6f);
        const Vec h=Vec{-s,c,0}*scale;
        const Vec v=Vec{-.14f*(view%7)*c,-.14f*(view%7)*s,1}.unit()*scale;
        std::vector<Vec> projected;
        for(auto& p:points)
            projected.push_back({Width*.5f+p.p.dot(h),Width*.5f+p.p.dot(v),
                                 p.p.z+(kind==Kind::Crag?.62f*p.p.x:0)});
        Mask pixels{};
        for(auto f:faces)
        {
            const auto a=projected[f[0]],b=projected[f[1]],d=projected[f[2]];
            const auto ab=b-a,ad=d-a;
            const float det=cross(ab,ad).z;
            if(std::abs(det)<1e-6f) continue;
            const int x0=std::max(0,int(std::min({a.x,b.x,d.x}))),x1=std::min(Width-1,int(std::max({a.x,b.x,d.x})));
            const int y0=std::max(0,int(std::min({a.y,b.y,d.y}))),y1=std::min(Width-1,int(std::max({a.y,b.y,d.y})));
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x)
            {
                const Vec r{x+.5f-a.x,y+.5f-a.y,0};
                const float u=cross(r,ad).z/det,t=cross(ab,r).z/det;
                if(u>=0 && t>=0 && u+t<=1 && a.z+ab.z*u+ad.z*t>=0) pixels[y*Width+x]=true;
            }
        }
        return pixels;
    }
};
}

int main()
{
    using namespace FellRock;
    float minimum[]={1.f,1.f};
    for(int slot=0;slot<Slots;++slot)
    {
        const auto type=kind(slot);
        const Mesh meshes[]={Mesh(slot,0),Mesh(slot,1),Mesh(slot,2)};
        static_assert(std::size(meshes)==Levels);
        for(int level=0;level<Levels;++level)
        {
            meshes[level].check(type,level);
            assert(meshes[level].matches(Mesh(slot,level)));
        }
        for(int view=0;view<15;++view)
        {
            Mask before=meshes[0].silhouette(type,view);
            for(int level=1;level<Levels;++level)
            {
                const Mask after=meshes[level].silhouette(type,view);
                int shared=0,both=0;
                for(std::size_t i=0;i<before.size();++i)
                {
                    shared+=before[i] && after[i];
                    both+=before[i] || after[i];
                }
                assert(both>0);
                const float overlap=float(shared)/both;
                minimum[level-1]=std::min(minimum[level-1],overlap);
                assert(overlap>(level==1?.92f:.88f));
                before=after;
            }
        }
    }
    assert(Mesh(-1,0).points.empty() && Mesh(Slots,0).points.empty());
    assert(Mesh(0,-1).points.empty() && Mesh(0,Levels).points.empty());
    std::printf("Fell rock: %d meshes, lowest silhouette overlap %.3f / %.3f\n",Slots*Levels,minimum[0],minimum[1]);
}
