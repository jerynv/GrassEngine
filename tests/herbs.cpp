#include "HerbModel.h"
#include <cassert>
#include <cstdio>

int main()
{
    for(int i=Valley::Daisy;i<Valley::Stone;++i)
    {
        const auto f=Valley::Family(i);
        int previous=1000000;
        std::printf("specimen %02d",i);
        for(int level=0;level<3;++level)
        {
            std::vector<Flora::Vertex> points;
            int faces=0;
            HerbModel::build(f,GrassModel::hash(7717u+Valley::HerbSlot+i-Valley::Daisy),level,
                [&](const Flora::Vertex& p)
                {
                    assert(std::abs(p.normal.dot(p.normal)-1)<.0001f);
                    assert(std::abs(p.tangent.dot(p.tangent)-1)<.0001f);
                    assert(std::abs(p.normal.dot(p.tangent))<.00001f);
                    assert(std::abs(p.p.x)<100 && std::abs(p.p.y)<100 && p.p.z>=-7 && p.p.z<180);
                    assert(p.ambient>0 && p.ambient<=1 && p.sway>=0 && p.sway<=1);
                    points.push_back(p);
                    return int(points.size())-1;
                },[&](int a,int b,int c,bool foliage)
                {
                    assert(!foliage);
                    const auto aa=points.at(a).p,bb=points.at(b).p,cc=points.at(c).p;
                    const auto n=GrassModel::cross(bb-aa,cc-aa);
                    assert(n.dot(n)>.0000001f);
                    ++faces;
                });
            assert(faces<previous && faces>0);
            previous=faces;
            std::printf("  %4d",faces);
        }
        std::puts("");
    }
}
