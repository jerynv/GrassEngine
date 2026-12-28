// Render every highland terrain and rock batch with the package's index
// widths. Include MSAA resolve and the same frozen directional shadow input.
// No engine-side visibility rejection or shadow map generation is timed.
template<class Setup>
static void measureHighlands(Buffer world, MTLRenderPassDescriptor *pass, id<MTLTexture> image,
                             int camera, bool timed, Setup setup) {
    std::vector<MountainBatch> batches;
    size_t offset = 100;
    auto bytes = (unsigned char *)world.contents;
    unsigned triangles = 0;
    while (offset + 4 <= world.length && *(unsigned *)(bytes + offset) == 3) {
        batches.emplace_back();
        auto &batch = batches.back();
        batch.load(world, offset + 4);
        offset += 12 + 40 * batch.vertexCount + 4 * batch.count;
        triangles += batch.count / 3;
    }
    require(triangles && offset < world.length, "no highland terrain");
    auto sample = [&](bool full, int repeats) {
        @autoreleasepool {
            auto cb = [queue commandBuffer];
            for (int i = 0; i < repeats; i++) {
                auto encoder = [cb renderCommandEncoderWithDescriptor:pass];
                setup(encoder, full);
                for (auto &batch : batches) batch.draw(encoder);
                [encoder endEncoding];
            }
            [cb commit];
            [cb waitUntilCompleted];
            require(cb.status == MTLCommandBufferStatusCompleted, "highland draw failed");
            return (cb.GPUEndTime - cb.GPUStartTime) * 1000 / repeats;
        }
    };
    // Compare the complete resolved images, including edges at the branch
    // and distance transitions. Timing a partial or unlit draw is invalid.
    size_t row = image.width * 4;
    std::vector<unsigned char> pixels[2];
    for (int mode = 0; mode < 2; mode++) {
        sample(mode, 1);
        pixels[mode].resize(row * image.height);
        [image getBytes:pixels[mode].data() bytesPerRow:row
             fromRegion:MTLRegionMake2D(0, 0, image.width, image.height) mipmapLevel:0];
    }
    long long change = 0;
    int peak = 0;
    for (size_t i = 0; i < pixels[0].size(); i++) {
        int diff = abs(int(pixels[0][i]) - int(pixels[1][i]));
        peak = std::max(peak, diff);
        change += diff;
    }
    printf("HIGHLAND_CHECK,%d,%u,%d,%.9f\n", camera, triangles, peak, double(change) / pixels[0].size());
    require(peak <= 1, "skipping zero-weight terrain layers changed the picture");
    if (!timed) return;
    for (int block = -6; block < 36; block++) {
        double elapsed[2];
        for (int j = 0; j < 2; j++) {
            int mode = (block + 6 + j) % 2;
            elapsed[mode] = sample(mode, 8);
            require(elapsed[mode] > 0, "no GPU timestamps available");
        }
        if (block >= 0) printf("HIGHLAND_GPU,%d,%d,%.7f,%.7f\n", camera, block, elapsed[0], elapsed[1]);
    }
}
