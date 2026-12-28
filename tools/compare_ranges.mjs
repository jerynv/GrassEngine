// node tools/compare_ranges.mjs [--metal gpu.csv] /path/to/martini.mjs [seed ...] > skyline.csv
// node tools/compare_ranges.mjs --valley [seed ...] > sweep.csv
// node tools/compare_ranges.mjs --heights [seed ...] > scales.csv
// node tools/compare_ranges.mjs --heights=35,45,60 [seed ...] > low.csv
// For the reference implementation, unpack @mapbox/martini@0.2.0 and
// copy package/index.js to martini.mjs. Nothing is installed in either plugin.
import { execFileSync } from 'node:child_process';
import { closeSync, mkdtempSync, openSync, readFileSync, rmSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const args = process.argv.slice(2);
const metal = args[0] === '--metal' ? resolve(args.splice(0, 2)[1]) : null;
const [source, ...seeds] = args;
const heights = source === '--heights' ? Array.from({length: 25}, (_, i) => String(35 + 5*i)) :
    source?.startsWith('--heights=') ? source.slice(10).split(',') : null;
if (heights?.some(h => !/^\d+$/.test(h) || +h < 35 || +h > 155))
    throw Error('Specify heights in percent from 35 to 155');
const valleyOnly = source === '--valley' || heights !== null;
if (!source || (valleyOnly && metal)) throw Error('Only the MARTINI comparison supports --metal');
if (seeds.some(s => !/^-?\d+$/.test(s) || !Number.isSafeInteger(Number(s)) ||
                    Number(s) < -2147483648 || Number(s) > 4294967295))
    throw Error('Supply 32-bit integer seeds');
const Martini = valleyOnly ? null : (await import(pathToFileURL(resolve(source)))).default;
const here = dirname(fileURLToPath(import.meta.url));
const scratch = mkdtempSync(join(tmpdir(), 'GrassSky-'));
const program = join(scratch, 'sky');
const grid = join(scratch, 'grid.bin');
const output = join(scratch, 'triangles.bin');
const size = 257, columns = 2048;
const martini = Martini && new Martini(size);

function encode(src, file, angular) {
    const tiles = [];
    for (let base = 0; base < columns; base += size - 1) {
        const height = new Float32Array(size * size);
        for (let x = 0; x < size; ++x) {
            const offset = ((base + x) % columns + 1) * size;
            for (let y = 0; y < size; ++y) {
                // Distance weighting only influences the split criterion.
                // The evaluator always reconstructs the original world positions.
                height[y*size+x] = src[offset+y] * (angular ? 1024/src[y] : 1);
            }
        }
        tiles.push({base, tile: martini.createTile(height)});
    }
    for (const threshold of angular ? [.5, 1, 2, 3, 4, 8] : [4, 8, 16, 25, 32, 64]) {
        const batches = tiles.map(({base, tile}) => {
            const {vertices, triangles} = tile.getMesh(threshold);
            return triangles.map(index => ((base + vertices[index*2]) % columns)*size + vertices[index*2+1]);
        });
        const count = batches.reduce((total, batch) => total + batch.length, 0);
        writeSync(file, 'martini-' + threshold + (angular ? 'px' : 'm') + ' ' + count + '\n');
        for (const batch of batches) writeSync(file, batch);
    }
}

try {
    execFileSync(process.env.CXX || 'clang++', ['-std=c++17', '-O3', '-ffp-contract=off',
        '-Wall', '-Wextra', '-Werror', '-Wshadow', '-pedantic',
        '-I', join(here, '../Unreal/GrassEngine/Source/GrassEngine/Public'),
        join(here, 'compare_ranges.cpp'), '-o', program]);
    const probe = join(scratch, 'metal');
    if (metal) {
        execFileSync(process.env.CXX || 'clang++', ['-std=c++17', '-O3', '-fobjc-arc',
            '-Wall', '-Wextra', '-Werror', '-framework', 'Metal', '-framework', 'Foundation',
            join(here, 'measure_ranges.mm'), '-o', probe]);
        const file = openSync(metal, 'w');
        writeSync(file, 'seed,method,block,triangles,gpu_ms,depth_median_pct,depth_p95_pct,overlap_pixels,disagreement_pixels\n');
        closeSync(file);
    }
    console.log('seed,' + (heights ? 'percent' : 'method') + ',triangles,p50_px,p95_px,p99_px,max_px,fraction_above_1px');
    for (const key of seeds.length ? seeds : [1337, 9000, 17, 1, 0, 2, 5, 12, 206]) {
        const seed = String(Number(key) >>> 0);
        if (valleyOnly) {
            execFileSync(program, heights ? [seed, 'heights', ...heights] : [seed], {stdio: 'inherit'});
            continue;
        }
        execFileSync(program, [seed, 'source', grid]);
        const data = readFileSync(grid);
        const src = new Float32Array(data.buffer, data.byteOffset, data.byteLength / 4);
        if (src.length !== (columns + 1)*size) throw Error('Unexpected profile dimensions');
        const file = openSync(output, 'w');
        try {
            encode(src, file, false);
            encode(src, file, true);
        } finally {
            closeSync(file);
        }
        execFileSync(program, [seed, 'score', output], {stdio: 'inherit',
            env: metal ? {...process.env, GRASS_GEOMETRY_DIR: scratch} : process.env});
        if (metal) {
            const file = openSync(metal, 'a');
            try {
                execFileSync(probe, [seed, 'dense', 'valley', 'rings-200', 'rings-256',
                    'martini-1px', 'martini-2px', 'martini-3px', 'martini-25m'],
                {cwd: scratch, stdio: ['ignore', file, 'inherit']});
            } finally {
                closeSync(file);
            }
        }
    }
} finally {
    rmSync(scratch, {force: true, recursive: true});
}
