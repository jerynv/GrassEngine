// Sky coverage of the actual GrassEngine index buffers and two reference
// topologies. See compare_ranges.mjs for the command and source of MARTINI.
#include "MountainMesh.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <string>

using namespace Valley;
using namespace Valley::Mountain;
using Mesh=std::vector<Vec>;
constexpr int Width=2048;
// Four valley views and both ends of the demo's vertical travel at all
// four corners. Add local ground height at the corners before projecting.
constexpr Vec Eyes[]={{0,0,2},{-57,-112,54},{17,-80,62},{-36,-100,113},
                      {-155,-155,210},{155,-155,210},{155,155,210},{-155,155,210},
                      {-155,-155,.34f},{155,-155,.34f},{155,155,.34f},{-155,155,.34f}};

struct Skyline
{
    // Four 90 degree rectilinear views, each sampled at pixel centres.
    std::array<float,Width*4> pixels;
    Skyline() { pixels.fill(-1e6f); }

    static int face(Vec p)
    {
        if(std::abs(p.x)>std::abs(p.y)) return p.x>0?0:2;
        return p.y>0?1:3;
    }

    void edge(Vec a,Vec b,int side)
    {
        a=turn(4-side,a.x,a.y,a.z);
        b=turn(4-side,b.x,b.y,b.z);
        if(a.x<=0 || b.x<=0) return;
        const float fa=(Width*.5f)/a.x,fb=(Width*.5f)/b.x;
        float x=a.y*fa+Width*.5f, y=b.y*fb+Width*.5f;
        float h=a.z*fa, k=b.z*fb;
        if(x>y) { std::swap(x,y); std::swap(h,k); }
        const int first=std::max(int(std::ceil(x-.5f)),0);
        const int last=std::min(int(std::ceil(y-.5f)),Width);
        if(first>=last) return;
        const float slope=(k-h)/(y-x);
        for(int i=first;i<last;++i)
        {
            auto& high=pixels[side*Width+i];
            high=std::max(high,h+(i+.5f-x)*slope);
        }
    }

    void add(Vec a,Vec b)
    {
        // The meshes are entirely outside the valley. An edge can cross
        // one cube-face boundary, never two.
        const int sa=face(a),sb=face(b);
        edge(a,b,sa);
        if(sa!=sb) edge(a,b,sb);
    }

    void raster(Vec eye,const Mesh& triangles)
    {
        assert(triangles.size()%3==0);
        for(size_t i=0;i<triangles.size();i+=3)
        {
            const Vec a=triangles[i]-eye,b=triangles[i+1]-eye,c=triangles[i+2]-eye;
            add(a,b); add(b,c); add(c,a);
        }
        assert(*std::min_element(pixels.begin(),pixels.end())>-1e5f);
    }
};

Mesh production(const World& w,const Range& r,bool dense)
{
    Mesh m;
    for(int side=0;side<Sectors;++side)
    {
        std::vector<Vec> v;
        r.mesh(w,side,dense,[&](const Sample& s){v.push_back(s.p);},[&](int a,int b,int c){
            // Exclude the join to the walkable grid from every method.
            if(std::min({a,b,c})>int(r.border.size()/2)) m.insert(m.end(),{v[a],v[b],v[c]});
        });
    }
    return m;
}

// Nested regular square annuli. Spacing doubles at each level. Reuse
// the preceding level's border vertices when connecting the next ring.
// Sample the same filtered source as both irregular meshes.
Mesh rings(const Range& r,int n)
{
    Mesh mesh;
    const float inner=r.radius.front();
    const float invLog=Depth/std::log(Outer/inner);
    for(int face=0;face<4;++face)
    {
        std::vector<Vec> prev;
        float start=inner;
        for(int level=0;level<3;++level)
        {
            const float end=std::min(Outer,2*start);
            const float step=4*start/n;
            const int outer=int(std::round(end/step));
            for(int row=n/4+(level>0);row<=outer;++row)
            {
                const float distance=row==outer?end:(row*step);
                const float t=std::clamp(std::log(distance/inner)*invLog,0.f,float(Depth));
                const int a=std::min(Depth-1,int(t));
                std::vector<Vec> current;
                for(int i=-row;i<=row;++i)
                {
                    const float u=float(i)/row;
                    const float col=(u+1)*(.5f*Across)+face*Across;
                    const auto at=[&](int p){
                        const auto& h=r.profiles[p%Columns].h;
                        return mix(h[a],h[a+1],t-a);
                    };
                    const float z=mix(at(int(col)),at(int(col)+1),col-int(col));
                    current.push_back(turn(face,distance,u*distance,z));
                }
                if(!prev.empty())
                {
                    size_t a0=0,b0=0;
                    while(a0+1<prev.size() || b0+1<current.size())
                    {
                        const bool advance=b0+1==current.size() || (a0+1<prev.size() &&
                            (a0+1)*(current.size()-1)<=(b0+1)*(prev.size()-1));
                        mesh.insert(mesh.end(),{prev[a0],current[b0],advance?prev[a0+1]:current[b0+1]});
                        if(advance) ++a0; else ++b0;
                    }
                }
                prev.swap(current);
            }
            start=end;
        }
        assert(start==Outer);
    }
    return mesh;
}

static void exportMesh(const std::string& name,const Mesh& m)
{
    if(const char* folder=std::getenv("GRASS_GEOMETRY_DIR"))
    {
        static_assert(sizeof(Vec)==12);
        std::ofstream out(std::filesystem::path(folder)/(name+".bin"),std::ios::binary);
        out.write(reinterpret_cast<const char*>(m.data()),std::streamsize(m.size()*sizeof(Vec)));
        assert(out.good());
    }
}

struct Reference
{
    std::array<Skyline,std::size(Eyes)> dense;
    std::array<Vec,std::size(Eyes)> eyes;
    Reference(const World& w,const Mesh& m)
    {
        assert(m.size()==3*2*Columns*Depth);
        for(size_t k=0;k<dense.size();++k)
        {
            Vec p=Eyes[k];
            const auto site=w.site(p.x,p.y);
            const float ground=std::max(site.land,site.water);
            p.z=k<4?std::max(p.z,ground+2.f):p.z+ground;
            eyes[k]=p;
            dense[k].raster(p,m);
        }
    }

    void score(unsigned seed,const std::string& label,const Mesh& m) const
    {
        exportMesh(label,m);
        std::vector<float> error;
        for(size_t k=0;k<dense.size();++k)
        {
            Skyline probe;
            probe.raster(eyes[k],m);
            for(size_t i=0;i<probe.pixels.size();++i)
                error.push_back(std::abs(dense[k].pixels[i]-probe.pixels[i]));
        }
        std::sort(error.begin(),error.end());
        auto q=[&](double p){ return error[size_t(p*(error.size()-1))]; };
        std::printf("%u,%s,%zu,%.5f,%.5f,%.5f,%.5f,%.5f\n",seed,label.c_str(),m.size()/3,
                    q(.5),q(.95),q(.99),q(1),double(error.end()-std::upper_bound(error.begin(),error.end(),1.f))/error.size());
        std::fflush(stdout);
    }
};

Range profiles(const World& w,float scale,RockCache* cache=nullptr)
{
    Range r(w,scale);
    for(int i=0;i<Columns;++i) r.sample(w,i,cache);
    std::vector<Column> filtered(Columns);
    for(int i=0;i<Columns;++i) r.filter(i,filtered[i]);
    r.profiles.swap(filtered);
    return r;
}

int main(int argc,char** argv)
{
    // A single seed argument checks the shipped mesh without external tools.
    const bool heights=argc>=4 && std::string(argv[2])=="heights";
    assert(argc==2 || heights || argc==4);
    const auto seed=unsigned(std::stoul(argv[1]));
    World w;
    w.prepare(seed);
    for(int j=0;j<w.n;++j) w.sampleRow(j);
    w.weather();
    foothills(w);
    for(int j=0;j<w.n;++j) w.normalRow(j);
    if(heights)
    {
        // Match each simplified mesh against the complete surface at the
        // same height, sharing the unscaled rock field as in the sample.
        RockCache cache;
        for(int arg=3;arg<argc;++arg)
        {
            const int percent=std::stoi(argv[arg]);
            assert(percent>=35 && percent<=155);
            const Range r=profiles(w,percent/100.f,&cache);
            const Reference reference(w,production(w,r,true));
            reference.score(seed,std::to_string(percent),production(w,r,false));
        }
        return 0;
    }
    const Range r=profiles(w,1.f);
    static_assert(sizeof(r.radius)==(Depth+1)*sizeof(float));
    if(argc==4 && std::string(argv[2])=="source")
    {
        std::ofstream out(argv[3],std::ios::binary);
        out.write(reinterpret_cast<const char*>(r.radius.data()),sizeof(r.radius));
        for(const auto& column:r.profiles)
            out.write(reinterpret_cast<const char*>(column.h.data()),sizeof(column.h));
        assert(out.good());
        return 0;
    }
    const Mesh dense=production(w,r,true);
    const Reference reference(w,dense);
    if(argc==2)
    {
        reference.score(seed,"valley",production(w,r,false));
        return 0;
    }
    exportMesh("dense",dense);
    if(std::getenv("GRASS_GEOMETRY_DIR"))
    {
        Mesh ground;
        for(int i=0;i<Grid::Tiles*Grid::Tiles;++i)
        {
            std::vector<Vec> v;
            Grid::Patch(w.n,i,true).mesh([&](int id){
                v.push_back({w.axis[id%w.n],w.axis[id/w.n],w.terrain[id].land});
            },[&](int a,int b,int c){ground.insert(ground.end(),{v[a],v[b],v[c]});});
        }
        exportMesh("ground",ground);
    }
    std::printf("%u,dense,%zu,0,0,0,0,0\n",seed,dense.size()/3);
    reference.score(seed,"valley",production(w,r,false));
    for(int n:{128,192,200,256,384,512}) reference.score(seed,"rings-"+std::to_string(n),rings(r,n));
    std::ifstream in(argv[3],std::ios::binary);
    assert(in.good());
    for(std::string header;std::getline(in,header);)
    {
        const auto space=header.find(' ');
        const uint32_t length=std::stoul(header.substr(space+1));
        std::vector<uint32_t> indices(length);
        in.read(reinterpret_cast<char*>(indices.data()),length*sizeof(uint32_t));
        assert(in.good());
        Mesh mesh;
        mesh.reserve(indices.size());
        for(uint32_t q:indices)
        {
            const int i=int(q/(Depth+1)),j=int(q%(Depth+1));
            const Vec d=direction(i)*r.radius[j];
            mesh.push_back({d.x,d.y,r.profiles.at(i).h[j]});
        }
        reference.score(seed,header.substr(0,space),mesh);
    }
}
