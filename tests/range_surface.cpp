#include "RangeSurface.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <limits>

using namespace Valley;
using namespace Valley::Mountain;

struct Exercise
{
    double maxHeight=0,maxNormal=0,maxCm=0;
    int hits=0;

    void probe(const Surface& ground,const Sample& a,const Sample& b,const Sample& c,
               double wa,double wb,double wc,bool centimetres=false)
    {
        auto coord=[&](float x)
        {
            return centimetres?x*100.f:double(x);
        };
        auto blend=[&](float Vec::*field)
        {
            return wa*coord(a.p.*field)+wb*coord(b.p.*field)+wc*coord(c.p.*field);
        };
        const double x=blend(&Vec::x),y=blend(&Vec::y),z=blend(&Vec::z);
        float height=0;
        Vec normal{};
        const bool found=centimetres?ground.sampleCentimetres(x,y,height,normal):ground.sample(x,y,height,normal);
        if(!found) std::fprintf(stderr,"miss %.16g %.16g %.16g\n",x,y,z);
        assert(found);
        assert(std::isfinite(height) && normal.z>0 && std::abs(normal.dot(normal)-1)<1.e-5f);
        ++hits;
        if(centimetres)
        {
            maxCm=std::max(maxCm,std::abs(height-z)*.01);
            assert(maxCm<.0005);
            if(wa>0 && wb>0 && wc>0)
            {
                Vec contact{};
                float floor=0;
                assert(ground.sampleCentimetres(x,y,floor,contact,SurfaceNormal::Geometric));
                assert(floor==height && contact.z>0);
                const Vec one=b.p*100.f-a.p*100.f,two=c.p*100.f-a.p*100.f;
                assert(std::abs(contact.dot(one.unit()))<.0001f);
                assert(std::abs(contact.dot(two.unit()))<.0001f);
            }
        }
        const Vec expected=(a.normal*float(wa)+b.normal*float(wb)+c.normal*float(wc)).unit();
        const Vec delta=normal-expected;
        if(!centimetres) maxHeight=std::max(maxHeight,std::abs(height-z));
        maxNormal=std::max(maxNormal,double(std::sqrt(delta.dot(delta))));
        assert(maxHeight<.0005 && maxNormal<.0003);
    }
};

// Follow one path through the stitch and up the slopes. Also scatter
// queries across all sectors so the second pass includes cold cache lines.
static void measure(const Surface& ground,double edge,bool random)
{
    constexpr int Count=65536;
    std::vector<Vec> path;
    path.reserve(Count);
    for(int i=0;i<Count;++i)
    {
        const double t=random?random01(i,48):double(i)/(Count-1);
        const float x=float(edge+(ground.last-edge)*t);
        const float y=x*(random?2*random01(i,49)-1:float(.88-.5*t));
        path.push_back(turn(random?i%4:0,x,y,0));
    }
    double sum=0;
    const auto began=std::chrono::steady_clock::now();
    for(const Vec& p:path)
    {
        Vec n{};
        float z=0;
        const bool found=ground.sampleCentimetres(p.x*100.f,p.y*100.f,z,n);
        assert(found);
        sum+=z+n.z;
    }
    const std::chrono::duration<double> elapsed=std::chrono::steady_clock::now()-began;
    assert(std::isfinite(sum));
    std::printf(" %s %.1f ns/query",random?"scattered":"walk",elapsed.count()*1.e9/Count);
}

static void verify(uint32_t seed,const World& w,const Range& r,bool dense)
{
    Surface ground(r);
    Exercise e;
    int faces=0;
    size_t bytes=sizeof(ground);
    float z=0;
    Vec n{};
    assert(!ground.sample(r.radius.front(),0,z,n));
    for(int k=0;k<Sectors;++k)
    {
        auto& tile=ground.sectors[k];
        tile.reserve((1+Columns/Sectors)*(dense?Depth+1:r.traverse?224:56)+w.mid+1);
        r.mesh(w,k,dense,[&](const Sample& s){tile.vertex(s);},
            [&](int a,int b,int c){tile.triangle(a,b,c);});
        bytes+=tile.points.capacity()*sizeof(Surface::Vertex)+tile.steps.capacity()*sizeof(uint16_t);
    }
    for(int k=0;k<Sectors;++k)
    {
        // The two samplers meet all along the edge, including its long,
        // decimated cells. Check points between vertices on both sides.
        const int half=int(r.border.size()/2);
        for(int i=k%2*half;i<k%2*half+half;++i)
        {
            const float u=mix(w.axis[r.border[i]],w.axis[r.border[i+1]],.375f);
            const Vec p=turn(k/2,w.axis.back(),u,0);
            const auto land=w.site(p.x,p.y);
            assert(ground.sample(p.x,p.y,z,n));
            assert(std::abs(z-land.land)<.0005f && n.dot(land.normal)>.99999f);
        }
        std::vector<Sample> v;
        r.mesh(w,k,dense,[&](const Sample& s){
            v.push_back(s);
            e.probe(ground,s,s,s,1,0,0);
            e.probe(ground,s,s,s,1,0,0,true);
        },[&](int i,int j,int q){
            const auto& a=v.at(i);
            const auto& b=v.at(j);
            const auto& c=v.at(q);
            // Dyadic barycentric weights keep corners and shared edges exact.
            const unsigned h=hash(++faces);
            const double x=(h%512+1)/1024.,y=((h>>16)%510+1)/1024.;
            e.probe(ground,a,b,c,x,y,1-x-y);
            e.probe(ground,a,b,c,.5,.5,0);
            e.probe(ground,a,b,c,.5,0,.5);
            e.probe(ground,a,b,c,0,.5,.5);
            e.probe(ground,a,b,c,.25,.25,.5,true);
            if(i<ground.sectors[k].border || (h&127u)==0)
            {
                e.probe(ground,a,b,c,.5,.5,0,true);
                e.probe(ground,a,b,c,.5,0,.5,true);
                e.probe(ground,a,b,c,0,.5,.5,true);
            }
        });
    }
    const double edge=w.axis.back(),end=r.radius.back();
    for(double sign:{-1.,1.})
    {
        assert(!ground.sample(0,sign*std::nextafter(edge,0.),z,n));
        assert(!ground.sampleCentimetres(0,sign*std::nextafter(double(w.axis.back()*100.f),0.),z,n));
        assert(!ground.sampleCentimetres(sign*(end*100+1),0,z,n));
        assert(!ground.sample(sign*std::nextafter(end,end+1.),0,z,n));
#if !defined(__FAST_MATH__)
        assert(!ground.sample(0,sign*std::numeric_limits<double>::infinity(),z,n));
        assert(!ground.sample(sign*std::numeric_limits<double>::quiet_NaN(),end,z,n));
#endif
        for(double x:{edge,double(r.radius.front()),end})
        {
            assert(ground.sample(sign*x,sign*x,z,n));
            assert(ground.sample(-sign*x,sign*x,z,n));
            assert(ground.sample(0,sign*x,z,n));
            assert(ground.sample(sign*x,0,z,n));
        }
    }
    std::printf("%u %s | %d faces, %d probes, %.3f MiB | max error %.6f m, %.7f normal, %.6f m after cm conversion\n",
        seed,dense?"Full":r.traverse?"Traverse":"Valley",faces,e.hits,bytes/1048576.,e.maxHeight,e.maxNormal,e.maxCm);
    measure(ground,edge,false);
    measure(ground,edge,true);
    std::printf("\n");
}

int main()
{
    World w;
    // Default, expanded highland shelf and a non-compacted rim.
    for(unsigned seed:{1337u,9000u,206u})
    {
        w.prepare(seed,seed==9000);
        for(int j=0;j<w.n;++j) w.sampleRow(j);
        w.weather();
        if(seed!=206) foothills(w);
        for(int j=0;j<w.n;++j) w.normalRow(j);
        Range r(w,seed==9000?1.55f:seed==206?.35f:1.f,seed==9000?1800.f:210.f);
        for(int i=0;i<Columns;++i) r.sample(w,i);
        std::vector<Column> filtered(Columns);
        for(int i=0;i<Columns;++i) r.filter(i,filtered[i]);
        r.profiles.swap(filtered);
        verify(seed,w,r,false);
        verify(seed,w,r,true);
        r.traverse=true;
        verify(seed,w,r,false);
    }
}
