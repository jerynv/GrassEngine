#pragma once
#include "MountainMesh.h"

namespace Valley::Mountain
{
// An index over the triangles emitted by Range::mesh. Store one radial
// coordinate per vertex and one short per triangle. The irregular row along
// the basin edge has a fixed radius and stores its lateral coordinate instead.
struct Surface
{
    static constexpr int Wedges=Columns/Sectors;
    static_assert(Wedges==Across/2 && Depth<32768);

    struct Vertex
    {
        float coordinate,height;
        int16_t nx,ny;

        Vertex(float at,float z,Vec n) : coordinate(at),height(z)
        {
            // Upper half of the octahedron. Even almost vertical normals
            // retain a positive z when the two components round outwards.
            const float scale=32767.f/(std::abs(n.x)+std::abs(n.y)+n.z);
            nx=int16_t(std::round(n.x*scale));
            ny=int16_t(std::round(n.y*scale));
        }
        Vec normal() const
        {
            return Vec{float(nx),float(ny),float(std::max(1,32767-std::abs(nx)-std::abs(ny)))}.unit();
        }
    };

    struct Sector
    {
        // Each wedge joins two columns. Its successive triangles advance
        // one endpoint of the joining edge by exactly one vertex. Thus at
        // triangle i, the other offset is just i minus the recorded offset.
        struct Start { int vertex,triangle; };
        std::array<Start,Wedges+1> columns{};
        std::vector<Vertex> points;
        std::vector<uint16_t> steps;
        // Only the small set of refined faces need a tree. Child numbers
        // are one-based, with zero denoting a final triangle.
        struct Split { int mid,left,right,edge; };
        struct Root { int face,split; };
        std::vector<Split> splits;
        std::vector<Root> roots;
        int number=0,border=0,count=0;
        float edge=0;

        void reserve(int estimate)
        {
            points.reserve(estimate);
            steps.reserve(2*estimate);
        }

        void vertex(const Sample& s)
        {
            const Vec p=turn(4-number/2,s.p.x,s.p.y,s.p.z);
            const bool rim=int(points.size())<border;
            if(rim) edge=p.x;
            points.emplace_back(rim?p.y:p.x,p.z,s.normal);
        }

        void triangle(int a,int b,int c)
        {
            if(a<border)
            {
                // Last strip, between the nonuniform rim and row zero.
                // The current endpoints are a and c. b is the new endpoint.
                if(a==0 && c==border) columns[count].triangle=int(steps.size());
                steps.push_back(uint16_t(2*a+(b==a+1)));
                return;
            }
            if(!count || a==columns[count].vertex)
            {
                columns[count++]={a,int(steps.size())};
                columns[count].vertex=b;
            }
            steps.push_back(uint16_t(2*(a-columns[count-1].vertex)+(c==a+1)));
        }

        struct Point { double r,u; int id; };
        struct Front { Point a,b; };
        Point point(int column,int offset,float scale) const
        {
#if defined(__clang__) && defined(__FAST_MATH__)
#pragma clang fp reassociate(off)
#endif
            const int id=columns[column].vertex+offset;
            const float r=points[id].coordinate;
            // Round r * slope as Range::vertex does before scaling to cm.
            // Reassociating these products can move the edge of a thin face.
            const float slope=float(column-(number%2?0:Wedges))/Wedges;
            return {r*scale,r*slope*scale,id};
        }
        static double side(Point a,Point b,double r,double u)
        {
            return (b.u-a.u)*(r-a.r)-(b.r-a.r)*(u-a.u);
        }

        // The three corners are in the order used by Range::mesh. Bisect
        // the same edge as the renderer, in the caller's coordinate units.
        // Keep XY in double precision throughout the descent.
        void descend(int face,double r,double u,Point& a,Point& b,Point& c) const
        {
            if(roots.empty() || face<roots.front().face || face>roots.back().face) return;
            const auto root=std::lower_bound(roots.begin(),roots.end(),face,
                [](Root item,int id){return item.face<id;});
            if(root->face!=face) return;
            int link=root->split;
            while(link)
            {
                const Split split=splits[link-1];
                const Point p[3]={a,b,c};
                a=p[split.edge];
                b=p[(split.edge+1)%3];
                c=p[(split.edge+2)%3];
                const Point m{.5*(a.r+b.r),.5*(a.u+b.u),split.mid};
                // side is positive for clockwise triangles in (r,u).
                const bool left=side(m,c,r,u)>=0;
                if(left) b=m; else a=m;
                link=left?split.left:split.right;
            }
        }

        bool intersect(int wedge,double r,double u,float scale,float& height,Vec& normal,SurfaceNormal mode) const
        {
            const bool join=wedge==Wedges;
            const int start=columns[wedge].triangle;
            auto rim=[&](int i){return Point{edge*scale,points[i].coordinate*scale,i};};
            auto front=[&](int index)
            {
                const int l=steps[index]>>1;
                const int h=index-start-l;
                return join?Front{point(h,0,scale),rim(l)}:
                            Front{point(wedge,l,scale),point(wedge+1,h,scale)};
            };
            // Along every ray through the wedge the spanning edges occur
            // in mesh order. At the join they are ordered along the rim.
            int lo=start,hi=join?int(steps.size()):columns[wedge+1].triangle;
            while(hi-lo>1)
            {
                const int mid=(lo+hi)/2;
                const auto f=front(mid);
                if(side(f.a,f.b,r,u)>=0) lo=mid;
                else hi=mid;
            }
            auto f=front(lo);
            const int l=steps[lo]>>1,h=lo-start-l;
            const bool left=steps[lo]&1;
            Point c=join?(left?rim(l+1):point(h+1,0,scale)):
                               (left?point(wedge,l+1,scale):point(wedge+1,h+1,scale));
            if(!join) descend(lo,r,u,f.a,f.b,c);
            const double wa=side(f.b,c,r,u),wb=side(c,f.a,r,u),wc=side(f.a,f.b,r,u);
            if(std::min({wa,wb,wc}) < -1.e-8*scale*scale) return false;
            const Vertex& a=points[f.a.id];
            const Vertex& b=points[f.b.id];
            const Vertex& d=points[c.id];
            const double inv=1./(wa+wb+wc);
            // These are the three displayed vertex heights. Reuse the
            // rounded products for slope as well as barycentric height.
            const double za=a.height*scale,zb=b.height*scale,zc=d.height*scale;
            height=float((wa*za+wb*zb+wc*zc)*inv);
            if(mode==SurfaceNormal::Geometric)
            {
                // Subtract in local sector coordinates before rotating, so
                // a short edge retains its precision even 16 km from home.
                const Vec ab{float(f.b.r-f.a.r),float(f.b.u-f.a.u),float(zb-za)};
                const Vec ac{float(c.r-f.a.r),float(c.u-f.a.u),float(zc-za)};
                const Vec n=faceNormal(ab,ac);
                normal=turn(number/2,n.x,n.y,n.z);
            }
            else normal=(a.normal()*float(wa*inv)+b.normal()*float(wb*inv)+d.normal()*float(wc*inv)).unit();
            return true;
        }
    };

    std::array<Sector,Sectors> sectors;
    float first,last;
    explicit Surface(const Range& r) : first(r.radius.front()),last(r.radius.back())
    {
        for(int i=0;i<Sectors;++i)
        {
            sectors[i].number=i;
            sectors[i].border=int(r.border.size()/2)+1;
        }
    }

    // Local metres in the generator, local centimetres in the Unreal mesh.
    bool sample(double x,double y,float& height,Vec& normal) const
    {
        return lookup(x,y,1.f,height,normal,SurfaceNormal::Smooth);
    }

    // Match float(p * 100) on each vertex before interpolation. Rounding
    // only the final height can move a point on a steep face by centimetres.
    bool sampleCentimetres(double x,double y,float& height,Vec& normal,
                           SurfaceNormal mode=SurfaceNormal::Smooth) const
    {
        return lookup(x,y,100.f,height,normal,mode);
    }

private:
    bool lookup(double x,double y,float scale,float& height,Vec& normal,SurfaceNormal mode) const
    {
        if(!std::isfinite(x) || !std::isfinite(y)) return false;
        const bool eastWest=std::abs(x)>=std::abs(y);
        const int face=eastWest?(x>=0?0:2):(y>=0?1:3);
        const double r=std::max(std::abs(x),std::abs(y));
        const double u=eastWest?(x>=0?y:-y):(y>=0?-x:x);
        const Sector& tile=sectors[face*2+(u>=0)];
        if(tile.count!=Wedges || r<tile.edge*scale || r>last*scale) return false;
        if(r<first*scale) return tile.intersect(Wedges,r,u,scale,height,normal,mode);
        const double col=(u<0?Wedges:0)+u/r*Wedges;
        const int k=std::clamp(int(col),0,Wedges-1);
        if(tile.intersect(k,r,u,scale,height,normal,mode)) return true;
        // A rounded vertex can lie just across the ideal radial boundary.
        const int next=col-k<.5?k-1:k+1;
        return next>=0 && next<Wedges && tile.intersect(next,r,u,scale,height,normal,mode);
    }
};
}
