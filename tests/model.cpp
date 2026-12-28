#include "GrassModel.h"
#include <cassert>
#include <vector>
#include <iostream>

using namespace GrassModel;
int main()
{
    const uint8_t mask[]={0,255,255,0};
    assert(density(nullptr,0,0,.5f,.5f)==1);
    assert(density(mask,2,2,-1,0)==0 && density(mask,2,2,1,0)==1);
    assert(density(mask,2,2,.7f,.5f)==.5f);
    assert(density(mask,2,2,1,1)==0 && density(mask,2,2,.25f,.75f)==1);
    assert(density(mask,1,2,0,.5f)==.5f && density(mask,1,1,.9f,.2f)==0);
    for (unsigned species: {0u,1u})
    {
        float prevArea=0;
        std::vector<Vec> roots;
        for(int l=0;l<4;l++)
        {
            std::vector<Vertex> v;
            int tris=0, rootCount=0;
            float area=0;
            buildPatch(l,species,[&](Vertex p) {
                assert(std::abs(p.normal.dot(p.normal)-1)<.001);
                assert(std::abs(p.tangent.dot(p.normal))<.001);
                assert(p.t>=0 && p.t<=1 && p.u>=0 && p.u<=1);
                if(p.t==0 && p.u==1)
                {
                    assert(!v.empty() && v.back().t==0 && v.back().u==0);
                    Vec center=(p.p+v.back().p)*.5f;
                    assert(std::abs(center.x-p.rootX)<1.e-4f && std::abs(center.y-p.rootY)<1.e-4f);
                    if(!l) roots.push_back(center);
                    Vec diff=center-roots.at(rootCount++);
                    assert(diff.dot(diff)<1.e-7f);
                }
                v.push_back(p);return int(v.size()-1);
            },[&](int a,int b,int c) {
                const Vec ab=v.at(b).p-v.at(a).p, ac=v.at(c).p-v.at(a).p;
                const auto n=cross(ab,ac);
                const float size=.5f*std::sqrt(n.dot(n));
                assert(std::isfinite(size) && size>.001f);
                area+=size; ++tris;
            });
            std::cout<<"variant "<<species<<" lod "<<l<<" vertices "<<v.size()
                <<" triangles "<<tris<<" surface cm2 "<<area<<'\n';
            assert(rootCount==Levels[l].blades);
            if(l>0) assert(area>prevArea*.86f && area<prevArea*1.10f);
            prevArea=area;
            constexpr int heads[]={80,16,0,0};
            assert(tris==Levels[l].blades*(2*Levels[l].segments-1)+(species==1?heads[l]:0));
        }
        for (int n=0;n<72;++n)
        {
            auto leaf=makeLeaf(n,species);
            float length=0;
            Vec prev=leaf.root;
            for (int j=1;j<=64;++j) {
                const Vec next=leafVertex(leaf,j/64.f,0,1).p;
                length+=std::sqrt((next-prev).dot(next-prev));
                prev=next;
            }
            assert(std::abs(length-leaf.length)<.01f);
        }
    }
    for(int count: {1,2,37,1009,12000,500000})
    {
        std::vector<Patch> result;
        scatter(count,2000,2000,1337,[&](int index,Patch p) {
            assert(index==int(result.size()) && std::abs(p.x)<2000 && std::abs(p.y)<2000);
            assert(p.spread>.9f && p.height>.55f && p.dry>=0 && p.dry<=1);
            result.push_back(p);
        });
        assert(result.size()==size_t(count));
        scatter(count,2000,2000,1337,[&](int index,Patch p) {
            const auto& first=result.at(index);
            assert(p.x==first.x && p.y==first.y && p.height==first.height && p.dry==first.dry);
        });
        scatter(count,2000,2000,318,[&](int index,Patch p) {
            assert(p.x!=result[index].x || p.y!=result[index].y);
        });
    }
    for (auto aspect: {0.000001f,1000000.f})
    {
        int n=0;
        scatter(973,1.f,aspect,777,[&](int index,Patch p) {
            assert(n++==index && std::abs(p.x)<1.f && std::abs(p.y)<aspect);
        });
        assert(n==973);
    }
    for (int hz: {30,60,120})
    {
        Vec trail=recover({0,0,0},{-80,0,0},50,.25f,0);
        for (int i=0;i<hz;++i) trail=recover(trail,{0,0,0},50,.25f,1.f/hz);
        assert(std::abs(trail.x-5.f)<.001f);
        assert(recover(trail,{210,0,0},50,.25f,.1f).x==0);
        assert(recover(trail,{20,0,0},50,0,.1f).x==0);
    }
    std::cout<<"Scatter, arc length, bounds, triangle area, nested roots and 30/60/120 Hz recovery passed.\n";
}
