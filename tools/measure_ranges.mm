// Optional Apple GPU test used by compare_ranges.mjs. Every method gets the
// same position-only indexed draw, depth target, viewport and projection.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <string>
#include <unordered_map>
#include <vector>

using Buffer = id<MTLBuffer>;
constexpr int Width=1600, Height=900, Views=4;
constexpr int Pixels=Width*Height*Views;
struct Position { float x,y,z; };
struct Batch
{
    Buffer vertices,indices;
    unsigned count;
    double median=0,p95=0;
    int overlap=0,mismatches=0;

    Batch(id<MTLDevice> device,const char* label)
    {
        // Reindex by position in first-use order. Keep each method's triangle
        // order. No geometry-specific optimizations or material differences.
        FILE* file=std::fopen((std::string(label)+".bin").c_str(),"rb");
        assert(file);
        std::vector<Position> points;
        std::vector<uint32_t> ids;
        std::unordered_map<uint64_t,uint32_t> seen;
        Position p;
        while(std::fread(&p,sizeof(p),1,file))
        {
            if(p.x==0) p.x=0;
            if(p.y==0) p.y=0;
            uint64_t key;
            std::memcpy(&key,&p,sizeof(key));
            const auto result=seen.emplace(key,uint32_t(points.size()));
            if(result.second) points.push_back(p);
            else assert(points[result.first->second].z==p.z);
            ids.push_back(result.first->second);
        }
        assert(std::feof(file) && !ids.empty() && ids.size()%3==0);
        std::fclose(file);
        count=unsigned(ids.size());
        vertices=[device newBufferWithBytes:points.data() length:points.size()*sizeof(Position)
                                     options:MTLResourceStorageModeShared];
        indices=[device newBufferWithBytes:ids.data() length:count*sizeof(uint32_t)
                                    options:MTLResourceStorageModeShared];
        assert(vertices && indices);
    }

    void compare(const float* depth,const std::vector<float>& reference,const std::vector<float>& ground)
    {
        std::vector<float> differences;
        for(int i=0;i<Pixels;++i)
        {
            const bool seen=depth[i]<ground[i],expected=reference[i]<ground[i];
            mismatches+=seen!=expected;
            if(!seen || !expected) continue;
            // Clip depth is 1 - 10 / viewZ. Recover relative error in
            // viewZ, excluding pixels where either surface is sky.
            differences.push_back(100*std::abs((1-reference[i])/(1-depth[i])-1));
        }
        overlap=int(differences.size());
        assert(overlap>Pixels/200);
        std::sort(differences.begin(),differences.end());
        median=differences[overlap/2];
        p95=differences[size_t(.95*(overlap-1))];
    }
};

int main(int argc,const char* argv[])
{
    @autoreleasepool
    {
        assert(argc>=4 && std::string(argv[2])=="dense");
        id<MTLDevice> device=MTLCreateSystemDefaultDevice();
        assert(device);
        std::fprintf(stderr,"Metal depth pass on %s, seed %s\n",device.name.UTF8String,argv[1]);
        id<MTLCommandQueue> queue=[device newCommandQueue];
        NSString* code=@R"METAL(
        #include <metal_stdlib>
        using namespace metal;
        vertex float4 project(uint index [[vertex_id]],
                              const device packed_float3* xyz [[buffer(0)]],
                              constant float2& dir [[buffer(1)]])
        {
            float3 p=float3(xyz[index])-float3(0,0,54);
            float f=dot(p.xy,dir);
            float right=dot(p.xy,float2(-dir.y,dir.x));
            // 90 degrees horizontal, pitched ten degrees above level.
            float z=.98480775*f+.17364818*p.z;
            float up=.98480775*p.z-.17364818*f;
            return float4(right,up*(16.0/9.0),z-10,z);
        })METAL";
        NSError* error=nil;
        id<MTLLibrary> library=[device newLibraryWithSource:code options:nil error:&error];
        if(!library) { NSLog(@"%@",error); return 1; }
        auto descriptor=[MTLRenderPipelineDescriptor new];
        descriptor.vertexFunction=[library newFunctionWithName:@"project"];
        descriptor.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
        auto pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];
        if(!pipeline) { NSLog(@"%@",error); return 1; }
        auto state=[MTLDepthStencilDescriptor new];
        state.depthCompareFunction=MTLCompareFunctionLess;
        state.depthWriteEnabled=YES;
        auto depthState=[device newDepthStencilStateWithDescriptor:state];
        auto texture=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                       width:Width*Views height:Height mipmapped:NO];
        texture.storageMode=MTLStorageModePrivate;
        texture.usage=MTLTextureUsageRenderTarget;
        auto target=[device newTextureWithDescriptor:texture];
        auto readback=[device newBufferWithLength:Pixels*sizeof(float) options:MTLResourceStorageModeShared];
        auto pass=[MTLRenderPassDescriptor renderPassDescriptor];
        pass.depthAttachment.texture=target;
        pass.depthAttachment.loadAction=MTLLoadActionClear;
        pass.depthAttachment.storeAction=MTLStoreActionStore;
        pass.depthAttachment.clearDepth=1;
        std::vector<Batch> batches;
        for(int i=2;i<argc;++i) batches.emplace_back(device,argv[i]);
        const auto draw=[&](const Batch& mesh,bool copy)
        {
            @autoreleasepool
            {
                id<MTLCommandBuffer> command=[queue commandBuffer];
                id<MTLRenderCommandEncoder> encoder=[command renderCommandEncoderWithDescriptor:pass];
                [encoder setRenderPipelineState:pipeline];
                [encoder setDepthStencilState:depthState];
                [encoder setVertexBuffer:mesh.vertices offset:0 atIndex:0];
                constexpr float rays[Views][2]={{1,0},{0,1},{-1,0},{0,-1}};
                for(int i=0;i<Views;++i)
                {
                    [encoder setViewport:MTLViewport{double(i*Width),0,Width,Height,0,1}];
                    [encoder setScissorRect:MTLScissorRect{NSUInteger(i*Width),0,Width,Height}];
                    [encoder setVertexBytes:rays[i] length:sizeof(rays[i]) atIndex:1];
                    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:mesh.count
                        indexType:MTLIndexTypeUInt32 indexBuffer:mesh.indices indexBufferOffset:0];
                }
                [encoder endEncoding];
                if(copy)
                {
                    auto blit=[command blitCommandEncoder];
                    [blit copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
                         sourceSize:MTLSizeMake(Width*Views,Height,1) toBuffer:readback destinationOffset:0
                         destinationBytesPerRow:Width*Views*sizeof(float) destinationBytesPerImage:Pixels*sizeof(float)];
                    [blit endEncoding];
                }
                [command commit];
                [command waitUntilCompleted];
                if(command.error) { NSLog(@"%@",command.error); std::abort(); }
                const double ms=(command.GPUEndTime-command.GPUStartTime)*1000;
                assert(ms>0 && std::isfinite(ms));
                return ms;
            }
        };
        // Never include validation readback in a timing sample.
        draw(Batch(device,"ground"),true);
        const auto* mask=static_cast<const float*>(readback.contents);
        const std::vector<float> ground(mask,mask+Pixels);
        std::vector<float> reference;
        for(auto& batch:batches)
        {
            draw(batch,true);
            const auto* depth=static_cast<const float*>(readback.contents);
            if(reference.empty()) reference.assign(depth,depth+Pixels);
            batch.compare(depth,reference,ground);
        }
        const int n=int(batches.size());
        for(int block=-2*n;block<10*n;++block)
        {
            for(int i=0;i<n;++i)
            {
                const int k=(block+2*n+((block+2*n)/n%2? n-1-i:i))%n;
                const auto& batch=batches[k];
                const double ms=draw(batch,false);
                if(block>=0) std::printf("%s,%s,%d,%d,%.7f,%.5f,%.5f,%d,%d\n",argv[1],argv[k+2],
                    block,batch.count/3,ms,batch.median,batch.p95,batch.overlap,batch.mismatches);
            }
        }
    }
    return 0;
}
