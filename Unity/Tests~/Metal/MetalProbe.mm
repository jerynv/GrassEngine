// Standalone Mac fixture. Input bindings and uniform offsets match the ShaderLab
// stages translated by prepare.py. No Unity engine or window server is involved.
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#import <simd/simd.h>
#include <vector>

using V4 = simd_float4;
using V3 = simd_float3;
using Matrix = simd_float4x4;
using Buffer = id<MTLBuffer>;
static id<MTLDevice> device;
static id<MTLCommandQueue> queue;

static void require(bool ok, const char *reason) {
    if (!ok) {
        fprintf(stderr, "FAILED: %s\n", reason);
        exit(2);
    }
}
static Buffer load(NSString *filename) {
    NSData *data = [NSData dataWithContentsOfFile:[@"fixture/" stringByAppendingString:filename]];
    require(data.length > 0, "fixture missing");
    return [device newBufferWithBytes:data.bytes length:data.length options:MTLResourceStorageModeShared];
}
static Buffer make(NSUInteger bytes) {
    return [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
}
static id<MTLFunction> shader(NSString *name) {
    NSString *file = ([name hasPrefix:@"Sky"] || [name hasPrefix:@"Soil"]) ? @"Backdrop" : name;
    NSString *code = [NSString stringWithContentsOfFile:[file stringByAppendingString:@".metal"]
                                               encoding:NSUTF8StringEncoding
                                                  error:nil];
    NSError *err = nil;
    id<MTLLibrary> lib = [device newLibraryWithSource:code options:nil error:&err];
    if (!lib) {
        NSLog(@"%@", err);
        exit(2);
    }
    auto f = [lib newFunctionWithName:name];
    require(f != nil, "entry point missing");
    return f;
}
static auto kernel(NSString *name) {
    NSError *err = nil;
    auto k = [device newComputePipelineStateWithFunction:shader(name) error:&err];
    if (!k) {
        NSLog(@"%@", err);
        exit(2);
    }
    return k;
}
static void saveImage(id<MTLTexture> image, NSString *file) {
    size_t w = image.width, h = image.height;
    NSMutableData *data = [NSMutableData dataWithLength:w * h * 4];
    [image getBytes:data.mutableBytes bytesPerRow:w * 4 fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
    auto provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    auto space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto cg = CGImageCreate(w, h, 8, 32, w * 4, space, kCGImageAlphaLast, provider, NULL, false,
                            kCGRenderingIntentDefault);
    NSURL *url = [NSURL fileURLWithPath:file];
    auto dest = CGImageDestinationCreateWithURL((__bridge CFURLRef)url, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(dest, cg, NULL);
    require(CGImageDestinationFinalize(dest), "PNG write failed");
    CFRelease(dest);
    CGImageRelease(cg);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
}

struct Scene {
    unsigned patches;
    V4 planes[6];
    V4 viewer, forward, lod, limits, wind, bounds, prints[16];
    unsigned printCount;
};
struct Globals {
    char a[80];
    V4 sun, color;
    char b[224];
    V4 eye;
    char c[896];
    Matrix vp;
    char d[784];
    V4 profile;
};
struct Lighting {
    char a[176];
    V4 data;
    char b[208];
    V4 sh[7];
};
static_assert(offsetof(Scene, printCount) == 464);
static_assert(offsetof(Globals, vp) == 1248 && offsetof(Globals, profile) == 2096);
static_assert(offsetof(Lighting, sh) == 400);
static V4 v4(V3 v, float w) { return V4{v.x, v.y, v.z, w}; }
static V4 plane(V3 n, V3 eye, float offset = 0) {
    n = simd_normalize(n);
    return v4(n, offset - simd_dot(n, eye));
}
static auto texture(int w, int h, int samples, MTLPixelFormat fmt, bool shared) {
    MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                 width:w
                                                                                height:h
                                                                             mipmapped:NO];
    t.storageMode = shared ? MTLStorageModeShared : MTLStorageModePrivate;
    t.usage = MTLTextureUsageRenderTarget;
    if (samples > 1) {
        t.textureType = MTLTextureType2DMultisample;
        t.sampleCount = samples;
    }
    return [device newTextureWithDescriptor:t];
}

static void bladeStreams(MTLVertexDescriptor *vd) {
    const int offsets[] = {0, 12, 20, 36, 0, 16};
    const MTLVertexFormat formats[] = {MTLVertexFormatFloat3, MTLVertexFormatFloat2,
        MTLVertexFormatFloat4, MTLVertexFormatFloat2, MTLVertexFormatFloat4, MTLVertexFormatFloat4};
    for (int i = 0; i < 6; i++) {
        vd.attributes[i].format = formats[i];
        vd.attributes[i].offset = offsets[i];
        vd.attributes[i].bufferIndex = i < 4 ? 6 : 7;
    }
    vd.layouts[6].stride = 44;
    vd.layouts[7].stride = 32;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        device = MTLCreateSystemDefaultDevice();
        require(device != nil, "No Metal device");
        queue = [device newCommandQueue];
        const int samples = argc > 1 ? atoi(argv[1]) : 1;
        const int frames = argc > 2 ? atoi(argv[2]) : 1;
        const int width = 1280, height = 720;
        const MTLPixelFormat fmt = MTLPixelFormatRGBA8Unorm_sRGB;
        const int mode = argc > 3 ? atoi(argv[3]) : 0;
        const float time = argc > 4 ? (float)atof(argv[4]) : 2.0f;
        require(mode >= 0 && mode <= 6 && frames > 0 && (samples == 1 || samples == 4),
                "invalid capture options");
        require(mode != 4 || (frames >= 124 && frames % 4 == 0),
                "ABBA needs complete groups of four after warmup");
        require(argc <= 6 || mode == 4, "paired CSV output requires mode 4");
        for (NSString *entry in @[
                 @"DepthVertex", @"DepthFragment", @"NormalVertex", @"NormalFragment", @"ShadowVertex",
                 @"ShadowFragment", @"VelocityVertex", @"VelocityFragment"
             ])
            shader(entry);
        auto cull = kernel(@"CullPatches"), scatter = kernel(@"CullTuftsSmooth");
        kernel(@"CullTufts");
        // Modes 0–4 isolate the grass pass against a clear color. Modes 5–6 render
        // the sample height field with a separate, minimal sky and soil pass.
        bool hill = mode == 5 || mode == 6;
        Buffer patches = load(hill ? @"hill-patches.bin" : @"patches.bin");
        Buffer roots = load(hill ? @"hill-roots.bin" : @"roots.bin");
        Buffer heights = load(@"heightmap.bin");
        Buffer land = make(256 * 256 * 6 * sizeof(unsigned));
        unsigned *out = (unsigned *)land.contents;
        for (int z = 0; z < 256; z++)
            for (int x = 0; x < 256; x++) {
                unsigned ix = z * 257 + x;
                *out++ = ix;
                *out++ = ix + 257;
                *out++ = ix + 1;
                *out++ = ix + 1;
                *out++ = ix + 257;
                *out++ = ix + 258;
            }
        unsigned n = (unsigned)(roots.length / 32), p = (unsigned)(patches.length / 16);
        require(n == 82944 && p == 1296, "unexpected field size");
        Buffer ids = make(4 * p), dispatch = make(12), motion = make(16 * n), blend = make(4 * n);
        unsigned *args = (unsigned *)dispatch.contents;
        args[1] = args[2] = 1;
        Buffer visible[4], counter[4], draw[3], vertices[3], parents[3], indices[3];
        for (int i = 0; i < 4; i++) {
            visible[i] = make(4 * n);
            counter[i] = make(4);
            if (i < 3) {
                vertices[i] = load([NSString stringWithFormat:@"vertices%d.bin", i]);
                parents[i] = load([NSString stringWithFormat:@"parents%d.bin", i]);
                indices[i] = load([NSString stringWithFormat:@"indices%d.bin", i]);
                draw[i] = make(20);
                unsigned *data = (unsigned *)draw[i].contents;
                data[0] = (unsigned)indices[i].length / 4;
                data[1] = data[2] = data[3] = data[4] = 0;
            }
        }
        auto vd = [MTLVertexDescriptor vertexDescriptor];
        bladeStreams(vd);
        auto pd = [MTLRenderPipelineDescriptor new];
        pd.vertexFunction = shader(@"GrassVertex");
        pd.fragmentFunction = shader(@"GrassFragment");
        pd.vertexDescriptor = vd;
        pd.colorAttachments[0].pixelFormat = fmt;
        pd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
        pd.rasterSampleCount = samples;
        NSError *err = nil;
        auto pipeline = [device newRenderPipelineStateWithDescriptor:pd error:&err];
        if (!pipeline) {
            NSLog(@"%@", err);
            return 2;
        }
        id<MTLRenderPipelineState> sky = nil, soil = nil;
        if (hill) {
            pd.vertexDescriptor = nil;
            pd.vertexFunction = shader(@"SkyVertex");
            pd.fragmentFunction = shader(@"SkyFragment");
            sky = [device newRenderPipelineStateWithDescriptor:pd error:&err];
            if (!sky) {
                NSLog(@"%@", err);
                return 2;
            }
            pd.vertexFunction = shader(@"SoilVertex");
            pd.fragmentFunction = shader(@"SoilFragment");
            soil = [device newRenderPipelineStateWithDescriptor:pd error:&err];
            if (!soil) {
                NSLog(@"%@", err);
                return 2;
            }
        }
        auto depthConfig = [MTLDepthStencilDescriptor new];
        depthConfig.depthCompareFunction = MTLCompareFunctionLessEqual;
        depthConfig.depthWriteEnabled = YES;
        auto depthState = [device newDepthStencilStateWithDescriptor:depthConfig];
        auto image = texture(width, height, 1, fmt, true);
        auto depth = texture(width, height, samples, MTLPixelFormatDepth32Float, false);
        auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
        auto color = rp.colorAttachments[0];
        color.texture = samples > 1 ? texture(width, height, samples, fmt, false) : image;
        if (samples > 1)
            color.resolveTexture = image;
        color.loadAction = MTLLoadActionClear;
        color.clearColor = MTLClearColorMake(0.025, 0.037, 0.008, 1);
        color.storeAction = samples > 1 ? MTLStoreActionMultisampleResolve : MTLStoreActionStore;
        rp.depthAttachment.texture = depth;
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.clearDepth = 1;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;

        float pitch = hill ? 0.14660766f : 0.45f, fy = 1 / tanf(0.405f), fx = fy * height / width;
        float floor = hill ? ((float *)heights.contents)[60 * 257 + 128] * 6 - 2 : 0;
        const V3 eye = {0, floor + 1.05f, mode == 2 ? -45.f : -17.f};
        V3 forward = {0, -sinf(pitch), cosf(pitch)}, up = {0, cosf(pitch), sinf(pitch)}, right = {1, 0, 0};
        if (mode == 2) {
            forward = {0, 0, -1};
            up = {0, 1, 0};
            right = {-1, 0, 0};
        }
        Scene scene = {};
        scene.patches = p;
        scene.viewer = v4(eye, 65);
        scene.forward = v4(forward, 0.5f * height * fy);
        scene.planes[0] = plane(forward + fx * right, eye);
        scene.planes[1] = plane(forward - fx * right, eye);
        scene.planes[2] = plane(forward + fy * up, eye);
        scene.planes[3] = plane(forward - fy * up, eye);
        scene.planes[4] = plane(forward, eye, -0.05f);
        scene.planes[5] = plane(-forward, eye, 100);
        scene.lod = mode == 1 ? V4{0, 0, 0, 0.24f} : V4{38, 13, 0, 0.24f};
        scene.limits = {1.558f, mode == 3 ? 12.0f : 0.0f, 97, 0.48f};
        V3 wind = simd_normalize(V3{1, 0.35f, 0});
        scene.wind = {wind.x, wind.y, time, 2.4f};
        if (mode == 3 || mode == 6) {
            scene.printCount = 1;
            scene.bounds = {-0.48f, -15.48f, 0.48f, -14.52f};
            scene.prints[0] = {0, floor, -15, 1};
        }
        Globals globals = {};
        globals.eye = v4(eye, 1);
        globals.sun = v4(simd_normalize(V3{0.54f, 0.55f, 0.64f}), 0);
        globals.color = {1.45f, 1.28f, 1.01f, 1};
        const float far = 100, near = 0.05f;
        float f = far / (far - near);
        globals.vp = simd_transpose(Matrix{
            v4(right * fx, -simd_dot(right * fx, eye)), v4(up * fy, -simd_dot(up * fy, eye)),
            v4(forward * f, -simd_dot(forward * f, eye) - near * f), v4(forward, -simd_dot(forward, eye))});
        struct Background {
            Matrix vp;
            V4 eye, forward, up, right, sun;
        } background = {globals.vp,     globals.eye,       v4(forward, 0),
                        v4(up / fy, 0), v4(right / fx, 0), globals.sun};
        Lighting light = {};
        light.data.z = 1;
        light.sh[0] = {0, 0.07f, 0, 0.24f};
        light.sh[1] = {0, 0.12f, 0, 0.30f};
        light.sh[2] = {0, 0.17f, 0, 0.40f};
        auto linear = [](float c) { return powf((c + 0.055f) / 1.055f, 2.4f); };
        V4 material[4] = {{linear(.135f), linear(.205f), linear(.058f), 1},
                          {linear(.53f), linear(.65f), linear(.23f), 1},
                          {linear(.77f), linear(.65f), linear(.34f), 1},
                          {.44f, 0, 0, 0}};
        const float compensation[] = {1, 1.36f, 2.45f};
        std::vector<double> times, control, ratios;
        unsigned matchedTufts = 0, fullTriangles = 0, lodTriangles = 0;
        int wins = 0;
        for (int frame = 0; frame < frames; frame++)
            @autoreleasepool {
                // Alternate order each pair. Hold wind time fixed for those two draws.
                const bool reference = mode == 4 && (frame % 4 == 1 || frame % 4 == 2);
                if (mode == 4)
                    scene.lod = reference ? V4{0, 0, 0, .24f} : V4{38, 13, 0, .24f};
                scene.wind.z = time + (mode == 4 ? frame / 2 : frame) / 60.f;
                auto cb = [queue commandBuffer];
                auto reset = [cb blitCommandEncoder];
                [reset fillBuffer:dispatch range:NSMakeRange(0, 4) value:0];
                for (int i = 0; i < 4; i++)
                    [reset fillBuffer:counter[i] range:NSMakeRange(0, 4) value:0];
                [reset endEncoding];
                auto ce = [cb computeCommandEncoder];
                [ce setComputePipelineState:cull];
                [ce setBuffer:patches offset:0 atIndex:0];
                [ce setBuffer:ids offset:0 atIndex:1];
                [ce setBuffer:dispatch offset:0 atIndex:2];
                [ce setBytes:&scene length:sizeof(scene) atIndex:3];
                [ce dispatchThreadgroups:MTLSizeMake((p + 63) / 64, 1, 1)
                    threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
                [ce endEncoding];
                ce = [cb computeCommandEncoder];
                [ce setComputePipelineState:scatter];
                [ce setBuffer:ids offset:0 atIndex:0];
                [ce setBuffer:roots offset:0 atIndex:1];
                [ce setBuffer:motion offset:0 atIndex:2];
                [ce setBuffer:blend offset:0 atIndex:3];
                for (int i = 0; i < 4; i++) {
                    [ce setBuffer:visible[i] offset:0 atIndex:4 + 2 * i];
                    [ce setBuffer:counter[i] offset:0 atIndex:5 + 2 * i];
                }
                [ce setBytes:&scene length:sizeof(scene) atIndex:12];
                [ce dispatchThreadgroupsWithIndirectBuffer:dispatch
                                      indirectBufferOffset:0
                                     threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
                [ce endEncoding];
                auto blit = [cb blitCommandEncoder];
                for (int i = 0; i < 3; i++)
                    [blit copyFromBuffer:counter[i]
                             sourceOffset:0
                                 toBuffer:draw[i]
                        destinationOffset:4
                                     size:4];
                [blit endEncoding];
                auto render = [cb renderCommandEncoderWithDescriptor:rp];
                if (hill) {
                    [render setDepthStencilState:depthState];
                    [render setVertexBytes:&background length:sizeof(background) atIndex:0];
                    [render setFragmentBytes:&background length:sizeof(background) atIndex:0];
                    [render setRenderPipelineState:sky];
                    [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                    [render setRenderPipelineState:soil];
                    [render setVertexBuffer:heights offset:0 atIndex:1];
                    [render drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                       indexCount:land.length / 4
                                        indexType:MTLIndexTypeUInt32
                                      indexBuffer:land
                                indexBufferOffset:0];
                }
                [render setRenderPipelineState:pipeline];
                [render setDepthStencilState:depthState];
                [render setFrontFacingWinding:MTLWindingClockwise];
                [render setCullMode:MTLCullModeNone];
                [render setVertexBytes:material length:sizeof(material) atIndex:1];
                [render setVertexBuffer:roots offset:0 atIndex:2];
                [render setVertexBuffer:motion offset:0 atIndex:4];
                [render setVertexBuffer:blend offset:0 atIndex:5];
                [render setFragmentBytes:&light length:sizeof(light) atIndex:1];
                [render setFragmentBytes:material length:sizeof(material) atIndex:2];
                for (int i = 0; i < 3; i++) {
                    globals.profile = {1.f / 6, .007f * compensation[i], i == 2 ? .68f : .28f, float(i + 1)};
                    [render setVertexBytes:&globals length:sizeof(globals) atIndex:0];
                    [render setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
                    [render setVertexBuffer:visible[i] offset:0 atIndex:3];
                    [render setVertexBuffer:vertices[i] offset:0 atIndex:6];
                    [render setVertexBuffer:parents[i] offset:0 atIndex:7];
                    [render drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                        indexType:MTLIndexTypeUInt32
                                      indexBuffer:indices[i]
                                indexBufferOffset:0
                                   indirectBuffer:draw[i]
                             indirectBufferOffset:0];
                }
                [render endEncoding];
                [cb commit];
                [cb waitUntilCompleted];
                if (cb.error) {
                    NSLog(@"%@", cb.error);
                    return 2;
                }
                if (frame >= (mode == 4 ? 120 : 15)) {
                    double ms = (cb.GPUEndTime - cb.GPUStartTime) * 1e3;
                    require(std::isfinite(ms) && ms > 0, "invalid Metal timestamp interval");
                    if (mode == 4) {
                        // The timing camera is fixed. Check every indirect submission after
                        // completion, outside the measured GPU work and before sorting pairs.
                        unsigned instances[3];
                        for (int i = 0; i < 3; ++i) {
                            instances[i] = ((unsigned *)draw[i].contents)[1];
                            require(instances[i] == *(unsigned *)counter[i].contents && instances[i] <= n,
                                    "indirect instance count mismatch in timing sample");
                        }
                        unsigned total = instances[0] + instances[1] + instances[2];
                        if (!matchedTufts) matchedTufts = total;
                        require(total > 0 && total <= n && total == matchedTufts, "visible count changed");
                        require(reference ? instances[0] == total : instances[1] && instances[2],
                                "wrong mesh selection for the treatment");
                        unsigned faces = 84 * instances[0] + 24 * instances[1] + 4 * instances[2];
                        unsigned &expected = reference ? fullTriangles : lodTriangles;
                        if (!expected) expected = faces;
                        require(faces == expected, "triangle count changed for the fixed camera");
                    }
                    (reference ? control : times).push_back(ms);
                    if (mode == 4 && (frame % 2) == 1) {
                        ratios.push_back(times.back() / control.back());
                        if (times.back() < control.back())
                            wins++;
                    }
                }
            }
        unsigned counts[4] = {};
        std::set<unsigned> seen;
        bool behind = false, footprint = false;
        for (int i = 0; i < 4; i++) {
            counts[i] = *(unsigned *)counter[i].contents;
            require(counts[i] <= n, "counter overflow");
            for (unsigned j = 0; j < counts[i]; j++) {
                unsigned id = ((unsigned *)visible[i].contents)[j];
                require(id < n, "root out of bounds");
                if (i < 3)
                    require(seen.insert(id).second, "duplicate tuft across LOD lists");
                V4 m = ((V4 *)motion.contents)[id];
                require(isfinite(m.x) && isfinite(m.y) && isfinite(m.z) && m.w == 97, "bad motion");
                V4 pos = ((V4 *)roots.contents)[2 * id];
                if (i == 3 && pos.z < eye.z - 3)
                    behind = true;
                if (pos.x * pos.x + (pos.z + 15) * (pos.z + 15) < .012f && m.z > .4f)
                    footprint = true;
            }
            if (i < 3)
                require(((unsigned *)draw[i].contents)[1] == counts[i], "indirect instance count mismatch");
        }
        if (mode == 2)
            require(args[0] == 0 && seen.empty(), "frustum failed to reject field");
        else
            require(args[0] > 0 && args[0] < p && counts[0] > 0, "empty field or patch rejection broken");
        if (mode == 3)
            require(behind && footprint, "off-axis shadows or contact failed");
        if (mode == 0)
            require(counts[1] * counts[2] > 0 && counts[3] == 0, "LOD split or shadow switch broken");
        if (mode == 1)
            require(counts[1] == 0 && counts[2] == 0, "full detail control did not hold");
        unsigned triangles = 84 * counts[0] + 24 * counts[1] + 4 * counts[2];
        printf("%s, mode %d, %d samples, %u patches, near/mid/far %u/%u/%u, %zu visible tufts, %u shadows, "
               "%u triangles\n",
               device.name.UTF8String, mode, samples, args[0], counts[0], counts[1], counts[2], seen.size(),
               counts[3], triangles);
        if (!times.empty()) {
            if (mode == 4 && argc > 6) {
                FILE *csv = fopen(argv[6], "w");
                require(csv != nullptr, "could not open paired output");
                fprintf(csv,"pair,first,wind_s,visible_tufts,lod_triangles,full_triangles,lod_ms,full_ms\n");
                for (size_t i = 0; i < times.size(); ++i)
                    fprintf(csv,"%zu,%s,%.7f,%u,%u,%u,%.9f,%.9f\n",i,i % 2 ? "full" : "lod",
                            time + (i + 60) / 60.f,matchedTufts,lodTriangles,fullTriangles,times[i],control[i]);
                require(fclose(csv) == 0, "could not flush paired output");
            }
            auto median = [](const std::vector<double> &sorted) {
                return (sorted[(sorted.size()-1)/2] + sorted[sorted.size()/2]) * 0.5;
            };
            std::sort(times.begin(), times.end());
            if (mode == 4) {
                std::sort(control.begin(), control.end());
                std::sort(ratios.begin(), ratios.end());
                printf("ABBA alternating, 120 warmup frames. %zu paired frames, LOD faster in %d, median "
                       "LOD/full %.3f\n",
                       ratios.size(), wins, median(ratios));
                printf("Full p50 %.3f ms p95 %.3f ms\n", median(control),
                       control[ceil(control.size() * .95) - 1]);
            }
            printf("%zu GPU frames, p50 %.3f ms, p95 %.3f ms\n", times.size(), median(times),
                   times[ceil(times.size() * .95) - 1]);
        }
        NSString *output = argc > 5 ? [NSString stringWithUTF8String:argv[5]] : @"standalone.png";
        saveImage(image, output);
    }
    return 0;
}
