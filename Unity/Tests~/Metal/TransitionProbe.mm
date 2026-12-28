// Standalone checks for temporal stability and coverage at a topology switch.
// Use the package compute and forward entry points with a controlled camera sweep.
#define main MeadowProbeMain
#include "MetalProbe.mm"
#undef main

static constexpr int count = 16384;
static constexpr float stride = .005f;
static constexpr float slopeCode = 1023 + 2048 * 1023;

static float smooth(float lo, float hi, float x) {
    float t = std::clamp((x - lo) / (hi - lo), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

static void sweep(bool ortho) {
    // Each lane is the same planted tuft observed 5 mm farther away. Repeat the
    // dispatch with new wind and frame values so a time-dependent fade fails.
    Buffer roots = make(32 * count), patches = make(4 * count / 64);
    Buffer motion = make(16 * count), blend = make(4 * count);
    Buffer list[4], counter[4];
    for (int i = 0; i < 4; ++i) {
        list[i] = make(4 * count);
        counter[i] = make(4);
    }
    for (int i = 0; i < count / 64; ++i) ((unsigned *)patches.contents)[i] = i;
    auto *tufts = (V4 *)roots.contents;
    for (int i = 0; i < count; ++i) {
        tufts[2 * i] = {0, 0, stride * (i + 1), .42f};
        tufts[2 * i + 1] = {1, 0, slopeCode, .62f};
    }

    auto program = kernel(@"CullTuftsSmooth");
    Scene scene = {};
    scene.viewer.w = 74;
    scene.forward = {0, 0, 1, ortho ? 36.f : 840.f};
    scene.lod = {38, 13, float(ortho), .24f};
    scene.limits = {1.55f, 12, 97, .48f};
    scene.wind = {1, 0, 2, 2.4f};
    std::vector<unsigned> reference(count);
    for (int pass = 0; pass < 2; ++pass) {
        auto cb = [queue commandBuffer];
        auto ce = [cb computeCommandEncoder];
        [ce setComputePipelineState:program];
        [ce setBuffer:patches offset:0 atIndex:0];
        [ce setBuffer:roots offset:0 atIndex:1];
        [ce setBuffer:motion offset:0 atIndex:2];
        [ce setBuffer:blend offset:0 atIndex:3];
        for (int i = 0; i < 4; ++i) {
            *(unsigned *)counter[i].contents = 0;
            [ce setBuffer:list[i] offset:0 atIndex:4 + 2 * i];
            [ce setBuffer:counter[i] offset:0 atIndex:5 + 2 * i];
        }
        [ce setBytes:&scene length:sizeof(scene) atIndex:12];
        [ce dispatchThreadgroups:MTLSizeMake(count / 64, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        [ce endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        require(!cb.error, "sweep dispatch failed");
        scene.wind.z += 4.75f;
        scene.limits.z += 1;

        std::vector<int> slot(count, -1), casts(count);
        for (int i = 0; i < 4; ++i) {
            unsigned n = *(unsigned *)counter[i].contents;
            require(n <= count, "counter overflow");
            for (unsigned j = 0; j < n; ++j) {
                unsigned id = ((unsigned *)list[i].contents)[j];
                require(id < count, "out-of-bounds ID");
                if (i == 3) ++casts[id];
                else {
                    require(slot[id] == -1, "duplicate visible tuft");
                    slot[id] = i;
                }
            }
        }
        const float seed = 137.91f - 137, range = 74 * (.84f + .16f * seed);
        const float castRange = 12 * (.83f + .17f * seed);
        int lastLevel = -1, detail = 0, cover = 2047, shadow = 2047, changes = 0;
        int maxDetail = 0, maxCover = 0, maxShadow = 0;
        for (int i = 0; i < count; ++i) {
            float d = tufts[2 * i].z;
            require(casts[i] == int(d < castRange), "unexpected shadow membership");
            require((slot[i] != -1) == (d < range), "unexpected distance membership");
            if (slot[i] < 0) continue;
            unsigned bits = ((unsigned *)blend.contents)[i];
            if (pass == 0) reference[i] = bits;
            else require(bits == reference[i], "shape depends on time or frame");
            int nextDetail = bits & 1023u, nextCover = (bits >> 10) & 2047u, nextShadow = bits >> 21;
            float px = .42f * scene.forward.w * (.85f + .3f * seed) / (ortho ? 1 : std::max(.05f, d));
            float phase = 2 - smooth(38, 38 * 1.37f, px) - smooth(13, 13 * 1.52f, px);
            require(slot[i] == (px >= 38 ? 0 : px >= 13 ? 1 : 2), "wrong level");
            require(std::abs(nextDetail - phase * 511) < .6f &&
                    std::abs(nextCover - 2047 * smooth(0, .45f, 1 - d / range)) < .6f &&
                    std::abs(nextShadow - 2047 * smooth(0, .44f, 1 - d / castRange)) < .6f,
                    "shape disagrees with projected height or range");
            if (i > 0) {
                require(nextDetail >= detail && nextCover <= cover && nextShadow <= shadow, "non-monotone fade");
                maxDetail = std::max(maxDetail, nextDetail - detail);
                maxCover = std::max(maxCover, cover - nextCover);
                maxShadow = std::max(maxShadow, shadow - nextShadow);
                if (slot[i] != lastLevel) {
                    require(detail == slot[i] * 511 && nextDetail == detail, "switch before morph endpoint");
                    ++changes;
                }
                if (!casts[i] && casts[i - 1]) require(!shadow, "caster dropped before fade");
            }
            lastLevel = slot[i];
            detail = nextDetail;
            cover = nextCover;
            shadow = nextShadow;
        }
        require(!cover && !shadow && changes == (ortho ? 0 : 2), "incomplete sweep");
        require(maxDetail <= 2 && maxCover <= 1 && maxShadow <= 3, "fade step too large");
        if (pass == 1)
            printf("%s: %d x 5 mm, %d switches, max step detail %d/511, cover %d/2047, shadow %d/2047. "
                   "Both fades reach zero before culling. Repeat time-independent.\n",
                   ortho ? "Orthographic" : "Perspective", count, changes, maxDetail, maxCover, maxShadow);
    }
}

using Pixels = std::vector<unsigned char>;
static void handoff() {
    // Magnify a single bent tuft. Compare two meshes at exactly the same LOD
    // boundary, with a fixed view, sun, pressure and 4x resolved coverage.
    constexpr int edge = 512;
    constexpr MTLPixelFormat fmt = MTLPixelFormatRGBA8Unorm_sRGB;
    auto vd = [MTLVertexDescriptor vertexDescriptor];
    bladeStreams(vd);
    auto pd = [MTLRenderPipelineDescriptor new];
    pd.vertexFunction = shader(@"GrassVertex");
    pd.fragmentFunction = shader(@"GrassFragment");
    pd.vertexDescriptor = vd;
    pd.colorAttachments[0].pixelFormat = fmt;
    pd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
    pd.rasterSampleCount = 4;
    NSError *error = nil;
    auto pipeline = [device newRenderPipelineStateWithDescriptor:pd error:&error];
    if (!pipeline) NSLog(@"%@", error);
    require(pipeline != nil, "forward pipeline failed");
    pd.vertexFunction = shader(@"ShadowVertex");
    pd.fragmentFunction = shader(@"ShadowFragment");
    auto shadow = [device newRenderPipelineStateWithDescriptor:pd error:&error];
    if (!shadow) NSLog(@"%@", error);
    require(shadow != nil, "shadow pipeline failed");

    auto depth = [MTLDepthStencilDescriptor new];
    depth.depthCompareFunction = MTLCompareFunctionLessEqual;
    depth.depthWriteEnabled = YES;
    auto depthState = [device newDepthStencilStateWithDescriptor:depth];
    auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
    auto color = rp.colorAttachments[0];
    color.texture = texture(edge, edge, 4, fmt, false);
    color.resolveTexture = texture(edge, edge, 1, fmt, true);
    color.loadAction = MTLLoadActionClear;
    color.clearColor = MTLClearColorMake(0, 0, 0, 0);
    color.storeAction = MTLStoreActionMultisampleResolve;
    rp.depthAttachment.texture = texture(edge, edge, 4, MTLPixelFormatDepth32Float, false);
    rp.depthAttachment.loadAction = MTLLoadActionClear;
    rp.depthAttachment.clearDepth = 1;
    rp.depthAttachment.storeAction = MTLStoreActionDontCare;
    Buffer vertices[3], parents[3], indices[3];
    for (int i = 0; i < 3; ++i) {
        vertices[i] = load([NSString stringWithFormat:@"vertices%d.bin", i]);
        parents[i] = load([NSString stringWithFormat:@"parents%d.bin", i]);
        indices[i] = load([NSString stringWithFormat:@"indices%d.bin", i]);
    }

    Globals globals = {};
    globals.vp = simd_transpose(Matrix{V4{2.38f, 0, 0, 0}, V4{0, 2.94f, .54f, -.56f},
                                       V4{0, -.29f, 1, .54f}, V4{0, 0, 0, 1}});
    globals.eye = {0, .56f, -2, 1};
    globals.sun = v4(simd_normalize(V3{.54f, .55f, .64f}), 0);
    globals.color = {1.45f, 1.28f, 1.01f, 1};
    Lighting light = {};
    light.data.z = 1;
    light.sh[0].w = .24f;
    light.sh[1].w = .30f;
    light.sh[2].w = .40f;
    V4 material[] = {{.016f, .035f, .005f, 1}, {.243f, .38f, .043f, 1}, {.554f, .38f, .095f, 1}, {.44f}};
    float width[] = {.007f, .007f * 1.36f, .007f * 2.45f};
    unsigned index = 0;
    V4 root[] = {{0, 0, 0, .42f}, {1, 0, slopeCode, .62f}};
    V4 wind = {.21f, -.12f, .16f, 97};

    auto frame = [&](int lod, float slot, unsigned packed) {
        globals.profile = {1.f / 6, width[lod], lod == 2 ? .68f : .28f, slot};
        bool caster = slot == 4;
        // ShadowFragment returns black, so a white clear records caster coverage.
        color.clearColor = caster ? MTLClearColorMake(1, 1, 1, 1) : MTLClearColorMake(0, 0, 0, 0);
        auto cb = [queue commandBuffer];
        auto re = [cb renderCommandEncoderWithDescriptor:rp];
        [re setRenderPipelineState:caster ? shadow : pipeline];
        [re setDepthStencilState:depthState];
        [re setFrontFacingWinding:MTLWindingClockwise];
        [re setCullMode:MTLCullModeNone];
        if (caster) {
            struct Caster { Globals common; V4 direction; } pass = {globals, globals.sun};
            static_assert(offsetof(Caster, direction) == 2112);
            V4 bias = {-.004f, -.028f, 1, 0};
            memcpy((char *)&pass + 2064, &bias, sizeof(bias));
            [re setVertexBytes:&pass length:sizeof(pass) atIndex:0];
        } else {
            [re setVertexBytes:&globals length:sizeof(globals) atIndex:0];
            [re setVertexBytes:material length:sizeof(material) atIndex:1];
            [re setFragmentBytes:&globals length:sizeof(globals) atIndex:0];
            [re setFragmentBytes:&light length:sizeof(light) atIndex:1];
            [re setFragmentBytes:material length:sizeof(material) atIndex:2];
        }
        int base = caster ? 1 : 2;
        [re setVertexBytes:root length:sizeof(root) atIndex:base];
        [re setVertexBytes:&index length:sizeof(index) atIndex:base + 1];
        [re setVertexBytes:&wind length:sizeof(wind) atIndex:base + 2];
        [re setVertexBytes:&packed length:sizeof(packed) atIndex:base + 3];
        [re setVertexBuffer:vertices[lod] offset:0 atIndex:6];
        [re setVertexBuffer:parents[lod] offset:0 atIndex:7];
        [re drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:indices[lod].length / 4
             indexType:MTLIndexTypeUInt32 indexBuffer:indices[lod] indexBufferOffset:0];
        [re endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        require(!cb.error, "handoff rendering failed");
        Pixels pixels(edge * edge * 4);
        [color.resolveTexture getBytes:pixels.data() bytesPerRow:edge * 4
            fromRegion:MTLRegionMake2D(0, 0, edge, edge) mipmapLevel:0];
        if (caster) for (auto &v : pixels) v = 255 - v;
        return pixels;
    };
    auto empty = [](const Pixels &pixels) {
        return std::all_of(pixels.begin(), pixels.end(), [](unsigned char v) { return v == 0; });
    };
    require(empty(frame(2, 3, 2047u << 21)), "visible coverage survives cull");
    require(empty(frame(1, 4, 2047u << 10)), "shadow profile survives cull");
    require(!empty(frame(1, 4, 2047u << 21)), "shadow profile lost at full strength");
    printf("Forward and biased shadow caster fully disappear at zero profile.\n");

    // Hold the matrices and wind still. A valid previous shape must produce
    // motion on its own. A stale history tag must reject that same old shape.
    auto velocities = texture(edge, edge, 1, MTLPixelFormatRG32Float, true);
    auto velocityPass = [MTLRenderPassDescriptor renderPassDescriptor];
    velocityPass.colorAttachments[0].texture = velocities;
    velocityPass.colorAttachments[0].loadAction = MTLLoadActionClear;
    velocityPass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
    velocityPass.colorAttachments[0].storeAction = MTLStoreActionStore;
    // The velocity stage uses one more history buffer at slot 6.
    MTLVertexDescriptor *velocityLayout = [vd copy];
    velocityLayout.layouts[8].stride = 44;
    velocityLayout.layouts[6].stride = 0;
    for (int i = 0; i < 4; ++i) velocityLayout.attributes[i].bufferIndex = 8;
    pd.vertexDescriptor = velocityLayout;
    pd.vertexFunction = shader(@"VelocityVertex");
    pd.fragmentFunction = shader(@"VelocityFragment");
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatRG32Float;
    pd.depthAttachmentPixelFormat = MTLPixelFormatInvalid;
    pd.rasterSampleCount = 1;
    auto velocityPipeline = [device newRenderPipelineStateWithDescriptor:pd error:&error];
    if (!velocityPipeline) NSLog(@"%@", error);
    require(velocityPipeline != nil, "velocity pipeline failed");
    auto velocity = [&](unsigned now, unsigned previous, float previousTag) {
        globals.profile = {1.f / 6, width[1], .28f, 2};
        memcpy((char *)&globals + 1424, &globals.vp, sizeof(Matrix));
        memcpy((char *)&globals + 1488, &globals.vp, sizeof(Matrix));
        memcpy((char *)&globals + 2084, &previousTag, sizeof(previousTag));
        V4 draw[43] = {};
        draw[42].y = 1;
        auto cb = [queue commandBuffer];
        auto re = [cb renderCommandEncoderWithDescriptor:velocityPass];
        [re setRenderPipelineState:velocityPipeline];
        [re setCullMode:MTLCullModeNone];
        [re setVertexBytes:&globals length:sizeof(globals) atIndex:0];
        [re setVertexBytes:root length:sizeof(root) atIndex:1];
        [re setVertexBytes:&index length:sizeof(index) atIndex:2];
        [re setVertexBytes:&wind length:sizeof(wind) atIndex:3];
        [re setVertexBytes:&wind length:sizeof(wind) atIndex:4];
        [re setVertexBytes:&now length:sizeof(now) atIndex:5];
        [re setVertexBytes:&previous length:sizeof(previous) atIndex:6];
        [re setVertexBuffer:parents[1] offset:0 atIndex:7];
        [re setVertexBuffer:vertices[1] offset:0 atIndex:8];
        [re setFragmentBytes:draw length:sizeof(draw) atIndex:0];
        [re drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:indices[1].length / 4
             indexType:MTLIndexTypeUInt32 indexBuffer:indices[1] indexBufferOffset:0];
        [re endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        require(!cb.error, "velocity rendering failed");
        std::vector<float> motion(edge * edge * 2);
        [velocities getBytes:motion.data() bytesPerRow:edge * 8
            fromRegion:MTLRegionMake2D(0, 0, edge, edge) mipmapLevel:0];
        float peak = 0;
        for (float component : motion) {
            require(std::isfinite(component), "non-finite velocity");
            peak = std::max(peak, std::abs(component));
        }
        return peak;
    };
    unsigned neutral = 0xfffffc00u | 511u;
    require(velocity(neutral, neutral, 97) < 1e-5f && velocity(neutral, 511u, 96) < 1e-5f,
            "stationary or stale history produced motion");
    require(velocity(neutral, neutral + 64, 97) > .001f && velocity(neutral, neutral - (211u << 10), 97) > .001f,
            "valid detail or distance history produced no motion");
    printf("Velocity responds to detail and range changes. Stationary and stale history produce zero motion.\n");

    for (int lod = 0; lod < 2; ++lod) {
        double residual[2][2] = {}, target = 0;
        for (int i = 0; i < 4; ++i) {
            root[1].x = cosf(i * 1.59f);
            root[1].y = sinf(i * 1.59f);
            unsigned endpoint = 0xfffffc00u | (lod + 1) * 511u;
            auto to = frame(lod + 1, lod + 2, endpoint);
            for (int k = 3; k < to.size(); k += 4) target += to[k];
            for (int smooth = 0; smooth <= 1; ++smooth) {
                auto from = frame(lod, smooth ? lod + 1 : 0, endpoint);
                for (int k = 0; k < to.size(); ++k)
                    residual[smooth][(k % 4) == 3] += std::abs(int(to[k]) - int(from[k]));
            }
        }
        require(target > 1000000, "too few covered pixels");
        require(residual[0][1] > .15 * target && residual[1][1] < .01 * target &&
                residual[1][0] < .03 * target, "handoff residual too large");
        printf("%s: alpha residual %.3f%% -> %.3f%%, RGB residual %.3f%% -> %.3f%% "
               "(4 yaw angles, 512 square, 4x MSAA).\n", lod ? "Mid to far" : "Near to mid",
               100 * residual[0][1] / target, 100 * residual[1][1] / target,
               100 * residual[0][0] / (3 * target), 100 * residual[1][0] / (3 * target));
    }
}

int main() {
    @autoreleasepool {
        device = MTLCreateSystemDefaultDevice();
        require(device != nil, "No Metal device");
        queue = [device newCommandQueue];
        printf("%s, isolated grass transition checks\n", [device.name UTF8String]);
        sweep(false);
        sweep(true);
        handoff();
    }
    return 0;
}
