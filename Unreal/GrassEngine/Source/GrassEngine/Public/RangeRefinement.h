#pragma once
#include "RangeSurface.h"
#include <unordered_map>

namespace Valley::Mountain
{
// Fix the high points once, before processing sectors in parallel. A point
// near a sector boundary must affect the triangles on both sides equally.
struct Crests
{
    std::array<Vec,Sectors> peak{};
    int highest=0;
    uint32_t seed=0;
    float relief=1;

    Crests(const Range& range,uint32_t key,float scale):seed(key),relief(scale)
    {
        for(int i=0;i<Columns;++i)
        {
            Vec& p=peak[i/Surface::Wedges];
            const auto& profile=range.profiles[i].h;
            for(int j=0;j<=Depth;++j)
            {
                if(profile[j]<=p.z || range.radius[j]<range.radius.front()+840) continue;
                p=direction(i)*range.radius[j];
                p.z=profile[j];
            }
        }
        for(int i=1;i<Sectors;++i) if(peak[i].z>peak[highest].z) highest=i;
    }

    // Target edge length grows away from the crest. Abruptly cutting off
    // at a fixed distance can leave a thin band of very narrow triangles.
    bool split(Vec m,float squared) const
    {
        if(squared<4.f) return false;
        for(int i=0;i<Sectors;++i)
        {
            const Vec d=m-peak[i];
            if(std::abs(d.x)>680 || std::abs(d.y)>680) continue;
            const float r=std::sqrt(d.x*d.x+d.y*d.y);
            const float edge=i==highest?2.05f+.052f*r:5.5f+.102f*r;
            if(squared>sqr(edge+.93f*std::max(0.f,r-363.f))) return true;
        }
        return false;
    }
};

// The eligibility of an edge only depends on its endpoints. Splitting the
// longest eligible edge first keeps triangles well shaped. The shared cache
// belongs to one sector, so no locks are needed while building the range.
struct Crags
{
    const Crests& plan;
    Surface::Sector& tile;
    std::unordered_map<uint64_t,int> edges;
    Crags(const Crests& p,Surface::Sector& t) : plan(p),tile(t) {}

    struct Point { Vec p; int index; };

    template<class Append>
    Point bisect(Point a,Point b,Append& append)
    {
        const int lo=std::min(a.index,b.index),hi=std::max(a.index,b.index);
        const uint64_t key=(uint64_t(lo)<<32)|uint32_t(hi);
        Vec m=(a.p+b.p)*.5f;
        const auto found=edges.find(key);
        if(found!=edges.end())
        {
            m.z=tile.points[found->second].height;
            return {m,found->second};
        }
        if(a.p.x>b.p.x || (a.p.x==b.p.x && a.p.y>b.p.y)) std::swap(a,b);
        const Vec na=tile.points[a.index].normal(),nb=tile.points[b.index].normal();
        const Vec d=b.p-a.p;
        const float span=std::sqrt(d.x*d.x+d.y*d.y);
        const Vec u{d.x/span,d.y/span,0};
        const Vec ga=na*(-1.f/std::max(.22f,na.z)),gb=nb*(-1.f/std::max(.22f,nb.z));
        // A cubic Hermite midpoint softens long planar facets. Add a
        // progressively finer, inclined fracture along the local bedding.
        const float bend=std::clamp((ga-gb).dot(u)*.125f,-.17f,.17f);
        const float p=m.x+.31f*m.y,q=m.y-.31f*m.x;
        const float band=std::exp2(std::floor(std::log2(span)));
        const float gap=noise((p+.38f*m.z)/band,q/band,plan.seed+6738u);
        const float vein=std::abs(2*noise(p*.073f,q*.041f,plan.seed+6739u)-1);
        const float crack=(.19f*(gap-.5f)+.073f*(vein-.48f))*plan.relief;
        m.z+=span*(bend+crack);
        const Vec mean=(ga+gb)*.5f;
        const Vec gradient=mean+u*(.74f*(d.z/span-mean.dot(u)));
        const Vec n=Vec{-gradient.x,-gradient.y,1}.unit();
        const int mid=int(tile.points.size());
        tile.points.emplace_back(0,m.z,n);
        edges.emplace(key,mid);
        append(a.index,b.index,m.z,n);
        return {m,mid};
    }

    template<class Append,class Face>
    int refine(Point a,Point b,Point c,Append& append,Face& face)
    {
        const Point corners[3]={a,b,c};
        int edge=-1;
        float best=0;
        for(int i=0;i<3;++i)
        {
            const Vec x=corners[i].p,y=corners[(i+1)%3].p;
            const float d=dot2(x.x-y.x,x.y-y.y);
            if(d>best && plan.split((x+y)*.5f,d)) { edge=i; best=d; }
        }
        if(edge<0)
        {
            face(a.index,b.index,c.index);
            return 0;
        }
        a=corners[edge];
        b=corners[(edge+1)%3];
        c=corners[(edge+2)%3];
        const Point m=bisect(a,b,append);
        const int left=refine(a,m,c,append,face);
        const int right=refine(m,b,c,append,face);
        tile.splits.push_back({m.index,left,right,edge});
        return int(tile.splits.size());
    }

    template<class Index,class Read,class Append,class Face>
    void build(const Index* indices,int count,Read read,Append append,Face face)
    {
        // The transition to the nonuniform valley rim is outside every
        // summit footprint and retains its original ordering and topology.
        const int end=tile.columns[Surface::Wedges].triangle;
        for(int i=0;i<count;++i)
        {
            const int a=indices[3*i],b=indices[3*i+1],c=indices[3*i+2];
            if(i>=end) { face(a,b,c); continue; }
            const int root=refine({read(a),a},{read(b),b},{read(c),c},append,face);
            if(root) tile.roots.push_back({i,root});
        }
    }
};
}
