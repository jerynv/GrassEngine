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
    }
    assert(asset.peek()==std::char_traits<char>::eof());
    std::puts("PASS all 96 cloud cell slices match the Unity volume");
}
