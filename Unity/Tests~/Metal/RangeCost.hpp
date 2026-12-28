// Forward colour of the distant terrain only. Use the package's index format.
// A block contains all three treatments, with balanced order over six blocks.
struct MountainBatch {
    Buffer vertices, indices;
    unsigned count = 0, vertexCount = 0;
    MTLIndexType format = MTLIndexTypeUInt32;

    void load(Buffer scene, size_t offset) {
        auto bytes = (unsigned char *)scene.contents;
        auto read = [&]() {
            require(offset + 4 <= scene.length, "incomplete mountain fixture");
            unsigned result = *(unsigned *)(bytes + offset);
            offset += 4;
            return result;
        };
        vertexCount = read();
        size_t size = size_t(vertexCount) * 40;
        require(offset + size <= scene.length, "incomplete mountain vertex stream");
        vertices = [device newBufferWithBytes:bytes + offset length:size options:MTLResourceStorageModeShared];
        offset += size;
        count = read();
        require(offset + count * 4 <= scene.length, "incomplete mountain index stream");
        if (vertexCount <= 65535) {
            format = MTLIndexTypeUInt16;
            indices = make(count * 2);
            auto data = (unsigned short *)indices.contents;
            for (unsigned i = 0; i < count; i++) {
                unsigned index = read();
                require(index < vertexCount, "invalid short index");
                data[i] = (unsigned short)index;
            }
        } else {
            indices = [device newBufferWithBytes:bytes + offset length:count * 4 options:MTLResourceStorageModeShared];
        }
    }

    void draw(id<MTLRenderCommandEncoder> encoder) const {
        [encoder setVertexBuffer:vertices offset:0 atIndex:5];
        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:format
            indexBuffer:indices indexBufferOffset:0];
    }
};

static void mountainBatches(Buffer scene, MountainBatch &range, MountainBatch *woods) {
    size_t offset = 100;
    bool horizon = false;
    auto word = [&](size_t k) {
        require(k + 4 <= scene.length, "truncated scene");
        return *(unsigned *)((char *)scene.contents + k);
    };
    while (offset < scene.length) {
        unsigned kind = word(offset);
        offset += 4;
        if (horizon) {
            if (kind == 4 && woods != nullptr) woods->load(scene, offset);
            else {
                require(kind == (woods == nullptr ? 0 : 3), "wrong mountain batch");
                range.load(scene, offset);
            }
        }
        if (kind == 2) horizon = true;
        offset += 4 + size_t(word(offset)) * 40;
        offset += 4 + size_t(word(offset)) * 4;
    }
    require(horizon && range.count && offset == scene.length, "missing mountain batch");
}

template <class Paint>
static void timeRanges(MTLRenderPassDescriptor *pass, int camera, Paint paint) {
    const unsigned order[6][3] = {{0,1,2},{1,2,0},{2,0,1},{0,2,1},{2,1,0},{1,0,2}};
    constexpr int repeats = 24;
    for (int round = -12; round < 90; round++) {
        double timings[3];
        for (unsigned treatment : order[(round + 12) % 6]) @autoreleasepool {
            auto command = [queue commandBuffer];
            for (int i = 0; i < repeats; i++) {
                auto encoder = [command renderCommandEncoderWithDescriptor:pass];
                paint(encoder, treatment);
                [encoder endEncoding];
            }
            [command commit];
            [command waitUntilCompleted];
            require(command.status == MTLCommandBufferStatusCompleted, "range benchmark failed");
            double elapsed = command.GPUEndTime - command.GPUStartTime;
            require(elapsed > 0, "unavailable GPU timing");
            timings[treatment] = 1000 * elapsed / repeats;
        }
        if (round >= 0) printf("RANGE,%d,%d,%.7f,%.7f,%.7f\n", camera, round, timings[0], timings[1], timings[2]);
    }
}
