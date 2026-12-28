#include "CloudForm.h"
#include <cassert>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>

using namespace GrassCloud;

// Cloud Lab ca81df1, seed 18. The moment checks axis order and placement
// in addition to the smooth distance field and the count of occupied voxels.
struct Census { uint64_t mass,inside,moment; };
constexpr Census expected[]={
    {14536725, 51525, 7342337266607}, {24493065, 89571,12394182999445},
    {16783891, 37978, 9377259736105}, {22127926, 39442,10944496155528},
    {43378772,152582,25341165483658}, {36917424,114025,18057646124027},
    {30881283,113458,15823527594874}, {39873478,127266,21238745921820}
};

static void verify(int kind)
{
    const auto a=build(kind,18);
    assert(a.data.size()==112*80*112);
    constexpr std::array<float,3> offset={.39816198f,.60339868f,.526276f};
    assert(a.offset==offset);
    Census got{};
    for(size_t i=0;i<a.data.size();++i)
    {
        const auto b=a.data[i];
        got.mass+=b;
        got.inside+=(b>127);
        got.moment+=(i+1)*b;
    }
    const auto reference=expected[kind];
    assert(got.mass==reference.mass && got.inside==reference.inside && got.moment==reference.moment);

    for(uint32_t seed:{0u,0x7fffffffu,0x80000000u,0xffffffffu})
    {
        const auto b=build(kind,seed);
        assert(a.data!=b.data && a.offset!=b.offset);
        const auto replay=build(kind,seed);
        assert(replay.data==b.data && replay.offset==b.offset);
    }
}

// One seed per file. The external comparison consumes the eight fields
// in recipe order and checks the float uniforms and voxel values separately.
static int samples(const char* input,const char* path)
{
    uint32_t seed=0;
    const char* end=input+std::strlen(input);
    const auto parsed=std::from_chars(input,end,seed);
    if(parsed.ec!=std::errc() || parsed.ptr!=end) return 2;
    std::ofstream file(path,std::ios::binary);
    if(!file) return 1;
    using Clock=std::chrono::steady_clock;
    for(int i=0;i<8;++i)
    {
        const auto start=Clock::now();
        const auto f=build(i,seed);
        const std::chrono::duration<double,std::milli> elapsed=Clock::now()-start;
        file.write(reinterpret_cast<const char*>(f.data.data()),std::streamsize(f.data.size()));
        const auto r=Recipes[i];
        std::printf("%d,%.6f,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",i,elapsed.count(),
                    r.spanX,r.spanY,r.spanZ,r.center,r.extinction,f.offset[0],f.offset[1],f.offset[2]);
    }
    file.close();
    return file?0:1;
}

int main(int argc,char** argv)
{
    if(argc==4 && std::strcmp(argv[1],"--samples")==0) return samples(argv[2],argv[3]);
    if(argc!=1) return 2;
    for(int kind=0;kind<8;++kind) verify(kind);
    const auto standard=build(0,18);
    assert(standard.data==build(-1,18).data && standard.data==build(8,18).data);
    std::puts("PASS cloud forms, seeded offsets, distance bytes, placement and replay");
}
