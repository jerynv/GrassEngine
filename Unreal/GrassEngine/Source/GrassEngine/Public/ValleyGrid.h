#pragma once
#include <algorithm>
#include <cstdlib>

// Match the field's nonuniform grid near the river and in all four corners.
// On long strips, decimate only the short axis. This keeps the original
// ridgeline spacing and removes sub-metre columns several kilometres away.
namespace Valley::Grid
{
constexpr int Span=272, Channel=80, Tiles=6;
static_assert(Span%4==0 && Channel%4==0);

inline int stride(int lower)
{
    if(lower < -Span || lower >= Span) return 1;
    return lower < -Channel || lower >= Channel ? 4 : 2;
}

struct Patch
{
    int x0,y0,sx,sy,width,height,n;
    bool south,north,east,west;

    Patch(int side,int tile,bool compact) : n(side)
    {
        const int mid=side/2;
        const int extent=compact?Span:196,inner=compact?Channel:81;
        const int borders[]={0,mid-extent,mid-inner,mid,mid+inner,mid+extent,n-1};
        const int col=tile%Tiles,row=tile/Tiles;
        x0=borders[col];
        y0=borders[row];
        sx=compact && (row==0 || row==Tiles-1)?stride(x0-mid):1;
        sy=compact && (col==0 || col==Tiles-1)?stride(y0-mid):1;
        width=(borders[col+1]-x0)/sx+1;
        height=(borders[row+1]-y0)/sy+1;
        north=sx>1 && row==0;
        south=sx>1 && row==Tiles-1;
        east=sy>1 && col==0;
        west=sy>1 && col==Tiles-1;
    }
    int vertices() const
    {
        return width*height+(width-1)*(sx-1)+(height-1)*(sy-1);
    }

    template<class Vertex,class Triangle>
    void mesh(Vertex add,Triangle tri) const
    {
        for(int y=0;y<height;++y)
            for(int x=0;x<width;++x)
                add((y0+y*sy)*n+x0+x*sx);

        // Preserve the SW to NE diagonal of each cell. Split just the
        // triangle that touches the finer grid into a fan over its edge.
        int next=width*height;
        auto fan=[&](int a,int b,int apex,int start,int step,int count,bool reverse)
        {
            for(int k=1;k<=count;++k)
            {
                int at=b;
                if(k<count) { add(start+k*step); at=next++; }
                if(reverse) tri(apex,at,a); else tri(apex,a,at);
                a=at;
            }
        };
        for(int y=0;y<height-1;++y) for(int x=0;x<width-1;++x)
        {
            const int a=y*width+x,b=a+1,d=a+width,c=d+1;
            const int id=(y0+y*sy)*n+x0+x*sx;
            if(north && y==height-2) fan(d,c,a,id+n,1,sx,false);
            else if(west && x==0) fan(a,d,c,id,n,sy,false);
            else tri(a,d,c);
            if(south && y==0) fan(a,b,c,id,1,sx,true);
            else if(east && x==width-2) fan(b,c,a,id+1,n,sy,true);
            else tri(a,c,b);
        }
    }
};
}
