#pragma once
#include "MountainModel.h"
#include <bitset>

namespace Valley::Mountain
{
// Each of the four sides of the valley subtends 90 degrees. Uniform spacing
// on the unit square makes each column a ray from the valley centre. Along
// each ray the samples grow in proportion to distance.
constexpr int Across=512, Depth=256, Columns=4*Across;
constexpr int Sectors=8;
constexpr float Outer=16384.f;

inline Vec turn(int face,float r,float u,float z)
{
    switch(face&3)
    {
        case 0: return {r,u,z};
        case 1: return {-u,r,z};
        case 2: return {-r,-u,z};
        default:return {u,-r,z};
    }
}

inline Vec direction(int i)
{
    return turn(i/Across,1.f,2.f*float(i%Across)/Across-1.f,0);
}

struct Sample
{
    Vec p,normal;
    float shelter,exposure;
    std::array<float,8> horizon{};
};

struct Column
{
    std::array<float,Depth+1> h;
    std::bitset<Depth+1> crest;
};

// Optional scratch space for interactive relief edits. Store the unscaled
// heights before blending the foot of the range into the valley. Each task
// owns whole columns, including their validity keys.
struct RockCache
{
    struct Row
    {
        uint32_t seed=0;
        float inner=0;
        std::array<float,Depth+1> height;
    };
    std::vector<Row> rows;
    RockCache() : rows(Columns) {}
};

struct Range
{
    static constexpr float ParallaxHeight=720.f;
    Divide geology;
    float viewHeight;
    // A traveller can see the back of any ridge. In that case keep a
    // height error envelope on both flanks instead of eliding hidden rows.
    bool traverse=false;
    bool highlands=false;
    std::vector<Column> profiles;
    std::vector<int> border;
    std::array<float,Depth+1> radius,blend,nearBias;
    explicit Range(const World& w,float scale=1.f,float maxHeight=210.f)
        : geology(w.river,scale),viewHeight(std::max(210.f,maxHeight)),profiles(Columns)
    {
        for(int i=0;i<w.n-1;i+=w.compactStrips?Grid::stride(i-w.mid):1) border.push_back(i);
        border.push_back(w.n-1);
        const float edge=w.axis.back(),start=edge+38.f;
        // Lowering the range leaves the valley walls at their original
        // height. A high bank in this column can hide a peak that is visible
        // from across the river. Relax only that bank's occlusion test,
        // in proportion to its contribution to the blended surface.
        const float extra=ParallaxHeight*std::max(0.f,Profiles[w.river.region].lift-geology.climate.lift);
        for(int j=0;j<=Depth;++j)
        {
            radius[j]=start*std::pow(Outer/start,float(j)/Depth);
            blend[j]=ramp(edge,edge+1160.f,radius[j]);
            nearBias[j]=extra*(1.f-blend[j])/radius[j];
        }
    }

    void sample(const World& w,int i,RockCache* cache=nullptr)
    {
        const Vec d=direction(i);
        const float edge=w.axis.back();
        const float low=w.site(d.x*edge,d.y*edge).land;
        auto& z=profiles[i].h;
        // The trough opens into low country to the south. Apply this to
        // the actual height samples, after the reusable bedrock cache.
        const float outlet=highlands?ramp(-.12f,-.87f,d.y)*ramp(1.17f,.245f,std::abs(d.x-.39f*d.y)):0;
        const float lift=geology.climate.lift*(1-.916f*outlet);
        auto* row=cache?&cache->rows[i]:nullptr;
        const bool reuse=row && row->seed==w.river.seed && row->inner==radius.front();
        for(int j=0;j<=Depth;++j)
        {
            const float r=radius[j];
            const float rock=reuse?row->height[j]:geology.bedrock(r*d.x,r*d.y);
            if(row && !reuse) row->height[j]=rock;
            const float bed=rock*lift;
            z[j]=mix(low,bed,blend[j]);
        }
        if(row && !reuse)
        {
            row->seed=w.river.seed;
            row->inner=radius.front();
        }
    }

    // Prevent a sharp ridge walking between successive depth samples from
    // leaving a regular comb of false horns. Filter the short axis of the
    // footprint and soften the largest residual in the radial direction.
    void filter(int i,Column& result) const
    {
        const auto& z=profiles[i].h;
        const auto& l=profiles[(i+Columns-1)%Columns].h;
        const auto& r=profiles[(i+1)%Columns].h;
        for(int j=0;j<=Depth;++j)
        {
            const int a=std::max(0,j-1),b=std::min(j+1,Depth);
            result.h[j]=.38f*z[j]+.21f*(l[j]+r[j])+.10f*(z[a]+z[b]);
        }

        // Look for a skyline from both ends of the supported eye interval.
        // A nearer ridge hides a sample most effectively from below, a farther
        // ridge from above. Only a local maximum that survives both tests can
        // be a crest. Extra height accounts for lateral parallax on steep
        // flanks. This margin is empirical, not a bound for arbitrary travel.
        constexpr float Margin=.0007f;
        const float high=viewHeight+ParallaxHeight*geology.climate.lift;
        const float low=-340.f*geology.climate.lift;
        const auto& h=result.h;
        std::bitset<Depth+1> candidate;
        float next=-1e6f,farMax=next;
        for(int j=Depth;j>=0;--j)
        {
            const float t=(h[j]-low)/radius[j];
            candidate[j]=t>=next && t>farMax-Margin;
            farMax=std::max(farMax,t);
            next=t;
        }
        float prev=-1e6f,nearMax=prev;
        result.crest.reset();
        for(int j=0;j<=Depth;++j)
        {
            const float t=(h[j]-high)/radius[j];
            if(candidate[j] && t>=prev && t>nearMax-Margin) result.crest[j]=true;
            nearMax=std::max(nearMax,t-nearBias[j]);
            prev=t;
        }
        auto band=result.crest;
        result.crest|=(band<<1)|(band>>1)|(band<<2)|(band>>2);
    }

    // Leave the crest and its shoulders at source resolution. Coarser
    // strips on reverse slopes keep the surface closed as the eye moves.
    struct Strip
    {
        int start,count;
        std::array<int,Depth+1> row;
    };
    void select(int i,Strip& strip,bool dense) const
    {
        const auto& z=profiles[i].h;
        if(dense)
        {
            strip.count=Depth+1;
            for(int j=0;j<=Depth;++j) strip.row[j]=j;
            return;
        }
        // A column can skip multiple nearly collinear samples while its
        // secant stays inside every intervening sample's error interval.
        const auto crest=profiles[i].crest | profiles[(i+1)%Columns].crest |
                        profiles[(i+Columns-1)%Columns].crest;
        // A ridge hidden from the riverbank may come into view above a cloud
        // inversion. Select for the whole flight envelope once, before the cut.
        const float eye=viewHeight>210.f?viewHeight+100.f:160.f;
        constexpr int MaxHidden=96;
        int base=0,trough=0;
        strip.count=1;
        strip.row[0]=0;
        float horizon=-10,lo=-1e6f,hi=1e6f,lowest=0;
        bool hidden=false;
        for(int j=1;j<=Depth;++j)
        {
            const float r=radius[j];
            const float angle=(z[j]-eye)/r;
            const bool reverse=!traverse && angle<horizon-.0034f;
            // A single chord across the back of two ridges can cut across
            // the sky when seen from the side. Keep the lowest apparent
            // point between them, plus an anchor just past a high lip if the
            // trough is far away. Adjacent strips may descend at different rates.
            if(j==base+1 || angle<lowest) { lowest=angle; trough=j; }
            if(hidden && j-base>6 && (!reverse || crest[j] || j-base>=MaxHidden || j==Depth))
            {
                if(trough>base+20 && z[base]-eye>radius[base]*(horizon-.018f))
                    strip.row[strip.count++]=base+5;
                if(trough>base+1 && trough<j-2) strip.row[strip.count++]=trough;
            }
            const float run=r-radius[base];
            const float slope=(z[j]-z[base])/run;
            if((hidden!=reverse || (!reverse && (slope<lo || slope>hi))) && j-1>base)
            {
                strip.row[strip.count++]=base=j-1;
                lo=-1e6f;
                hi=1e6f;
            }
            if(crest[j] || j-base>=(reverse?MaxHidden:traverse?5:10) || j==Depth)
            {
                strip.row[strip.count++]=base=j;
                lo=-1e6f;
                hi=1e6f;
            }
            else if(!reverse)
            {
                const float error=traverse?std::min(3.4f,.00033f*r):.00072f*(r-160.f);
                const float inv=1.f/(r-radius[base]);
                lo=std::max(lo,(z[j]-z[base]-error)*inv);
                hi=std::min(hi,(z[j]-z[base]+error)*inv);
            }
            horizon=std::max(horizon,angle);
            hidden=reverse;
        }
    }

    // The distance between rows grows geometrically. An offset expressed
    // as a fraction of radius therefore has the same fractional row and
    // column offsets for every point along a ray. Prepare these taps just
    // once per ray, including where a tap crosses a corner of the square.
    struct Tap { int col,row; float x,y; };
    static constexpr float Steps[]={.016f,.034f,.070f,.142f,.282f,.518f};
    using Stencil=std::array<std::array<Tap,std::size(Steps)>,8>;
    void stencil(int i,Stencil& taps) const
    {
        const Vec d=direction(i);
        const float m=.70710678f;
        const Vec dirs[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{m,m,0},{-m,m,0},{m,-m,0},{-m,-m,0}};
        const float rate=Depth/std::log(Outer/radius[0]);
        for(int k=0;k<8;++k) for(size_t t=0;t<std::size(Steps);++t)
        {
            const Vec pos=d+dirs[k]*Steps[t];
            const int face=std::abs(pos.x)>=std::abs(pos.y)?(pos.x>0?0:2):(pos.y>0?1:3);
            const Vec local=turn(4-face,pos.x,pos.y,0);
            const float col=.5f*Across*(1+local.y/local.x)+face*Across;
            const float row=std::log(local.x)*rate;
            const int a=int(col),b=int(std::floor(row));
            taps[k][t]={a%Columns,b,col-a,row-b};
        }
    }

    // Eight local horizon slopes supply broad directional shadows as the
    // sun moves. Reference the filtered source so topology cannot change
    // which ridge blocks the light. No shadow-map draw or per-frame march.
    void light(const Stencil& taps,int j,Sample& s) const
    {
        const float inv=1.f/radius[j];
        for(int k=0;k<8;++k)
        {
            float highest=0;
            for(size_t t=0;t<std::size(Steps);++t)
            {
                const auto& tap=taps[k][t];
                const int a=j+tap.row;
                if(a<0 || a>=Depth) continue;
                const auto& l=profiles[tap.col].h;
                const auto& r=profiles[(tap.col+1)%Columns].h;
                const float h=mix(mix(l[a],l[a+1],tap.y),mix(r[a],r[a+1],tap.y),tap.x);
                highest=std::max(highest,(h-s.p.z)/Steps[t]);
            }
            s.horizon[k]=sat(highest*inv*.5f);
        }
    }

    Sample vertex(int i,int j) const
    {
        const int l=(i+Columns-1)%Columns,h=(i+1)%Columns;
        const int before=std::max(j-1,0),after=std::min(j+1,Depth);
        const Vec d=direction(i);
        const auto& z=profiles[i].h;
        Vec radial=d*(radius[after]-radius[before]);
        radial.z=z[after]-z[before];
        Vec lateral=(direction(h)-direction(l))*radius[j];
        lateral.z=profiles[h].h[j]-profiles[l].h[j];
        const Vec normal=GrassModel::cross(radial,lateral).unit();
        // Signed deviation from the tangent at two radii. Removing the
        // tangent term is important at corners and on logarithmically spaced
        // rows, where even a perfectly planar surface has unequal neighbours.
        const Vec p{d.x*radius[j],d.y*radius[j],z[j]};
        auto cavity=[&](int di,int dj)
        {
            float residual=0;
            for(int sign:{-1,1})
            {
                const int side=(i+Columns+sign*di)%Columns;
                const Vec v=direction(side)*radius[j];
                residual+=normal.dot(Vec{v.x-p.x,v.y-p.y,profiles[side].h[j]-p.z});
                const int k=std::clamp(j+sign*dj,0,Depth);
                Vec dr=d*(radius[k]-radius[j]);
                dr.z=z[k]-p.z;
                residual+=normal.dot(dr)*.45f;
            }
            return residual/(radius[j]*(2.f*di/Across));
        };
        const float small=cavity(2,1),large=cavity(7,4);
        return {p,normal,sat(.48f+.36f*small+.24f*large),sat(.5f-.52f*large)};
    }

    // Adjacent strips can have different row counts. A monotone merge of
    // their row numbers triangulates the intervening wedge with no T-junctions.
    // Every shared edge of two sectors references the same source column.
    template<class AddVertex,class AddTriangle>
    void mesh(const World& w,int sector,bool dense,AddVertex emit,AddTriangle tri) const
    {
        static_assert(Sectors==8 && Across%2==0 && Depth%16==0);
        const int side=sector/2,first=sector*(Across/2),end=first+Across/2;
        const int count=int(border.size()/2);
        const int offset=sector%2?count:0;
        const float edge=w.axis.back();
        for(int k=0;k<=count;++k)
        {
            const Vec p=turn(side,edge,w.axis[border[offset+k]],0);
            const auto site=w.site(p.x,p.y);
            emit(Sample{{p.x,p.y,site.land},site.normal,.5f,.5f});
        }
        Strip strips[2];
        std::array<int,Across/2+1> inner;
        int next=count+1;
        for(int i=first;i<=end;++i)
        {
            Strip& b=strips[i&1];
            select(i%Columns,b,dense);
            inner[i-first]=b.start=next;
            Stencil taps;
            stencil(i%Columns,taps);
            for(int k=0;k<b.count;++k)
            {
                Sample samplePoint=vertex(i%Columns,b.row[k]);
                light(taps,b.row[k],samplePoint);
                emit(samplePoint);
            }
            next+=b.count;
            if(i==first) continue;
            const Strip& a=strips[1-(i&1)];
            int l=0,r=0;
            while(l+1<a.count || r+1<b.count)
            {
                bool advance=r+1==b.count || (l+1<a.count && a.row[l+1]<b.row[r+1]);
                if(l+1<a.count && r+1<b.count && a.row[l+1]==b.row[r+1])
                {
                    const auto& za=profiles[i-1].h;
                    const auto& zb=profiles[i%Columns].h;
                    advance=std::abs(za[a.row[l+1]]-zb[b.row[r]])<std::abs(za[a.row[l]]-zb[b.row[r+1]]);
                }
                tri(a.start+l,b.start+r,advance?a.start+l+1:b.start+r+1);
                if(advance) ++l;
                else ++r;
            }
        }
        // Match every original, nonuniform border vertex to the first row.
        int l=0,r=0;
        while(l<count || r<Across/2)
        {
            const float u=(2.f*float((first%Across)+r+1)/Across-1.f)*edge;
            if(r==Across/2 || (l<count && w.axis[border[offset+l+1]]<u))
            {
                tri(l,l+1,inner[r]);
                ++l;
            }
            else
            {
                tri(l,inner[r+1],inner[r]);
                ++r;
            }
        }
    }
};
}
