// Loaded on demand. The compiled model has the same cell, stream, crown and root
// rules as the Unreal runtime. The canvas visualizes data, not a renderer capture.
const areaNames=['Alpine meadow','Boreal forest','Hardwood forest','Floodplain','River gorge','Chalk downs','Fire regrowth','Lowland fen'];
const reachNames=['River island','Deep pool','Rapids','Point bar'];
const plants=['Oak','Birch','Fir','Willow','Hazel','Juniper','Pine','Maple','Larch','Rowan','Dogwood','Elder',
              'Daisy','Poppy','Lupine','Buttercup','Yarrow','Fireweed','Bellflower','Bulrush','Fern','Heather','Stone'];
const ages=['Sapling','Mature','Veteran','Snag','Fallen','',''];
const atlas=el('atlas');
let basin,areaSeed=1337,census,locked=false,ageFilter=0;
const fmt=n=>n.toLocaleString('en-US');
function issue(message=''){
 el('issue').hidden=!message;
 el('issue').textContent=message;
}
function options(id,labels){
 for(const [idNumber,label] of labels.entries())el(id).add(new Option(label,idNumber));
}
options('habitat',areaNames);
options('reach',reachNames);
options('family',plants);
const ageButtons=ages.slice(0,5).map((name,i)=>{
 const button=document.createElement('button');
 button.append(name,document.createElement('b'),document.createElement('i'));
 button.onclick=()=>{
  ageFilter=ageFilter===i+1?0:i+1;
  paintMap();
 };
 el('stageButtons').append(button);
 return button;
});
function stageSummary(focus){
 const ptr=basin.stageCounts(focus);
 el('stages').hidden=!ptr;
 if(!ptr){ageFilter=0;return null}
 const counts=Array.from(new Int32Array(basin.memory.buffer,ptr,5));
 const total=counts.reduce((a,b)=>a+b,0);
 const shrub=[4,5,10,11].includes(focus);
 const label=focus===-1?'Trees':focus===-2?'Deadwood':plants[focus];
 el('stageTotal').textContent=label+' · '+fmt(total);
 el('stageHelp').textContent=ageFilter?'Select again to clear':'Select a stage to locate it';
 for(const [i,button] of ageButtons.entries()){
  const active=ageFilter===i+1;
  button.hidden=(focus===-2 && i<3)||(shrub && i>=3);
  button.disabled=!active && !counts[i];
  button.setAttribute('aria-pressed',active);
  button.setAttribute('aria-label',ages[i]+', '+fmt(counts[i])+' of '+fmt(total));
  button.querySelector('b').textContent=fmt(counts[i]);
  button.querySelector('i').style.width=100*counts[i]/Math.max(total,1)+'%';
 }
 return counts;
}
function initialize(){
 if(basin)return;
 const source=Uint8Array.from(atob('@@WASM@@'),c=>c.charCodeAt(0));
 const unavailable=()=>{throw new Error('System calls disabled')};
 const io={fd_close:unavailable,fd_write:unavailable,fd_seek:unavailable,poll_oneoff:unavailable};
 basin=new WebAssembly.Instance(new WebAssembly.Module(source),{wasi_snapshot_preview1:io}).exports;
 basin._initialize();
}
function mapMode(on){
 for(const id of ['atlas','mapTools','scale'])el(id).hidden=!on;
 for(const id of ['sections','rail','explore','index'])el(id).hidden=on;
 for(const [id,action] of [['prev','Previous'],['next','Next']]){
  el(id).setAttribute('aria-label',action+(on?' seed':' view'));
 }
 el('inspect').hidden=el('cross').hidden=true;
 locked=false;
 issue();
}
function hideMap(){
 mapMode(false);
}
function paintMap(){
 const focus=Number(el('family').value),layer=Number(el('layer').value),width=Number(el('extent').value);
 const [region,form,w,h,trees,shrubs,herbs]=census;
 const counts=stageSummary(focus);
 const ptr=basin.map(layer,focus,width,ageFilter);
 if(!ptr||w!==atlas.width||h!==atlas.height)throw new Error('Invalid map geometry');
 const buffer=new Uint8ClampedArray(basin.memory.buffer,ptr,w*h*4);
 atlas.getContext('2d',{alpha:false}).putImageData(new ImageData(buffer,w,h),0,0);
 const marker=ageFilter?counts[ageFilter-1]:focus===-2?census[34]+census[35]:census[8+focus];
 const name=focus===-2?'Deadwood':focus===-1?'Trees':plants[focus];
 const highlights=ageFilter?name+'  ·  '+ages[ageFilter-1]:name;
 el('title').textContent=areaNames[region]+' · '+reachNames[form];
 el('seed').textContent='Unreal map · Seed '+areaSeed;
 el('scale').textContent='↑ Upstream   ·   '+width+' m across';
 const facts=fmt(trees)+' trees  ·  '+fmt(shrubs)+' shrubs  ·  '+fmt(herbs)+' groundcover plants';
 el('subtitle').textContent=focus===-1&&!ageFilter?facts:highlights+'  ·  '+fmt(marker)+' in the full valley'+(marker?'  ·  Marked in orange':'');
 const keys=['Vegetation and channels','Sand to teal · dry to wet','Cream to green · open to shaded','Contours every 5 m'];
 el('mapLegend').textContent=keys[layer];
 el('inspect').hidden=el('cross').hidden=true;locked=false;
 issue();
}
function showMap(k){
 try{
  initialize();
  const ptr=basin.generate(k);
  areaSeed=k;
  census=new Int32Array(basin.memory.buffer,ptr,38).slice();
  el('seedKey').value=String(k);
  hideComparison();
  film.pause();film.hidden=true;photo.hidden=true;
  el('back').hidden=false;el('tour').hidden=true;
  mapMode(true);
  paintMap();
 }catch(e){
  select(view);
  el('subtitle').textContent='This viewer cannot run the map. Open the offline guide in a WebAssembly browser.';
  console.warn('Map unavailable',e.message);
 }
}
el('explore').onclick=()=>{
 const item=groups[active][view];
 const index=item.photo.startsWith('plant-')?Number(item.photo.slice(6)):active==='Oak ages'?0:-1;
 el('family').value=String(index);
 ageFilter=active==='Oak ages'?Number(item.photo.slice(6))+1:0;
 el('layer').value='0';
 el('habitat').value=el('reach').value='-1';
 showMap(item.seed);
};
el('seedForm').onsubmit=e=>{
 e.preventDefault();
 const field=el('seedKey').value.trim(),key=Number(field);
 if(!/^-?\d+$/.test(field)||key>2147483647||key< -2147483648){
  issue('Enter an integer from −2147483648 to 2147483647.');
  return;
 }
 showMap(key);
};
function match(){
 const habitat=Number(el('habitat').value),reach=Number(el('reach').value);
 const next=basin.nextSeed(areaSeed,habitat,reach);
 if(next===areaSeed){
  issue('No match in the next 4,096 seeds. Change either filter to broaden the search.');
  return;
 }
 showMap(next);
}
el('find').onclick=match;
for(const id of ['layer','extent'])el(id).onchange=paintMap;
el('family').onchange=()=>{ageFilter=0;paintMap()};
for(const id of ['reach','habitat'])el(id).onchange=()=>issue();
function inspect(e){
 const rect=atlas.getBoundingClientRect(),width=Number(el('extent').value);
 const u=(e.clientX-rect.left)/rect.width,v=(e.clientY-rect.top)/rect.height;
 const x=(u-.5)*width,y=(.5-v)*width*9/16;
 const ptr=basin.query(x,y,Number(el('family').value),ageFilter);
 if(!ptr)return;
 const [land,depth,wet,shade,dx,dy,family,age,vitality,rx,ry,burn]=new Float32Array(basin.memory.buffer,ptr,12);
 let title=Math.round(x)+' m, '+Math.round(y)+' m  ·  '+land.toFixed(1)+' m elevation';
 let details;
 if(depth>.001){
  details=depth.toFixed(2)+' m deep  ·  '+Math.hypot(dx,dy).toFixed(2)+' m/s drift';
 }else{
  details=Math.round(wet*100)+'% moisture  ·  '+Math.round(shade*100)+'% shade';
  if(burn>.05)details+='  ·  '+Math.round(100*burn)+'% burn';
 }
 if(family>=0){
  let extra=ages[age]?' · '+ages[age]:'';
  if(age<3)extra+='  ·  '+Math.round(vitality*100)+'% vitality';
  title=plants[family]+extra+'   ('+Math.round(rx)+', '+Math.round(ry)+' m)';
 }
 el('reading').textContent=title+'\n'+details;
 el('cross').style.left=100*u+'%';el('cross').style.top=100*v+'%';
 el('cross').hidden=el('inspect').hidden=false;
}
atlas.onpointermove=e=>{if(!locked)inspect(e)};
atlas.onpointerleave=()=>{if(!locked)el('inspect').hidden=el('cross').hidden=true};
atlas.onclick=e=>{
 const active=el('cross');
 const r=active.getBoundingClientRect();
 const same=Math.hypot(e.clientX-r.left-r.width/2,e.clientY-r.top-r.height/2)<9;
 if(locked&&same){locked=false;active.hidden=el('inspect').hidden=true}
 else{inspect(e);locked=true}
};
