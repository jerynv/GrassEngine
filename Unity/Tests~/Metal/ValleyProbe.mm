// A single offscreen image using the exact C# valley buffers and translated URP entry points.
// Reuse the meadow's fixture I/O, GPU data declarations and common Metal helpers.
#define main MeadowProbeMain
#include "MetalProbe.mm"
#undef main
#include "RangeCost.hpp"
#include "HighlandCost.hpp"

static bool highlands = false;

static id<MTLFunction> variant(NSString *entry, bool leaves, bool shade = false, bool direct = false) {
    bool lake = highlands && [entry isEqualToString:@"ChannelFragment"];
    if (!leaves && !shade && !direct && !lake) return shader(entry);
    NSString *file = [NSString stringWithFormat:@"%@%@%@.metal", entry, lake ? @"Loch" : leaves ? @"Leaves" : @"", shade ? @"Shade" : @""];
    if (direct) file = [entry stringByAppendingString:@"Direct.metal"];
    NSString *source = [NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:nil];
    NSError *error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&error];
    if (!library) NSLog(@"%@", error);
    auto f = [library newFunctionWithName:entry];
    require(f != nil, "missing leaf stage");
    return f;
}

static Buffer input(NSString *name) {
    NSData *data = [NSData dataWithContentsOfFile:[(highlands ? @"highlands/" : @"valley/") stringByAppendingString:name]];
    require(data.length > 0, "missing valley fixture");
    return [device newBufferWithBytes:data.bytes length:data.length options:MTLResourceStorageModeShared];
}

static id<MTLTexture> imageMap(NSString *name, int edge, bool rgba, id<MTLBlitCommandEncoder> blit) {
    auto format = rgba ? MTLPixelFormatRGBA8Unorm : MTLPixelFormatR8Unorm;
    int width = [name isEqualToString:@"atlas.bin"] ? 2 * edge : [name isEqualToString:@"woods.bin"] ? 4 * edge : edge;
    auto descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:edge
        mipmapped:YES];
    descriptor.storageMode = MTLStorageModeShared;
    descriptor.usage = MTLTextureUsageShaderRead;
    auto texture = [device newTextureWithDescriptor:descriptor];
    Buffer data = input(name);
    unsigned row = width * (rgba ? 4 : 1);
    require(data.length == row * edge, "texture size mismatch");
    [texture replaceRegion:MTLRegionMake2D(0, 0, width, edge) mipmapLevel:0 withBytes:data.contents bytesPerRow:row];
    [blit generateMipmapsForTexture:texture];
    return texture;
}

// Import the packaged JPEG channels straight into a mipmapped UNorm map.
// The shader handles the DirectX normals and lighting conversion. The probe
// omits platform-specific texture compression used by a Unity build.
static id<MTLTexture> scanMap(NSString *name, id<MTLBlitCommandEncoder> blit) {
    auto path = [NSString stringWithFormat:@"Fells/%@.jpg", name];
    auto url = [NSURL fileURLWithPath:path];
    auto source = CGImageSourceCreateWithURL((__bridge CFURLRef)url, nullptr);
    require(source != nullptr, "missing scan");
    auto image = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
    constexpr size_t edge = 1024, row = edge * 4;
    require(image && CGImageGetWidth(image) == edge && CGImageGetHeight(image) == edge, "wrong scan resolution");
    auto space = CGColorSpaceCreateDeviceRGB();
    auto draw = CGBitmapContextCreate(nullptr, edge, edge, 8, row, space, kCGImageAlphaNoneSkipLast);
    require(draw != nullptr, "cannot decode scan");
    CGContextTranslateCTM(draw, 0, edge);
    CGContextScaleCTM(draw, 1, -1);
    CGContextDrawImage(draw, CGRectMake(0, 0, edge, edge), image);
    auto descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:edge height:edge mipmapped:YES];
    descriptor.storageMode = MTLStorageModeShared;
    descriptor.usage = MTLTextureUsageShaderRead;
    auto texture = [device newTextureWithDescriptor:descriptor];
    [texture replaceRegion:MTLRegionMake2D(0, 0, edge, edge) mipmapLevel:0
        withBytes:CGBitmapContextGetData(draw) bytesPerRow:row];
    [blit generateMipmapsForTexture:texture];
    CGContextRelease(draw);
    CGColorSpaceRelease(space);
    CGImageRelease(image);
    CFRelease(source);
    return texture;
}

#include "CloudProbe.hpp"

static auto sampler(bool clamp, int aniso = 1) {
    auto descriptor = [MTLSamplerDescriptor new];
    descriptor.maxAnisotropy = aniso;
    descriptor.sAddressMode = descriptor.tAddressMode = clamp ? MTLSamplerAddressModeClampToEdge : MTLSamplerAddressModeRepeat;
    descriptor.minFilter = descriptor.magFilter = MTLSamplerMinMagFilterLinear;
    descriptor.mipFilter = MTLSamplerMipFilterLinear;
    return [device newSamplerStateWithDescriptor:descriptor];
}

int main(int argc, char **argv) {
    @autoreleasepool {
        require(argc >= 4 && argc <= 7, "usage: ./ValleyProbe season(0-3) camera(0-8) output.png "
            "[--hard|--previous|--ranges|--highlands[-check|-cost]|--cloud[-direct|-slices|-blend|-shift|-season|-rotate|-hold|-cost] kind(0-7) [seconds]]");
        auto option = [&](const char *name) { return argc >= 6 && strcmp(argv[4], name) == 0; };
        bool cloudCost = option("--cloud-cost"), direct = option("--cloud-direct");
        bool slices = option("--cloud-slices"), interpolate = option("--cloud-blend");
        bool shift = option("--cloud-shift"), seasonOnly = option("--cloud-season");
        bool rotate = option("--cloud-rotate"), hold = option("--cloud-hold");
        bool hillCost = option("--highlands-cost"), hillCheck = option("--highlands-check");
        highlands = hillCost || hillCheck || option("--highlands");
        bool clouds = highlands || cloudCost || direct || slices || interpolate || shift || seasonOnly ||
            rotate || hold || option("--cloud");
        int kind = clouds ? atoi(argv[5]) : 0;
        require(kind >= 0 && kind < 8, "invalid family");
        bool hard = argc == 5 && strcmp(argv[4], "--hard") == 0;
        bool previous = argc == 5 && strcmp(argv[4], "--previous") == 0;
        bool profile = argc == 5 && strcmp(argv[4], "--ranges") == 0;
        require(argc == 4 || hard || previous || profile || clouds, "invalid comparison option");
        int season = atoi(argv[1]), camera = atoi(argv[2]);
        require(season >= 0 && season <= 3 && camera >= 0 && camera <= (highlands ? 3 : 8), "invalid season or view");
        device = MTLCreateSystemDefaultDevice();
        require(device != nil, "No Metal device");
        queue = [device newCommandQueue];
        const int width = 1600, height = 900, samples = 4;
        constexpr float time = 2.f;
        const MTLPixelFormat fmt = MTLPixelFormatRGBA8Unorm_sRGB;

        variant(@"SurfaceFragment", false);
        variant(@"SurfaceFragment", true);
        variant(@"ChannelFragment", false);
        for (NSString *stage in @[@"Depth", @"Normal", @"Shadow", @"Velocity"])
            for (NSString *part in @[@"Vertex", @"Fragment"]) {
                NSString *name = [NSString stringWithFormat:@"Surface%@%@", stage, part];
                variant(name, false);
                variant(name, true);
                if ([stage isEqualToString:@"Depth"] || [stage isEqualToString:@"Normal"])
                    variant([NSString stringWithFormat:@"Channel%@%@", stage, part], false);
            }

        for (NSString *pass in @[@"Depth", @"Normal"])
            for (NSString *stage in @[@"Vertex", @"Fragment"]) {
                NSString *name = [NSString stringWithFormat:@"Range%@%@", pass, stage];
                variant(name, false);
                variant(name, true);
            }

        Buffer world = input(previous ? @"previous.bin" : @"scene.bin");
        Buffer patches = input(highlands ? [NSString stringWithFormat:@"patches%d.bin", camera] : @"patches.bin");
        Buffer roots = input(highlands ? [NSString stringWithFormat:@"roots%d.bin", camera] : @"roots.bin");
        unsigned n = (unsigned)(roots.length / 32), patchCount = (unsigned)(patches.length / 16);
        require(n == patchCount * 64 && patchCount == (highlands ? 3844 : 8100) && world.length > 100, "invalid fixture dimensions");
        auto cameraData = (float *)world.contents + std::min(camera, 3) * 6;
        Buffer views = input(@"views.bin");
        require(views.length == (highlands ? 7 : 18) * sizeof(float), "invalid mountain camera data");
        if (camera >= 5) cameraData = (float *)views.contents + (camera - 5) * 6;
        Buffer cloudView = nil;
        if (clouds || camera == 8) {
            cloudView = input(@"cloud-view.bin");
            require(cloudView.length == 44, "invalid cloud view");
            if (camera == 8) cameraData = (float *)cloudView.contents;
        }
        V3 eye = {cameraData[0], cameraData[1], cameraData[2]};
        V3 target = {cameraData[3], cameraData[4], cameraData[5]};
        if (camera == 4) {
            eye = {-16.f, 17.f, -75.f};
            target = {-3.f, 0.f, -20.f};
        }
        V3 forward = simd_normalize(target - eye);
        V3 right = simd_normalize(simd_cross(V3{0, 1, 0}, forward));
        V3 up = simd_cross(forward, right);
        float fov = highlands ? ((float *)views.contents)[3 + camera] : camera == 8 ? cameraData[6] : camera == 1 ? 57.f : camera == 6 ? 26.f : camera == 7 ? 44.f : 51.f;
        float fy = 1.f / tanf(fov * float(M_PI / 360.)), fx = fy * height / width;
        Scene scene = {};
        scene.patches = patchCount;
        scene.viewer = v4(eye, highlands ? 56 : 74);
        scene.forward = v4(forward, 0.5f * height * fy);
        scene.planes[0] = plane(forward + fx * right, eye);
        scene.planes[1] = plane(forward - fx * right, eye);
        scene.planes[2] = plane(forward + fy * up, eye);
        scene.planes[3] = plane(forward - fy * up, eye);
        scene.planes[4] = plane(forward, eye, -0.09f);
        scene.planes[5] = plane(-forward, eye, 15000);
        scene.lod = {38, 13, 0, 0.24f};
        scene.limits = {1.686f, 0, 97, 0.48f};
        V3 wind = simd_normalize(V3{1, 0.35f, 0});
        scene.wind = {wind.x, wind.y, time, 2.4f};

        Globals globals = {};
        globals.eye = v4(eye, 1);
        globals.sun = v4(simd_normalize(V3{0.625f, 0.485f, 0.61f}), 0);
        if (highlands) {
            float *s = (float *)views.contents;
            globals.sun = {s[0], s[1], s[2], 0};
        }
        globals.color = {1.42f, 1.246f, 0.969f, 1};
        V4 clock = {time / 20, time, 2 * time, 3 * time};
        memcpy((char *)&globals + 240, &clock, sizeof(clock));
        const float far = 15000, near = 0.09f;
        float f = far / (far - near);
        globals.vp = simd_transpose(Matrix{
            v4(right * fx, -simd_dot(right * fx, eye)), v4(up * fy, -simd_dot(up * fy, eye)),
            v4(forward * f, -simd_dot(forward * f, eye) - near * f), v4(forward, -simd_dot(forward, eye))});
        Lighting light = {};
        Matrix identity = matrix_identity_float4x4;
        memcpy(light.a, &identity, 64);
        memcpy(light.a + 64, &identity, 64);
        light.data.z = 1;
        light.sh[0] = {0, 0.07f, 0, 0.24f};
        light.sh[1] = {0, 0.12f, 0, 0.30f};
        light.sh[2] = {0, 0.17f, 0, 0.40f};
        V4 weather = {(float)season, 1, (float)((int *)world.contents)[24], hard ? 0.f : 1.f / scene.viewer.w};
        auto cb = [queue commandBuffer];
        auto blit = [cb blitCommandEncoder];
        auto leaves = imageMap(@"atlas.bin", 1024, true, blit);
        auto woods = highlands ? nil : imageMap(@"woods.bin", 128, true, blit);
        auto strata = highlands ? nil : imageMap(@"strata.bin", 128, true, blit);
        id<MTLTexture> scans[8];
        if (highlands) {
            int k = 0;
            for (NSString *name in @[@"Turf", @"TurfNormal", @"Shingle", @"ShingleNormal",
                                     @"Crag", @"CragNormal", @"Schist", @"Moor"])
                scans[k++] = scanMap(name, blit);
        }
        auto terrainSampler = sampler(false, 2);
        auto grain = imageMap(@"noise.bin", 256, false, blit);
        auto canopy = imageMap(@"reflection.bin", 512, true, blit);
        auto clamp = sampler(true), repeat = sampler(false);
        [blit endEncoding];

        CloudProbe cloud;
        if (clouds) {
            cloud.prepare(kind, seasonOnly ? 1 : season, argc == 7 ? atof(argv[6]) : time, (unsigned *)cloudView.contents + 7);
            globals.color.xyz *= cloud.transmission;
            cloud.bake(cb);
            if (slices) {
                unsigned first = 0;
                for (unsigned count : {1, 5, 3, 7, 2, 8, 6}) {
                    cloud.project(cb, 0, first, count);
                    first += count;
                }
                require(first == 32, "invalid cloud slice test");
            } else cloud.project(cb, 0, 0, 32);
            if (rotate || hold) {
                // Relight the same cloud at the same instant. Compare the
                // displayed blend against a sliced projection and pause copy.
                cloud.uniforms[2].x *= -1;
                cloud.uniforms[6].xyz *= V3{1.1f, .83f, .7f};
                cloud.bake(cb, true);
                unsigned group = hold ? 1 : 32;
                for (unsigned s = 0; s < 32; s += group) cloud.project(cb, 1, s, group);
                cloud.uniforms[8].w = .5f;
                if (hold) cloud.hold(cb);
            }
            if (seasonOnly) cloud.uniforms[7].x = season;
            if (cloudCost || interpolate) cloud.project(cb, 1, 0, 32, CloudProbe::interval);
            if (interpolate) {
                cloud.uniforms[4].w += .5f * CloudProbe::interval;
                cloud.uniforms[8].w = .5f;
            }
        }

        auto cull = kernel(@"CullPatches"), scatter = kernel(hard ? @"CullTufts" : @"CullTuftsSmooth");
        Buffer ids = make(4 * patchCount), dispatch = make(12), motion = make(16 * n), blend = make(4 * n);
        *(unsigned *)blend.contents = 0xfffffc00u;
        unsigned *args = (unsigned *)dispatch.contents;
        args[0] = 0; args[1] = args[2] = 1;
        Buffer visible[4], counter[4], draw[3], blades[3], parents[3], indices[3];
        for (int i = 0; i < 4; i++) {
            visible[i] = make(4 * n);
            counter[i] = make(4);
            *(unsigned *)counter[i].contents = 0;
            if (i < 3) {
                blades[i] = load([NSString stringWithFormat:@"vertices%d.bin", i]);
                parents[i] = load([NSString stringWithFormat:@"parents%d.bin", i]);
                indices[i] = load([NSString stringWithFormat:@"indices%d.bin", i]);
                draw[i] = make(20);
                unsigned *data = (unsigned *)draw[i].contents;
                data[0] = (unsigned)indices[i].length / 4;
                data[1] = data[2] = data[3] = data[4] = 0;
            }
        }
        auto ce = [cb computeCommandEncoder];
        [ce setComputePipelineState:cull];
        [ce setBuffer:patches offset:0 atIndex:0];
        [ce setBuffer:ids offset:0 atIndex:1];
        [ce setBuffer:dispatch offset:0 atIndex:2];
        [ce setBytes:&scene length:sizeof(scene) atIndex:3];
        [ce dispatchThreadgroups:MTLSizeMake((patchCount + 63) / 64, 1, 1)
            threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        [ce endEncoding];
        ce = [cb computeCommandEncoder];
        [ce setComputePipelineState:scatter];
        [ce setBuffer:ids offset:0 atIndex:0];
        [ce setBuffer:roots offset:0 atIndex:1];
        [ce setBuffer:motion offset:0 atIndex:2];
        if (!hard) [ce setBuffer:blend offset:0 atIndex:3];
        int first = hard ? 3 : 4;
        for (int i = 0; i < 4; i++) {
            [ce setBuffer:visible[i] offset:0 atIndex:first + 2 * i];
            [ce setBuffer:counter[i] offset:0 atIndex:first + 1 + 2 * i];
        }
        [ce setBytes:&scene length:sizeof(scene) atIndex:first + 8];
        [ce dispatchThreadgroupsWithIndirectBuffer:dispatch indirectBufferOffset:0
            threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        [ce endEncoding];
        blit = [cb blitCommandEncoder];
        for (int i = 0; i < 3; i++)
            [blit copyFromBuffer:counter[i] sourceOffset:0 toBuffer:draw[i] destinationOffset:4 size:4];
        [blit endEncoding];

        auto makePipeline = [&](NSString *prefix, bool leaf, int mode, bool reference = false) {
            auto vd = [MTLVertexDescriptor vertexDescriptor];
            MTLVertexFormat formats[] = {MTLVertexFormatFloat3, MTLVertexFormatFloat3,
                MTLVertexFormatUChar4Normalized, MTLVertexFormatFloat3};
            int offsets[] = {0, 12, 24, 28};
            for (int i = 0; mode != 1 && i < (mode == 2 ? 1 : 4); i++) {
                vd.attributes[i].format = formats[i];
                vd.attributes[i].offset = offsets[i];
                vd.attributes[i].bufferIndex = 5;
            }
            if (mode == 1) bladeStreams(vd);
            else vd.layouts[5].stride = mode == 2 ? sizeof(V3) : 40;
            auto pd = [MTLRenderPipelineDescriptor new];
            pd.vertexFunction = variant([prefix stringByAppendingString:@"Vertex"], leaf);
            pd.fragmentFunction = variant([prefix stringByAppendingString:@"Fragment"], leaf, mode <= 1, reference);
            pd.vertexDescriptor = vd;
            pd.colorAttachments[0].pixelFormat = mode == 3 ? MTLPixelFormatR8Unorm : fmt;
            pd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
            pd.rasterSampleCount = mode == 3 ? 1 : samples;
            NSError *err = nil;
            auto pipe = [device newRenderPipelineStateWithDescriptor:pd error:&err];
            if (!pipe) NSLog(@"%@", err);
            require(pipe != nil, "pipeline creation failed");
            return pipe;
        };
        id<MTLRenderPipelineState> stages[5] = {makePipeline(@"Surface", false, 0),
            makePipeline(@"Surface", true, 0), makePipeline(@"Channel", false, 0),
            highlands ? makePipeline(@"Fell", false, 0) : makePipeline(@"Range", false, 4),
            highlands ? nil : makePipeline(@"Range", true, 4)};
        auto air = makePipeline(clouds ? @"Cloud" : @"Atmosphere", false, 2, direct), meadow = makePipeline(@"Grass", false, 1);
        auto depthConfig = [MTLDepthStencilDescriptor new];
        depthConfig.depthCompareFunction = MTLCompareFunctionLessEqual;
        depthConfig.depthWriteEnabled = YES;
        auto depthState = [device newDepthStencilStateWithDescriptor:depthConfig];

        // One orthographic directional shadow map. Shadow-casting batches exclude the horizon,
        // river and grass. All foreground shaders receive through the URP shadow library.
        struct ShadowData { Matrix worldToShadow[5]; V4 pad[7]; V4 params; } shadows = {};
        static_assert(offsetof(ShadowData, params) == 432);
        Globals caster = globals;
        V3 lightDir = -globals.sun.xyz;
        V3 lightRight = simd_normalize(simd_cross(V3{0, 1, 0}, lightDir));
        V3 lightUp = simd_cross(lightDir, lightRight);
        caster.vp = simd_transpose(Matrix{v4(lightRight / 144.f, 0), v4(lightUp / 144.f, 0),
            v4(lightDir / 390.f, .5f), V4{0,0,0,1}});
        if (highlands) {
            auto shift = matrix_identity_float4x4;
            shift.columns[3] = v4(-eye, 1);
            caster.vp = simd_mul(caster.vp, shift);
        }
        V4 bias = {-.058f, -.062f, 1, 0};
        memcpy((char *)&caster + 2064, &bias, 16);
        memcpy((char *)&caster + 2080, &globals.sun, 16);
        Matrix uv = Matrix{V4{.5f,0,0,0}, V4{0,-.5f,0,0}, V4{0,0,1,0}, V4{.5f,.5f,0,1}};
        shadows.worldToShadow[0] = simd_mul(uv, caster.vp);
        shadows.params = {.92f, 0, 1.f / 11000.f, -3.1f};
        const int resolution = 3072;
        auto shadowDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
            width:resolution height:resolution mipmapped:NO];
        shadowDescriptor.storageMode = MTLStorageModePrivate;
        shadowDescriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        auto shadowTexture = [device newTextureWithDescriptor:shadowDescriptor];
        auto comparison = [MTLSamplerDescriptor new];
        comparison.compareFunction = MTLCompareFunctionLessEqual;
        comparison.minFilter = comparison.magFilter = MTLSamplerMinMagFilterLinear;
        comparison.sAddressMode = comparison.tAddressMode = MTLSamplerAddressModeClampToEdge;
        auto shadowSampler = [device newSamplerStateWithDescriptor:comparison];
        auto shadowPass = [MTLRenderPassDescriptor renderPassDescriptor];
        shadowPass.colorAttachments[0].texture = texture(resolution, resolution, 1, MTLPixelFormatR8Unorm, false);
        shadowPass.colorAttachments[0].storeAction = MTLStoreActionDontCare;
        shadowPass.depthAttachment.texture = shadowTexture;
        shadowPass.depthAttachment.loadAction = MTLLoadActionClear;
        shadowPass.depthAttachment.clearDepth = 1;
        shadowPass.depthAttachment.storeAction = MTLStoreActionStore;
        id<MTLRenderPipelineState> depthPipes[2] = {makePipeline(@"SurfaceShadow", false, 3),
            makePipeline(@"SurfaceShadow", true, 3)};
        auto depth = [cb renderCommandEncoderWithDescriptor:shadowPass];
        [depth setDepthStencilState:depthState];
        [depth setVertexBytes:&caster length:sizeof(caster) atIndex:0];
        [depth setVertexBytes:&light length:sizeof(light) atIndex:1];
        [depth setVertexBytes:&weather length:sizeof(weather) atIndex:2];
        [depth setFragmentBytes:&weather length:sizeof(weather) atIndex:1];
        [depth setFragmentTexture:leaves atIndex:0];
        [depth setFragmentSamplerState:clamp atIndex:0];
        unsigned triangles = 0;
        auto paint = [&](id<MTLRenderCommandEncoder> encoder, bool shadow) {
            size_t cursor = 100;
            auto read = [&]() {
                require(cursor + 4 <= world.length, "truncated fixture");
                unsigned value = *(unsigned *)((char *)world.contents + cursor);
                cursor += 4;
                return value;
            };
            while (cursor < world.length) {
                unsigned kind = read(), vertices = read();
                size_t vertexOffset = cursor;
                cursor += vertices * 40;
                unsigned count = read();
                require(kind < 5 && cursor + 4 * count <= world.length && count % 3 == 0, "invalid scene batch");
                if (shadow && kind == 2) break;
                if (count > 0) {
                    [encoder setRenderPipelineState:shadow ? depthPipes[kind == 1] : stages[kind]];
                    [encoder setVertexBuffer:world offset:vertexOffset atIndex:5];
                    if (!shadow) {
                        if (highlands) {
                            [encoder setCullMode:kind == 3 ? MTLCullModeBack : MTLCullModeNone];
                            [encoder setFragmentTexture:kind == 1 ? leaves : grain atIndex:1];
                            [encoder setFragmentSamplerState:kind == 1 ? clamp : repeat atIndex:1];
                            if (kind == 3) {
                                [encoder setFragmentTextures:scans withRange:NSMakeRange(2, 8)];
                                [encoder setFragmentSamplerState:terrainSampler atIndex:2];
                            } else if (kind == 2) {
                                [encoder setFragmentTexture:cloud.maps[0] atIndex:2];
                                [encoder setFragmentTexture:cloud.maps[0] atIndex:3];
                                [encoder setFragmentTexture:canopy atIndex:4];
                                [encoder setFragmentTexture:scans[2] atIndex:5];
                                [encoder setFragmentSamplerState:cloud.atlas atIndex:2];
                            }
                        } else if (kind >= 3) {
                            [encoder setCullMode:MTLCullModeBack];
                            [encoder setFragmentBytes:&weather length:sizeof(weather) atIndex:2];
                            [encoder setFragmentTexture:kind == 3 ? grain : woods atIndex:0];
                            [encoder setFragmentTexture:strata atIndex:1];
                            [encoder setFragmentSamplerState:repeat atIndex:1];
                            [encoder setFragmentSamplerState:kind == 3 ? repeat : clamp atIndex:0];
                        } else {
                            [encoder setFragmentTexture:kind == 1 ? leaves : grain atIndex:1];
                            [encoder setFragmentSamplerState:kind == 1 ? clamp : repeat atIndex:1];
                        }
                        triangles += count / 3;
                    }
                    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:MTLIndexTypeUInt32
                        indexBuffer:world indexBufferOffset:cursor];
                }
                cursor += count * 4;
            }
        };
        paint(depth, true);
        [depth endEncoding];
        auto image = texture(width, height, 1, fmt, true);
        auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
        auto color = rp.colorAttachments[0];
        color.texture = texture(width, height, samples, fmt, false);
        color.resolveTexture = image;
        color.loadAction = MTLLoadActionClear;
        color.clearColor = MTLClearColorMake(0, 0, 0, 1);
        color.storeAction = MTLStoreActionMultisampleResolve;
        rp.depthAttachment.texture = texture(width, height, samples, MTLPixelFormatDepth32Float, false);
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.clearDepth = 1;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;
        auto render = [cb renderCommandEncoderWithDescriptor:rp];
        [render setFrontFacingWinding:MTLWindingClockwise];
        [render setCullMode:MTLCullModeNone];
        [render setVertexBytes:&globals length:sizeof(globals) atIndex:0];
        Globals skyGlobals = globals;
        V4 center = cloud.uniforms[4];
        if (shift) {
            // Move both world-space anchors. Screen rays and sky geometry
            // remain camera-relative as in a Unity skybox.
            V4 shiftBy = {4096, 512, -8192, 0};
            skyGlobals.eye += shiftBy;
            cloud.uniforms[4] += shiftBy;
        }
        [render setFragmentBytes:&skyGlobals length:sizeof(skyGlobals) atIndex:0];
        [render setRenderPipelineState:air];
        Matrix sky = identity;
        sky.columns[3] = v4(eye, 1);
        V3 rays[] = {forward - right / fx - up / fy, forward + right * (3 / fx) - up / fy,
            forward - right / fx + up * (3 / fy)};
        [render setVertexBytes:&sky length:sizeof(sky) atIndex:1];
        [render setVertexBytes:rays length:sizeof(rays) atIndex:5];
        [render setFragmentBytes:&weather length:sizeof(weather) atIndex:1];
        [render setFragmentTexture:grain atIndex:0];
        [render setFragmentSamplerState:repeat atIndex:0];
        if (clouds) cloud.bind(render, direct, interpolate || rotate);
        [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

        cloud.uniforms[4] = center;
        [render setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
        [render setDepthStencilState:depthState];
        [render setVertexBytes:&light length:sizeof(light) atIndex:1];
        [render setVertexBytes:&weather length:sizeof(weather) atIndex:2];
        [render setFragmentBytes:&light length:sizeof(light) atIndex:1];
        [render setFragmentBytes:&shadows length:sizeof(shadows) atIndex:2];
        V4 water[] = {weather, cloud.uniforms[4], cloud.uniforms[5], cloud.uniforms[8]};
        [render setFragmentBytes:water length:sizeof(water) atIndex:3];
        [render setFragmentTexture:shadowTexture atIndex:0];
        [render setFragmentSamplerState:shadowSampler atIndex:0];
        [render setFragmentTexture:clouds ? cloud.maps[0] : grain atIndex:2];
        [render setFragmentTexture:clouds ? cloud.maps[interpolate || rotate ? 1 : 0] : grain atIndex:3];
        [render setFragmentSamplerState:clouds ? cloud.atlas : clamp atIndex:2];
        [render setFragmentTexture:canopy atIndex:4];
        [render setFragmentSamplerState:clamp atIndex:3];
        paint(render, false);
        [render setCullMode:MTLCullModeNone];
        [render setFragmentBytes:&shadows length:sizeof(shadows) atIndex:2];
        [render setFragmentTexture:shadowTexture atIndex:0];
        [render setFragmentSamplerState:shadowSampler atIndex:0];

        auto rgb = [](float r, float g, float b) {
            auto linear = [](float c) { return powf((c + 0.055f) / 1.055f, 2.4f); };
            return V4{linear(r), linear(g), linear(b), 1};
        };
        V4 material[4] = {rgb(.135f,.205f,.058f), rgb(.53f,.65f,.23f), rgb(.77f,.65f,.34f), {.44f,0,0,0}};
        if (highlands) {
            material[0] = rgb(.157f,.168f,.078f);
            material[1] = rgb(.478f,.539f,.237f);
            material[2] = rgb(.729f,.548f,.299f);
        }
        if (season == 0) {
            material[1] = rgb(.59f,.75f,.268f); material[2] = rgb(.644f,.71f,.312f);
        } else if (season == 2) {
            material[0] = rgb(.27f,.203f,.084f); material[1] = rgb(.756f,.621f,.245f); material[2] = rgb(.85f,.69f,.44f);
        } else if (season == 3) {
            material[0] = rgb(.435f,.365f,.236f); material[1] = rgb(.928f,.94f,.958f); material[2] = rgb(.837f,.734f,.52f);
        }
        const float compensation[] = {1, 1.36f, 2.45f};
        [render setRenderPipelineState:meadow];
        [render setVertexBytes:material length:sizeof(material) atIndex:1];
        [render setVertexBuffer:roots offset:0 atIndex:2];
        [render setVertexBuffer:motion offset:0 atIndex:4];
        [render setVertexBuffer:blend offset:0 atIndex:5];
        [render setFragmentBytes:material length:sizeof(material) atIndex:3];
        for (int i = 0; i < 3; i++) {
            globals.profile = {1.f / 3.75f, .009f * compensation[i], i == 2 ? .68f : .28f, hard ? 0.f : float(i + 1)};
            [render setVertexBytes:&globals length:sizeof(globals) atIndex:0];
            [render setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
            [render setVertexBuffer:visible[i] offset:0 atIndex:3];
            [render setVertexBuffer:blades[i] offset:0 atIndex:6];
            [render setVertexBuffer:parents[i] offset:0 atIndex:7];
            [render drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexType:MTLIndexTypeUInt32
                indexBuffer:indices[i] indexBufferOffset:0 indirectBuffer:draw[i] indirectBufferOffset:0];
        }
        [render endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (cb.error) NSLog(@"%@", cb.error);
        require(cb.status == MTLCommandBufferStatusCompleted, "GPU failure");
        unsigned grass = 0;
        for (int i = 0; i < 3; i++) grass += ((unsigned *)draw[i].contents)[1];
        require(grass <= n && (camera != 0 || grass > 0), "invalid grass draw");
        printf("%s • %d x %d • %u static triangles, %u visible grass tufts\n",
            device.name.UTF8String, width, height, triangles, grass);
        saveImage(image, [NSString stringWithUTF8String:argv[3]]);

        if (cloudCost) {
            auto prior = makePipeline(@"Atmosphere", false, 2);
            auto reference = makePipeline(@"Cloud", false, 2, true);
            unsigned slice = 0;
            timeClouds(camera, kind, [&](id<MTLCommandBuffer> command, unsigned mode) {
                if (mode == 0) { cloud.bake(command); return; }
                if (mode == 5) { cloud.project(command, 2, 0, 32); return; }
                if (mode == 4) cloud.project(command, 2, slice++ % 32, 1, 2 * CloudProbe::interval);
                auto e = [command renderCommandEncoderWithDescriptor:rp];
                [e setCullMode:MTLCullModeNone];
                [e setVertexBytes:&globals length:sizeof(globals) atIndex:0];
                [e setVertexBytes:&sky length:sizeof(sky) atIndex:1];
                [e setVertexBytes:rays length:sizeof(rays) atIndex:5];
                [e setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
                if (mode == 1) {
                    [e setRenderPipelineState:prior];
                    [e setFragmentBytes:&weather length:sizeof(weather) atIndex:1];
                    [e setFragmentTexture:grain atIndex:0];
                    [e setFragmentSamplerState:repeat atIndex:0];
                } else {
                    [e setRenderPipelineState:mode == 2 ? reference : air];
                    cloud.uniforms[8].w = mode == 4 ? .5f : 0;
                    cloud.bind(e, mode == 2, mode == 4);
                }
                [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [e endEncoding];
            });
        }
        if (hillCheck || hillCost) {
            auto allLayers = makePipeline(@"Fell", false, 0, true);
            measureHighlands(world, rp, image, camera, hillCost, [&](id<MTLRenderCommandEncoder> e, bool full) {
                [e setFrontFacingWinding:MTLWindingClockwise];
                [e setCullMode:MTLCullModeBack];
                [e setDepthStencilState:depthState];
                [e setRenderPipelineState:full ? allLayers : stages[3]];
                [e setVertexBytes:&globals length:sizeof(globals) atIndex:0];
                [e setVertexBytes:&light length:sizeof(light) atIndex:1];
                [e setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
                [e setFragmentBytes:&light length:sizeof(light) atIndex:1];
                [e setFragmentBytes:&shadows length:sizeof(shadows) atIndex:2];
                [e setFragmentBytes:&weather length:sizeof(weather) atIndex:3];
                [e setFragmentTexture:shadowTexture atIndex:0];
                [e setFragmentSamplerState:shadowSampler atIndex:0];
                [e setFragmentTexture:grain atIndex:1];
                [e setFragmentSamplerState:repeat atIndex:1];
                [e setFragmentTextures:scans withRange:NSMakeRange(2, 8)];
                [e setFragmentSamplerState:terrainSampler atIndex:2];
            });
        }
        if (profile) {
            MountainBatch original, dense, optimized, timber;
            auto baseline = input(@"previous.bin");
            require(memcmp(world.contents, baseline.contents, 100) == 0, "different cameras or climate");
            mountainBatches(baseline, original, nullptr);
            mountainBatches(world, optimized, &timber);
            dense.load(input(@"dense.bin"), 0);
            printf("RANGE_TRIANGLES,%u,%u,%u,%u\n", original.count/3, dense.count/3,
                optimized.count/3, timber.count/3);
            timeRanges(rp, camera, [&](id<MTLRenderCommandEncoder> encoder, unsigned treatment) {
                [encoder setFrontFacingWinding:MTLWindingClockwise];
                [encoder setDepthStencilState:depthState];
                [encoder setVertexBytes:&globals length:sizeof(globals) atIndex:0];
                [encoder setVertexBytes:&light length:sizeof(light) atIndex:1];
                [encoder setVertexBytes:&weather length:sizeof(weather) atIndex:2];
                [encoder setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
                [encoder setFragmentBytes:&light length:sizeof(light) atIndex:1];
                if (treatment == 0) {
                    [encoder setCullMode:MTLCullModeNone];
                    [encoder setRenderPipelineState:stages[0]];
                    [encoder setFragmentBytes:&shadows length:sizeof(shadows) atIndex:2];
                    [encoder setFragmentBytes:&weather length:sizeof(weather) atIndex:3];
                    [encoder setFragmentTexture:shadowTexture atIndex:0];
                    [encoder setFragmentSamplerState:shadowSampler atIndex:0];
                    [encoder setFragmentTexture:grain atIndex:1];
                    [encoder setFragmentSamplerState:repeat atIndex:1];
                    original.draw(encoder);
                } else {
                    [encoder setCullMode:MTLCullModeBack];
                    [encoder setRenderPipelineState:stages[3]];
                    [encoder setFragmentBytes:&weather length:sizeof(weather) atIndex:2];
                    [encoder setFragmentTexture:grain atIndex:0];
                    [encoder setFragmentSamplerState:repeat atIndex:0];
                    [encoder setFragmentTexture:strata atIndex:1];
                    [encoder setFragmentSamplerState:repeat atIndex:1];
                    (treatment == 1 ? dense : optimized).draw(encoder);
                    if (timber.count) {
                        [encoder setRenderPipelineState:stages[4]];
                        [encoder setFragmentTexture:woods atIndex:0];
                        [encoder setFragmentSamplerState:clamp atIndex:0];
                        timber.draw(encoder);
                    }
                }
            });
        }
    }
    return 0;
}
