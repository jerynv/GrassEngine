// node tools/compare_cloud_forms.mjs /path/to/cloud-lab/engine/forms.mjs [seed ...] > results.csv
// Baseline: lovisdotio/cloud-lab ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3.
// Time only the CPU construction calls. The JS reference also retains its
// diagnostic lobe list. Neither timing includes process startup or file I/O.
import { strict as assert } from 'node:assert';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const [source, ...args] = process.argv.slice(2);
if (!source) throw Error('Supply the Cloud Lab engine/forms.mjs file');
const seeds = args.length ? args.map(s => {
    if (!/^-?\d+$/.test(s) || Number(s) < -2147483648 || Number(s) > 4294967295)
        throw Error('Supply 32-bit integer seeds');
    return Number(s) >>> 0;
}) : [0, 1, 2, 3, 5, 8, 12, 17, 18, 42, 206, 1337, 9000, 0x7fffffff, 0x80000000, 0xffffffff];
const url = pathToFileURL(resolve(source));
const { buildForm, grid } = await import(url);
const { clouds } = await import(new URL('library.mjs', url));
const catalog = Object.entries(clouds).sort(([, a], [, b]) => a.kind - b.kind);
assert.deepEqual(grid, [112, 80, 112]);
assert.equal(catalog.length, 8);
const size = grid[0] * grid[1] * grid[2];
const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const scratch = mkdtempSync(join(tmpdir(), 'CloudForms-'));
const binary = join(scratch, 'forms');
const field = join(scratch, 'field.bin');

try {
    execFileSync(process.env.CXX || 'clang++', ['-std=c++17', '-O3', '-ffp-contract=off',
        '-Wall', '-Wextra', '-Werror', '-Wshadow', '-pedantic',
        '-I', join(root, 'Unreal/GrassEngine/Source/GrassEngine/Public'),
        join(root, 'tests/cloud_form.cpp'), '-o', binary]);
    for (const [id] of catalog) buildForm(id, 18);
    console.log('seed,cloud,voxels,cpp_ms,js_ms');
    for (const seed of seeds) {
        const lines = execFileSync(binary, ['--samples', String(seed), field], {encoding: 'utf8'}).trim().split('\n');
        assert.equal(lines.length, catalog.length);
        const data = readFileSync(field);
        assert.equal(data.length, size * catalog.length);
        for (const [id, recipe] of catalog) {
            const begin = performance.now();
            const reference = buildForm(id, seed);
            const elapsed = performance.now() - begin;
            const [kind, nativeMs, ...uniforms] = lines[recipe.kind].split(',').map(Number);
            assert.equal(kind, recipe.kind);
            assert.deepEqual(uniforms.map(Math.fround),
                [...recipe.span, recipe.center, recipe.extinction, ...reference.offset].map(Math.fround),
                'Cloud uniforms differ for ' + id + ', seed ' + seed);
            const voxels = data.subarray(kind * size, (kind + 1) * size);
            assert.equal(reference.data.length, voxels.length);
            if (!voxels.equals(reference.data)) {
                const i = voxels.findIndex((b, j) => b !== reference.data[j]);
                throw Error(id + ', seed ' + seed + ', voxel ' + i + ' expected ' + reference.data[i] + ', received ' + voxels[i]);
            }
            console.log([seed, id, size, nativeMs, elapsed.toFixed(6)].join(','));
        }
    }
    console.error('Matched all ' + (seeds.length * catalog.length * size) + ' voxels and all uniforms.');
} finally {
    rmSync(scratch, {recursive: true, force: true});
}
