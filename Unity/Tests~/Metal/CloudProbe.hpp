// Exercise the actual Unity compute kernels, sky pass and C# uniform layout.
// The only overrides are the requested season and frozen cloud time.
struct CloudProbe {
    static constexpr float interval = 32.f / 60.f;
    V4 uniforms[9] = {};
    float transmission = 1;
    id<MTLTexture> cells, form, field, visibility, maps[3];
    id<MTLSamplerState> tile, volume, atlas;
    id<MTLComputePipelineState> densityBake, lightBake, mapBake;

    static auto grid(unsigned width, unsigned height, MTLPixelFormat format, const void *pixels = nullptr) {
        auto d = [MTLTextureDescriptor new];
        d.textureType = MTLTextureType3D;
        d.pixelFormat = format;
        d.width = d.depth = width;
        d.height = height;
        d.storageMode = pixels ? MTLStorageModeShared : MTLStorageModePrivate;
        d.usage = MTLTextureUsageShaderRead;
        if (!pixels) {
            d.usage |= MTLTextureUsageShaderWrite;
            d.mipmapLevelCount = 1 + unsigned(log2(width));
        }
        auto texture = [device newTextureWithDescriptor:d];
        require(texture != nil, "cloud volume allocation failed");
        if (pixels) {
            unsigned row = width * (format == MTLPixelFormatR8Unorm ? 1 : 4);
            [texture replaceRegion:MTLRegionMake3D(0, 0, 0, width, height, width) mipmapLevel:0 slice:0
                withBytes:pixels bytesPerRow:row bytesPerImage:row * height];
        }
        return texture;
    }

    void prepare(int kind, int season, float time, const unsigned *dimensions) {
        Buffer data = input([NSString stringWithFormat:@"cloud%d.bin", kind]);
        require(data.length == sizeof(uniforms) + 12 + 112 * 80 * 112, "invalid cloud grid");
        memcpy(uniforms, data.contents, sizeof(uniforms));
        uniforms[4].w = time;
        uniforms[7].x = season;
        auto noise = [NSData dataWithContentsOfFile:@"CloudCells.bytes"];
        require(noise.length == 96 * 96 * 96 * 4, "missing Cloud Lab noise tile");
        cells = grid(96, 96, MTLPixelFormatRGBA8Unorm, noise.bytes);
        auto size = (unsigned *)((char *)data.contents + sizeof(uniforms));
        require(size[0] % 8 == 0 && size[1] % 256 == 0, "invalid map size");
        auto image = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
            width:size[0] height:size[1] mipmapped:NO];
        image.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
        image.storageMode = MTLStorageModePrivate;
        for (auto &map : maps) map = [device newTextureWithDescriptor:image];
        memcpy(&transmission, size + 2, sizeof(transmission));
        form = grid(112, 80, MTLPixelFormatR8Unorm, size + 3);
        field = grid(dimensions[0], dimensions[1], MTLPixelFormatRGBA8Unorm);
        visibility = grid(dimensions[2], dimensions[3], MTLPixelFormatRGBA8Unorm);
        densityBake = kernel(@"CloudDensityBake");
        lightBake = kernel(@"CloudLightBake");
        mapBake = kernel(@"CloudMapBake");
        auto d = [MTLSamplerDescriptor new];
        d.sAddressMode = d.tAddressMode = d.rAddressMode = MTLSamplerAddressModeRepeat;
        d.minFilter = d.magFilter = MTLSamplerMinMagFilterLinear;
        d.mipFilter = MTLSamplerMipFilterLinear;
        tile = [device newSamplerStateWithDescriptor:d];
        if (kind != 5 && kind != 7) d.sAddressMode = d.rAddressMode = MTLSamplerAddressModeClampToEdge;
        d.tAddressMode = MTLSamplerAddressModeClampToEdge;
        volume = [device newSamplerStateWithDescriptor:d];
        d.sAddressMode = MTLSamplerAddressModeRepeat;
        atlas = [device newSamplerStateWithDescriptor:d];
    }

    void bake(id<MTLCommandBuffer> cb, bool visibilityOnly = false) {
        auto dispatch = [&](id<MTLComputePipelineState> pipeline, id<MTLTexture> target, bool first) {
            auto encoder = [cb computeCommandEncoder];
            V4 voxel = {1.f / target.width, 1.f / target.height, 1.f / target.depth, 0};
            [encoder setComputePipelineState:pipeline];
            [encoder setBytes:uniforms length:sizeof(uniforms) atIndex:0];
            [encoder setBytes:&voxel length:sizeof(voxel) atIndex:1];
            [encoder setTexture:first ? cells : field atIndex:0];
            [encoder setSamplerState:first ? tile : volume atIndex:0];
            if (first) {
                [encoder setTexture:form atIndex:1];
                [encoder setSamplerState:volume atIndex:1];
            }
            [encoder setTexture:target atIndex:first ? 2 : 1];
            [encoder dispatchThreadgroups:MTLSizeMake(target.width / 4, target.height / 4, target.depth / 4)
                threadsPerThreadgroup:MTLSizeMake(4, 4, 4)];
            [encoder endEncoding];
            auto blit = [cb blitCommandEncoder];
            [blit generateMipmapsForTexture:target];
            [blit endEncoding];
        };
        if (!visibilityOnly) dispatch(densityBake, field, true);
        dispatch(lightBake, visibility, false);
    }

    void project(id<MTLCommandBuffer> cb, int target, unsigned first, unsigned count, float timeOffset = 0) {
        auto encoder = [cb computeCommandEncoder];
        auto texture = maps[target];
        V4 tileParams[] = {{}, {1.f / texture.width, 1.f / texture.height, float(first), float(count)}};
        [encoder setComputePipelineState:mapBake];
        auto saved = uniforms[4].w;
        uniforms[4].w += timeOffset;
        [encoder setBytes:uniforms length:sizeof(uniforms) atIndex:0];
        uniforms[4].w = saved;
        [encoder setBytes:tileParams length:sizeof(tileParams) atIndex:1];
        [encoder setTexture:cells atIndex:0];
        [encoder setTexture:field atIndex:1];
        [encoder setTexture:visibility atIndex:2];
        [encoder setTexture:texture atIndex:3];
        [encoder setSamplerState:tile atIndex:0];
        [encoder setSamplerState:volume atIndex:1];
        [encoder setSamplerState:volume atIndex:2];
        [encoder dispatchThreadgroups:MTLSizeMake(texture.width / 8, texture.height / 256 * count, 1)
            threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        [encoder endEncoding];
    }

    void hold(id<MTLCommandBuffer> cb) {
        auto encoder = [cb computeCommandEncoder];
        auto destination = maps[2];
        V4 parameters[] = {{}, {0, 0, 0, uniforms[8].w}};
        [encoder setComputePipelineState:kernel(@"CloudHold")];
        [encoder setBytes:parameters length:sizeof(parameters) atIndex:0];
        [encoder setTexture:destination atIndex:0];
        [encoder setTexture:maps[0] atIndex:1];
        [encoder setTexture:maps[1] atIndex:2];
        [encoder dispatchThreadgroups:MTLSizeMake(destination.width / 8, destination.height / 8, 1)
            threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        [encoder endEncoding];
        maps[0] = destination;
        uniforms[8].w = 0;
    }

    void bind(id<MTLRenderCommandEncoder> encoder, bool direct, bool moving = false) {
        [encoder setFragmentBytes:uniforms length:sizeof(uniforms) atIndex:1];
        [encoder setFragmentTexture:cells atIndex:0];
        [encoder setFragmentTexture:direct ? field : maps[0] atIndex:1];
        [encoder setFragmentTexture:direct ? visibility : maps[moving ? 1 : 0] atIndex:2];
        [encoder setFragmentSamplerState:tile atIndex:0];
        [encoder setFragmentSamplerState:direct ? volume : atlas atIndex:1];
        [encoder setFragmentSamplerState:volume atIndex:2];
    }
};

template <class Paint>
static void timeClouds(int camera, int kind, Paint paint) {
    // Each pass occupies each slot equally often.
    constexpr unsigned count = 6;
    for (int round = -6; round < 96; round++) {
        double timings[count];
        for (unsigned slot = 0; slot < count; ++slot) @autoreleasepool {
            unsigned mode = (slot + round + 6) % count;
            auto command = [queue commandBuffer];
            int repeats = mode == 1 || mode == 3 ? 10 : 1;
            for (int i = 0; i < repeats; i++) paint(command, mode);
            [command commit];
            [command waitUntilCompleted];
            require(command.status == MTLCommandBufferStatusCompleted, "cloud benchmark failed");
            double elapsed = command.GPUEndTime - command.GPUStartTime;
            require(elapsed > 0, "unavailable GPU timing");
            timings[mode] = 1000 * elapsed / repeats;
        }
        if (round >= 0) printf("CLOUD,%d,%d,%d,%.7f,%.7f,%.7f,%.7f,%.7f,%.7f\n", camera, kind, round,
            timings[0], timings[1], timings[2], timings[3], timings[4], timings[5]);
    }
}
