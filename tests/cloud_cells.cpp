#include "CloudCells.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>

// Compare all four channels before the editor's RGBA to BGRA conversion.
int main(int argc,char** argv)
{
    assert(argc==2);
    std::ifstream asset(argv[1],std::ios::binary);
    assert(asset);
    const CloudCells::Tile tile;
    std::array<uint8_t,4*CloudCells::Size*CloudCells::Size> slice,expected;
    for(int z=0;z<CloudCells::Size;++z)
    {
        tile.bakeSlice(slice.data(),z);
        asset.read(reinterpret_cast<char*>(expected.data()),expected.size());
        assert(asset && slice==expected);
        // CloudAir.hlsl and ValleyCloudTrace.hlsl use these intervals to skip
        // noise taps. The expressions are affine, so their extrema under
        // trilinear filtering occur at texels. Reserve .002 for rounding.
        for(size_t i=0;i<slice.size();i+=4)
        {
            const double red=slice[i]/255.-.5;
            const double cell=(.64*slice[i+1]+.265*slice[i+2]+.095*slice[i+3])/255.-.485;
            const double first=.207*cell+.101*red;
            const double second=.096*cell;
            const double third=.052*cell+.029*red;
            assert(first > -.110+.002 && first < .102-.002);
            assert(second > -.044+.002 && second < .045-.002);
            assert(third > -.030+.002 && third < .027-.002);

            // The Unity bank adds two independent offsets to the cloud top.
            // Their sum cannot exceed .87 km, even at unrelated coordinates.
            const double billow=1.4*cell+.54*(slice[i]/255.-.47);
            const double ragged=.45*cell;
            assert(billow < .668-.005);
            assert(ragged > -.192+.002 && ragged < .202-.002);
        }
    }
    assert(asset.peek()==std::char_traits<char>::eof());
    std::puts("PASS all 96 slices match Unity and satisfy the cloud edge bounds");
}
