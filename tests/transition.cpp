#include "GrassModel.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <set>
#include <vector>

namespace {
using namespace GrassModel;

struct PatchData {
    std::vector<Vertex> vertices;
    std::vector<std::array<int,3>> faces;
    PatchData(int level,unsigned kind)
    {
        buildPatch(level,kind,[this](Vertex v) {
            vertices.push_back(v);
            return int(vertices.size()-1);
        },[this](int a,int b,int c){faces.push_back({a,b,c});});
    }
};
using Point=std::array<float,14>;
using Surface=std::multiset<std::array<Point,3>>;

Surface surface(const PatchData& m,bool target)
{
    Surface result;
    for(auto face:m.faces)
    {
        std::array<Point,3> corners;
        for(int k=0;k<3;k++)
        {
            const auto& v=m.vertices[face[k]];
            const Vec p=target?v.parent:v.p,n=target?v.parentNormal:v.normal;
            const float u=target?v.parentU:v.u,t=target?v.parentT:v.t;
            corners[k]={p.x,p.y,p.z,u,t,n.x,n.y,n.z,v.rootX,v.rootY,v.tint,v.phase,v.length,v.seed};
        }
        auto merged=[&](int a,int b) {
            for(int i=0;i<3;++i)if(corners[a][i]!=corners[b][i])return false;
            return true;
        };
        if(merged(0,1)||merged(0,2)||merged(1,2)){assert(target);continue;}
        result.insert(corners);
    }
    return result;
}

float area(const PatchData& m,float t)
{
    auto point=[&](int i) {
        const auto& v=m.vertices[i];
        return v.p+(v.parent-v.p)*t;
    };
    float sum=0;
    for(auto f:m.faces)
    {
        const auto p=point(f[0]);
        const auto n=cross(point(f[1])-p,point(f[2])-p);
        sum+=.5f*std::sqrt(n.dot(n));
    }
    return sum;
}
}
int main()
{
    for(unsigned kind:{0u,1u})for(int i=0;i<LevelCount;i++)
    {
        const PatchData a(i,kind),b(std::min(i+1,LevelCount-1),kind);
        const auto next=surface(b,false);
        assert(surface(a,true)==next);
        for(const auto& v:a.vertices)
        {
            assert(v.nextScreen==(i+1<LevelCount?Levels[i+1].screen:0.f));
            assert(v.parentU>=0&&v.parentU<=1&&v.parentT>=0&&v.parentT<=1);
            if(v.t==0)
            {
                // The analytic arc can round a few ulps away from the intended
                // depth. Match the one-micron root tolerance in model.cpp, but
                // still require exact continuity between both representations.
                assert(std::abs(v.p.z+1.25f)<1.e-4f);
                assert(v.parent.z==v.p.z && v.parentT==0.f);
            }
        }
        const float start=area(a,0),finish=area(b,0);
        float largest=0,smallest=2;
        for(int j=0;j<=100;j++)
        {
            const float t=j*.01f;
            const float ratio=area(a,t)/mix(start,finish,t);
            assert(std::isfinite(ratio));
            largest=std::max(ratio,largest);
            smallest=std::min(ratio,smallest);
        }
        std::printf("%s level %d to %zu triangles, area ratio %.3f..%.3f\n",
                    kind?"Fescue":"Sward",i,next.size(),smallest,largest);
        assert(smallest>.8f&&largest<1.2f);
    }
    std::puts("PASS all non-degenerate triangle positions, shading coordinates, pigment, normals, winding and roots at handoff");
}
