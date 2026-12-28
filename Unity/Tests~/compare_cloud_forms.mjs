// node compare_cloud_forms.mjs /path/to/cloud-lab/engine/forms.mjs /path/to/MeadowChecks.dll
import { strict as assert } from 'node:assert';
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const [forms, assembly] = process.argv.slice(2);
if (!forms || !assembly) throw Error('Supply the upstream forms.mjs and compiled MeadowChecks.dll');
const source = pathToFileURL(forms);
const { buildForm, grid } = await import(source);
const { clouds } = await import(new URL('library.mjs', source));
const cells = readFileSync(new URL('../Runtime/Resources/GrassEngine/CloudCells.bytes', import.meta.url));
assert(cells.equals(readFileSync(new URL('cells.dat', source))), 'Cellular tile differs');
const seeds = [0, 1, 2, 3, 5, 8, 12, 17, 18, 42, 206, 1337, 9000, 2147483647, -2147483648, -1];
const size = grid[0] * grid[1] * grid[2];
assert.equal(Object.keys(clouds).length, 8);
for (const seed of seeds) {
    const bytes = execFileSync('dotnet', [assembly, '--cloud-forms', String(seed)], {maxBuffer: 12 * 1024 * 1024});
    assert.equal(bytes.length, 8 * (32 + size));
    for (const [id, recipe] of Object.entries(clouds)) {
        const {data, offset} = buildForm(id, seed);
        const start = recipe.kind * (32 + size);
        const params = [...recipe.span, recipe.center, recipe.extinction, ...offset];
        params.forEach((v, i) => assert.equal(bytes.readFloatLE(start + i * 4), Math.fround(v),
            id + ' seed ' + seed + ' parameter ' + i));
        assert(bytes.subarray(start + 32, start + 32 + size).equals(data), id + ' seed ' + seed + ' voxel mismatch');
    }
}
console.log('Matched the noise tile, all uniforms and ' + seeds.length * 8 * size + ' voxels.');
