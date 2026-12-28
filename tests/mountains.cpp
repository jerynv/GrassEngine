#include "MountainMesh.h"
#include "MountainForest.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

using namespace Valley;
using namespace Valley::Mountain;

static void create(World& w,uint32_t seed)
{
    w.prepare(seed);
    for(int j=0;j<w.n;++j) w.sampleRow(j);
    w.weather();
    foothills(w);
    for(int j=0;j<w.n;++j) w.normalRow(j);
    w.succession();
    w.understory();
}

static void compare(const World& w,uint32_t seed)
{
    World original;
    original.generate(seed);
    assert(w.axis.back()==original.axis.back() && w.n==original.n && w.compactStrips);
    assert(w.plants.size()==original.plants.size() && w.count==original.count);
    for(size_t i=0;i<w.plants.size();++i)
    {
        const auto& a=original.plants[i];
        const auto& b=w.plants[i];
        assert(a.root.x==b.root.x && a.root.y==b.root.y && a.root.z==b.root.z);
        assert(b.root.z==w.site(b.root.x,b.root.y).land-(b.family==Stone?.21f*b.scale.z:0.f));
        assert(a.slot==b.slot && a.stage==b.stage && a.health==b.health && a.yaw==b.yaw);
    }
    const int limit=w.index(175)-w.mid+1;
    for(int i=-limit;i<=limit;++i) for(int j=-limit;j<=limit;++j)
    {
        const Cell& a=original.terrain[original.n*(original.mid+j)+original.mid+i];
        const Cell& b=w.terrain[w.n*(w.mid+j)+w.mid+i];
        assert(a.land==b.land && a.bank==b.bank && a.water==b.water && a.wet==b.wet);
        assert(a.shade==b.shade && a.cover==b.cover && a.canopy==b.canopy);
        assert(a.normal.x==b.normal.x && a.normal.y==b.normal.y && a.normal.z==b.normal.z);
    }
}

// Vertex positions, not just row counts, have to agree across sector and
// terrain boundaries. Weld by projected location and compare elevations.
struct Edges
{
    std::unordered_map<uint64_t,uint32_t> indices;
    std::vector<Vec> vertices;
    std::vector<uint64_t> edges;
    int add(Vec v)
    {
        uint32_t x,y;
        if(v.x==0) v.x=0;
        if(v.y==0) v.y=0;
        std::memcpy(&x,&v.x,4); std::memcpy(&y,&v.y,4);
        const auto pair=indices.emplace((uint64_t(x)<<32)|y,uint32_t(vertices.size()));
        if(pair.second) vertices.push_back(v);
        const uint32_t k=pair.first->second;
        assert(vertices[k].z==v.z);
        return int(k);
    }
    void edge(int a,int b)
    {
        edges.push_back((uint64_t(std::min(a,b))<<32) | uint32_t(std::max(a,b)));
    }
    void finish(const World& w,const Range& r)
    {
        // Seal both open loops with the exact segments the inner grid and
        // outer perimeter demand. Each undirected edge must then occur twice.
        for(int face=0;face<4;++face)
        {
            int previous=-1;
            for(int index:r.border)
            {
                const float u=w.axis[index];
                Vec v=turn(face,w.axis.back(),u,0);
                const int x=v.x==w.axis.back()?w.n-1:w.index(v.x);
                const int y=v.y==w.axis.back()?w.n-1:w.index(v.y);
                v.z=w.terrain[y*w.n+x].land;
                const int k=add(v);
                if(previous>=0) edge(previous,k);
                previous=k;
            }
        }
        int outer=0;
        std::sort(edges.begin(),edges.end());
        for(size_t i=0;i<edges.size();)
        {
            const uint64_t e=edges[i];
            size_t next=i+1;
            while(next<edges.size() && edges[next]==e) ++next;
            if(next-i==1)
            {
                for(const auto id:{uint32_t(e>>32),uint32_t(e)})
                {
                    const auto& p=vertices[id];
                    assert(std::abs(std::max(std::abs(p.x),std::abs(p.y))-Outer)<.01f);
                }
                ++outer;
            }
            else assert(next-i==2);
            i=next;
        }
        assert(outer==Columns);
    }
};

static int verify(const World& w,const Range& r,bool dense,bool weld)
{
    Edges e;
    int triangles=0;
    for(int sector=0;sector<Sectors;++sector)
    {
        std::vector<Vec> v;
        std::vector<int> ids;
        r.mesh(w,sector,dense,[&](const Sample& s){
            assert(std::isfinite(s.p.z) && std::abs(s.normal.dot(s.normal)-1)<1e-4f && s.normal.z>0);
            assert(s.shelter>=0 && s.shelter<=1 && s.exposure>=0 && s.exposure<=1);
            for(float sample:s.horizon) assert(sample>=0 && sample<=1);
            v.push_back(s.p);
            if(weld) ids.push_back(e.add(s.p));
        },[&](int a,int b,int c){
            assert(GrassModel::cross(v.at(b)-v.at(a),v.at(c)-v.at(a)).z<0);
            ++triangles;
            if(weld)
            {
                e.edge(ids[a],ids[b]);
                e.edge(ids[b],ids[c]);
                e.edge(ids[c],ids[a]);
            }
        });
    }
    if(weld) e.finish(w,r);
    return triangles;
}

// Build the actual triangle adjacency once. Water must traverse wet
// edges of this mesh even where a tile drops three of every four columns.
struct Ground
{
    std::vector<std::vector<int>> links;
    int triangles=0;
    void build(const World& w,const Range& r)
    {
        links.resize(w.terrain.size());
        std::vector<uint64_t> edges;
        auto connect=[&](int a,int b)
        {
            links[a].push_back(b);
            links[b].push_back(a);
            edges.push_back((uint64_t(std::min(a,b))<<32)|uint32_t(std::max(a,b)));
        };
        auto point=[&](int id)
        {
            return Vec{w.axis[id%w.n],w.axis[id/w.n],w.terrain[id].land};
        };
        for(int k=0;k<Grid::Tiles*Grid::Tiles;++k)
        {
            const Grid::Patch patch(w.n,k,true);
            std::vector<int> ids;
            patch.mesh([&](int id){ ids.push_back(id); },[&](int i,int j,int h){
                const int a=ids.at(i),b=ids.at(j),c=ids.at(h);
                const Vec p=point(a),q=point(b),t=point(c);
                assert(GrassModel::cross(q-p,t-p).z<0);
                const Vec v=p*.31f+q*.26f+t*.43f;
                const auto site=w.site(v.x,v.y);
                assert(std::abs(v.z-site.land)<.004f);
                assert(std::abs(site.water-(w.terrain[a].water*.31f+w.terrain[b].water*.26f+
                                             w.terrain[c].water*.43f))<.004f);
                connect(a,b); connect(b,c); connect(c,a);
                ++triangles;
            });
            assert(int(ids.size())==patch.vertices());
        }
        for(size_t k=1;k<r.border.size();++k)
        {
            const int a=r.border[k-1],b=r.border[k];
            const int edge=w.n-1;
            connect(a,b); connect(a+edge*w.n,b+edge*w.n);
            connect(a*w.n,b*w.n); connect(a*w.n+edge,b*w.n+edge);
        }
        std::sort(edges.begin(),edges.end());
        for(size_t i=0;i<edges.size();i+=2)
            assert(edges.at(i)==edges.at(i+1) && (!i || edges[i]!=edges[i-1]));
        std::printf("%d land triangles, triangle queries and all tile boundaries passed\n",triangles);
    }
    void water(const World& w) const
    {
        std::vector<uint8_t> visited(w.terrain.size());
        std::vector<int> queue={int(w.terrain.size()/2)};
        visited[queue.front()]=1;
        bool top=false,bottom=false;
        for(size_t n=0;n<queue.size();++n)
        {
            const int k=queue[n];
            if(k<w.n) bottom=true;
            if(k>=w.n*(w.n-1)) top=true;
            for(int i:links.at(k))
            {
                if(!visited[i] && w.terrain[i].land<w.terrain[i].water)
                {
                    visited[i]=1;
                    queue.push_back(i);
                }
            }
        }
        if(!top || !bottom) std::fprintf(stderr,"broken reach %d %d, river %u\n",int(top),int(bottom),w.river.seed);
        assert(top && bottom);
    }
};

int main(int argc,char** argv)
{
    const int extra=argc>1?std::atoi(argv[1]):0;
    constexpr uint32_t examples[]={1337,9000,17,1,0,2,5,12,206,0x80000000u,0x7fffffffu,0xffffffffu};
    int id=0;
    World w;
    Ground ground;
    RockCache cache;
    for(int j=-int(std::size(examples));j<extra;++j)
    {
        const uint32_t key=j<0?examples[id++]:hash(unsigned(j)+75123);
        create(w,key);
        if(j<0)
        {
            compare(w,key);
            int count=0;
            forestFloor(w,[&](int kind,const Individual& tree)
            {
                assert(kind>=0 && kind<StandTypes && tree.slot==StandSlots[kind]);
                assert(familyOf(tree.slot)==tree.family);
                const auto& p=tree.root;
                const auto groundAt=w.site(p.x,p.y);
                assert(std::abs(p.z-groundAt.land)<.0001f && groundAt.bank>=5);
                assert(std::max(std::abs(p.x),std::abs(p.y))>=163 && length(p.x,p.y)<1941);
                ++count;
            });
            assert(count>0 && count<100000);
        }
        Range r(w);
        if(ground.links.empty()) ground.build(w,r);
        ground.water(w);
        for(int i=0;i<Columns;++i) r.sample(w,i);
        if(j<0)
        {
            // Reuse a single cache through changes of seed, climate and
            // relief. The row at the foot must still meet the current basin.
            Range replay(w,1.f,1800.f);
            for(int i=0;i<Columns;++i)
            {
                replay.sample(w,i,&cache);
                assert(replay.profiles[i].h==r.profiles[i].h);
            }
            for(float scale:{.35f,.95f,1.05f,1.55f})
            {
                Range scaled(w,scale);
                for(int i=0;i<Columns;i+=17)
                {
                    scaled.sample(w,i);
                    const auto expected=scaled.profiles[i].h;
                    scaled.sample(w,i,&cache);
                    assert(scaled.profiles[i].h==expected);
                }
            }
            // Recompute the crest flags for the high observer using the
            // original samples, then check the silhouette along every strip.
            Range flight(w,1.f,1800.f);
            for(int i=0;i<Columns;++i) replay.filter(i,flight.profiles[i]);
            for(int i=0;i<Columns;++i)
            {
                Range::Strip strip;
                flight.select(i,strip,false);
                assert(strip.count>=2 && strip.count<=Depth+1);
                for(int q=1;q<strip.count;++q) assert(strip.row[q]>strip.row[q-1]);
                for(float eye:{0.f,970.f,1510.f,1800.f})
                {
                    const auto& h=flight.profiles[i].h;
                    const auto slope=[&](int k){ return (h[k]-eye)/flight.radius[k]; };
                    int crest=0;
                    for(int k=1;k<=Depth;++k) if(slope(k)>slope(crest)) crest=k;
                    assert(std::binary_search(strip.row.begin(),strip.row.begin()+strip.count,crest));
                }
            }
            if(key==1337) assert(verify(w,flight,false,true)<Columns*Depth);
        }
        std::vector<Column> filtered(Columns);
        for(int i=0;i<Columns;++i) r.filter(i,filtered[i]);
        r.profiles.swap(filtered);
        float peak=0;
        int crowns=0;
        for(int sector=0;sector<Sectors;++sector)
        {
            int n=0;
            forest(w,sector,[&](Crown c){
                assert(std::isfinite(c.p.z) && c.v>0 && c.v<1 && std::abs(c.normal.dot(c.normal)-1)<1e-4f);
                ++n;
            },[&](int a,int b,int c){
                assert(a>=0 && b>=0 && c>=0 && a<n && b<n && c<n);
                ++crowns;
            });
        }
        for(int i=0;i<Columns;++i)
        {
            Range::Strip s;
            r.select(i,s,false);
            assert(s.count>=2 && s.row[0]==0 && s.row[s.count-1]==Depth);
            for(int q=1;q<s.count;++q) assert(s.row[q]>s.row[q-1]);
            // The highest visible central sample and its two incident
            // segments must survive even where the reverse slope is sparse.
            const auto& h=r.profiles[i].h;
            int crest=0;
            for(int a=1;a<=Depth;++a)
                if(h[a]/r.radius[a]>h[crest]/r.radius[crest]) crest=a;
            for(int row=std::max(crest-1,0);row<=std::min(Depth,crest+1);++row)
                assert(std::binary_search(s.row.begin(),s.row.begin()+s.count,row));
            peak=std::max(peak,*std::max_element(h.begin(),h.end()));
        }
        const int compact=verify(w,r,false,key==1337 || key==12);
        if(key==1337)
        {
            const int dense=verify(w,r,true,true);
            assert(dense==Columns*(2*Depth+1)+4*(int(r.border.size())-1));
            assert(compact<dense/3);
            Range low(w,.5f);
            low.sample(w,0);
            assert(low.profiles[0].h[Depth]==filtered[0].h[Depth]*.5f);
            r.sample(w,0);
            assert(r.profiles[0].h==filtered[0].h);
        }
        assert(peak>800 && peak<6400 && crowns>0);
        assert(compact+crowns+ground.triangles<1173512);
        if(j<0) std::printf("%10u | %5.0f m | %6d rock, %5d timber triangles\n",key,peak,compact,crowns);
    }
    std::printf("PASS river connectivity, central ecology, profile simplification, winding, welds and replay, %d extra seeds\n",extra);
}
