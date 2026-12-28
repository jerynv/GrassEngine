// Exercise the final in-browser C++ generator against the packaged native game.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const dir = path.resolve(__dirname, '../docs/valley');
const guide = JSON.parse(fs.readFileSync(path.join(dir,'field-guide.json')));
const runs = JSON.parse(fs.readFileSync(path.join(dir,'measurements/summary.json')));
const bytes = fs.readFileSync(path.join(dir,'basin.wasm'));
const mod = new WebAssembly.Module(bytes);
const disabled = () => { throw new Error('Unexpected system call'); };
const io = { fd_close:disabled, fd_seek:disabled, fd_write:disabled, poll_oneoff:disabled };
const api = new WebAssembly.Instance(mod, {wasi_snapshot_preview1:io}).exports;
api._initialize();
const generate = key => Array.from(new Int32Array(api.memory.buffer, api.generate(key), 38));
const pixels = (layer=0, family=-1, width=430, stage=0) => {
  const ptr = api.map(layer, family, width, stage);
  assert(ptr>0);
  return new Uint8Array(api.memory.buffer, ptr, 1152*648*4).slice();
};
const sample = (x,y,family=-1,stage=0) => Array.from(new Float32Array(api.memory.buffer, api.query(x,y,family,stage), 12));
const stages = family => {
  const ptr=api.stageCounts(family);
  assert(ptr>0);
  return Array.from(new Int32Array(api.memory.buffer,ptr,5));
};
assert.equal(api.map(0,-1,430,0), 0);
assert.equal(api.query(0,0,-1,0), 0);
assert.equal(api.stageCounts(-1), 0);
const original = generate(1337);
assert.deepEqual(original.slice(2,4), [1152,648]);
const bank = pixels();
assert.deepEqual(stages(0), [176,412,62,27,14]);
assert.equal(api.stageCounts(12),0);
assert.equal(api.stageCounts(22),0);
assert.equal(api.map(0,0,430,6),0);
assert.equal(api.query(0,0,0,-1),0);
// Resolve each visible marker back to the tree that was drawn. A fallen oak
// must not turn into the nearest sapling or the shrub growing beside it.
for(let age=0;age<5;++age) {
  const frame=pixels(0,0,800,age+1);
  let seen=0;
  for(let i=0;i<frame.length;i+=4){
    if(frame[i]!==255||frame[i+1]!==102||frame[i+2]!==54)continue;
    const u=(i/4)%1152,v=Math.floor(i/(4*1152));
    const [family,stage]=sample((u-576)*800/1152,(324-v)*800/1152,0,age+1).slice(6,8);
    assert.deepEqual([family,stage],[0,age]);
    if(++seen===4)break;
  }
  assert(seen>0);
}
for (let k=0; k<22; k++) {
  const plant = guide.plants['plant-'+String(k).padStart(2,'0')];
  assert.equal(original[8+k],plant.count,plant.family);
}
const types = new Set(), shapes = new Set();
for (const run of runs.filter(r=>r.resolution[1]===900)) {
  const c = generate(run.seed), n = run.population;
  assert.deepEqual(c.slice(4,8), [n.trees,n.shrubs,n.herbs,n.stones]);
  assert.equal(c[34]+c[35],n.deadwood);
  const byAge=[0,0,0,0,0], byTree=[0,0,0,0,0];
  for(let family=0;family<12;family++){
    const ages=stages(family);
    assert.equal(ages.reduce((a,b)=>a+b),c[8+family]);
    const shrub=[4,5,10,11].includes(family);
    if(shrub)assert.equal(ages[3]+ages[4],0);
    for(let i=0;i<5;i++){
      byAge[i]+=ages[i];
      if(!shrub)byTree[i]+=ages[i];
    }
  }
  assert.deepEqual(byAge,c.slice(31,36));
  assert.deepEqual(stages(-1),byTree);
  assert.equal(stages(-1).reduce((a,b)=>a+b),n.trees);
  assert.deepEqual(stages(-2),[0,0,0,c[34],c[35]]);
  types.add(c[0]); shapes.add(c[1]);
  const p = sample(0,0);
  assert(p[1]>0 && p[5]<0);
  for (let i=-100; i<=100; i+=10) {
    const q = sample(i, i*.74);
    assert(q.every(Number.isFinite) && q[2]>=0 && q[2]<=1 && q[3]>=0 && q[3]<=1);
  }
}
assert.equal(types.size,8);
assert.equal(shapes.size,4);
assert.deepEqual(generate(1337), original);
assert.deepEqual(pixels(),bank);
assert.equal(api.map(1,0,Infinity,0), 0);
assert.equal(api.query(NaN,0,-1,0),0);
for (let layer=1;layer<=3;layer++)assert.notDeepEqual(pixels(layer),bank);
assert.notDeepEqual(pixels(0,-2),bank);
assert.notDeepEqual(pixels(0,0),pixels(0,1));
assert.notDeepEqual(pixels(0,-1,240),pixels(0,-1,800));
for (let i=0; i<8; ++i) {
  const key=api.nextSeed(1337,i,-1);
  assert(key!==1337 && generate(key)[0]===i);
}
for(let i=0;i<4;i++)assert.equal(generate(api.nextSeed(-215,i===0?3:-1,i))[1],i);
assert.equal(api.nextSeed(12,7,2),12);
assert.equal(api.nextSeed(2147483647,-1,-1),-2147483648);
for(const key of [-2147483648,2147483647,-1,-72635,0]){
  const a=generate(key);
  assert(a[4]>0 && a[5]>0 && a[6]>0 && a[7]>0);
  assert.deepEqual(generate(key),a);
}
console.log('Map passed 8 native censuses, 22 families, 5 tree stages, 4 layers, replay, spatial queries, signed seeds and filters.');
