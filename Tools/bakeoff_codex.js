// Silver Point. Run with Node from any directory after placing base_* in Saved/MountScan.
'use strict';
const fs = require('fs');
const path = require('path');
const dir = path.join(__dirname, '..', 'Saved', 'MountScan');
const library = fs.readFileSync(path.join(__dirname, 'mount_profile.js'), 'utf8').split('// ---------------------------------------------------------------- run')[0];
const { load, sampler, pits, wetAt } = new Function('require', 'process', '__dirname',
  library + '\nreturn {load, sampler, pits, wetAt};')(require, { argv: [] }, __dirname);
const data = load('base');
const tag = 'codex';
const crownScale = 0.79;
const { mount: grid, world, mid, wayIn } = data.meta;
const N = grid.ny, count = grid.nx * N;
const step = grid.step / 100;
const localX = k => (grid.x0 + Math.floor(k / N) * grid.step - mid[0]) / 100;
const localY = k => (grid.y0 + (k % N) * grid.step - mid[1]) / 100;
const base = Float64Array.from(data.mount, z => z / 100);
const clip = t => Math.max(0, Math.min(1, t));
const mix = (a, b, t) => a + t * (b - a);
function ease(lo, hi, v) {
  const t = clip((v - lo) / (hi - lo));
  return t * t * (3 - 2 * t);
}
function noise(x, y, seed) {
  const i = Math.floor(x), j = Math.floor(y);
  function hash(a, b) {
    let n = Math.imul(a, 374761393) ^ Math.imul(b, 668265263) ^ Math.imul(seed, 1597334677);
    n = Math.imul(n ^ (n >>> 13), 1274126177);
    return ((n ^ (n >>> 16)) >>> 0) / 2147483648 - 1;
  }
  const u = ease(0, 1, x - i), v = ease(0, 1, y - j);
  return mix(mix(hash(i, j), hash(i+1, j), u), mix(hash(i, j+1), hash(i+1, j+1), u), v);
}

// Survey marks in metres, relative to the village, in world X/Y. The high ridge
// turns at the summit. Three unequal descending buttresses enclose two hanging
// bowls. The far side has a lower shoulder connected through the village shelf.
const marks = [
  // Crown, saddle, back summit and the long tail of the divide.
  [-147,-24,254],[-157,-13,266],[-162,-3,275],[-171,7,287],[-179,18,274],
  [-191,31,256],[-200,48,243],[-217,61,233],[-225,80,206],[-246,93,185],
  [-271,110,153],[-292,131,117],[-310,148,91],[-330,167,63],[-362,191,40],
  // Near spur: a broken, convex snow shoulder; the long runout below is talus.
  [-149,-33,268],[-158,-45,254],[-165,-56,243],[-183,-65,224],[-192,-81,204],
  [-210,-94,178],[-223,-115,148],[-249,-131,115],[-274,-151,86],[-311,-183,55],
  [-345,-204,41],[-163,-71,204],[-189,-105,158],[-215,-146,112],[-256,-188,76],
  // West face and the separate lower rib on its left.
  [-178,-29,239],[-198,-36,210],[-218,-40,183],[-246,-36,161],[-264,-46,143],
  [-291,-56,119],[-321,-69,88],[-351,-70,62],[-386,-84,43],
  [-201,-11,218],[-220,-2,193],[-244,5,166],[-280,8,130],[-312,4,102],
  [-217,24,222],[-234,29,202],[-245,41,193],[-268,43,169],[-290,51,145],
  [-306,61,132],[-331,66,105],[-359,76,74],[-390,79,48],
  [-232,62,197],[-263,69,162],[-297,85,125],[-333,111,91],
  // Inner cirque, moraine and the old ledge face.
  [-133,-12,247],[-126,8,233],[-132,23,236],[-151,40,220],[-169,59,165],
  [-180,87,130],[-200,116,92],[-228,153,64],[-272,197,43],
  [-167,25,232],[-175,40,213],[-192,65,183],[-206,88,149],
  [-104,11,229],[-104,36,210],[-117,55,192],[-124,77,158],[-145,104,124],
  [-166,137,88],[-192,173,65],[-235,212,43],
  [-77,57,216],[-88,86,166],[-88,113,116],[-120,146,87],[-139,183,60],
  [-63,102,150],[-56,134,84],[-78,169,59],[-100,210,41],
  // The village face and secondary divide, pitched away from the main crown.
  [-73,-36,224],[-97,-52,221],[-127,-53,234],[-138,-48,245],
  [-111,-79,196],[-153,-103,181],[-173,-147,135],
  [0,0,230],[0,-76,217],[66,-69,224],[84,-31,224],[74,29,229],[37,72,225],
  [69,61,227],[90,70,234],[112,84,250],[125,106,223],[144,125,178],[170,156,119],
  [199,177,88],[226,204,60],[256,243,43],
  [95,31,245],[116,44,279],[135,47,312],[150,42,300],[164,38,282],
  [181,44,263],[206,49,235],[231,59,208],[260,62,150],[283,79,128],
  [307,83,104],[339,99,78],[374,104,52],
  [126,65,275],[153,77,236],[176,89,198],[207,114,145],[249,144,92],
  [94,-5,230],[125,-3,245],[155,2,249],[183,-9,216],[209,-21,188],
  [239,-30,153],[264,-47,129],[291,-56,104],[331,-63,77],[366,-71,50],
  [157,19,260],[193,19,217],[227,15,180],[270,3,119],[315,-9,89],
  [79,94,181],[90,118,143],[108,145,105],[135,184,76],[174,224,55],
  [44,98,149],[46,132,85],[58,157,65],[60,194,42],
  [-13,88,210],[0,116,122],[-5,152,55],[11,183,34]
];

// A triangulated control surface preserves the order of these landmarks.
// Slightly bend the coordinate grid before sampling, then round the joints.
function circle(a, b, c) {
  const bx = b[0]-a[0], by = b[1]-a[1], cx = c[0]-a[0], cy = c[1]-a[1];
  const d = 2 * (bx*cy - by*cx);
  if (Math.abs(d) < 1e-8) return null;
  const ab = bx*bx + by*by, ac = cx*cx + cy*cy;
  const x = a[0] + (cy*ab - by*ac)/d, y = a[1] + (bx*ac - cx*ab)/d;
  return { x, y, radius2: (x-a[0])**2 + (y-a[1])**2 };
}
// Extend the road-facing rib into the main divide. The protected village is
// a shoulder below this crest; the opposing ridge dies down toward the bench.
for(const p of marks) {
  if(p[0]>0) {
    p[2]-=42*Math.exp(-(((p[0]-139)/108)**2 + ((p[1]-45)/74)**2));
  } else {
    const lift=33*Math.exp(-(((p[0]+185)/62)**2 + ((p[1]-22)/46)**2));
    p[2]+=lift;
  }
}
marks.push([-198,22,318],[-208,20,309],[-215,16,298],[-227,13,294],[-240,8,279],
  [-255,5,260],[-268,1,238],[-289,1,211],[-312,-2,176],[-333,-4,148],
  [-202,9,298],[-209,-5,280],[-218,-19,254],[-230,-33,222],[-249,-51,187],
  [-275,-72,143],[-304,-86,99],[-170,59,180],[103,11,224],[118,24,231],
  [148,51,258],[167,59,282],[182,64,269],[197,65,255],[204,76,235],[225,83,214],
  [-180,0,285],[-190,2,297],[-212,33,293],[-225,25,294],[-251,25,257],
  [-213,-9,280],[-235,-6,255],[-287,-7,208],[-305,34,184],
  [-197,20,328],[-199,8,315],[-200,34,307],[-211,17,316],[-188,27,319],
  [-165,28,278],[-162,12,285],[-145,37,263],[-125,34,248]);
for (const mark of marks) {
  const [x, y, z] = mark;
  if (x < 0) mark[2] = z - (1 - crownScale) * Math.max(0, z - 203) * ease(78, 133, Math.hypot(x, y));
  else mark[2] -= 9 * Math.exp(-(((x-136)/42)**2 + ((y-47)/39)**2));
}
marks.push([133,51,239],[149,59,245],[160,58,255],[172,60,261],
  [183,65,256],[195,71,248],[207,76,240],[225,78,218],
  [152,79,240],[168,76,253],[183,79,251],[196,90,233],[212,106,205],
  [150,38,245],[174,43,255],[187,49,254],[201,50,247],[221,46,229],
  [181,24,247],[199,24,241],[219,15,224],[240,22,211],[239,87,200],[266,92,171],
  [146,-24,222],[161,-14,239],[179,-4,245],[193,-10,235],[212,-18,217],
  [150,-56,209],[164,-44,220],[177,-34,227],[198,-34,214],[217,-41,196],
  [154,-81,174],[175,-69,196],[182,-53,211],[206,-60,184],
  [220,-51,194],[230,-41,200],[241,-30,208],[246,-16,217],[246,-2,217],
  [240,-59,189],[254,-50,193],[264,-35,190],[274,-20,189],[280,1,175],
  [270,-57,157],[284,-47,177],[296,-31,173],[305,-15,146],[309,8,140],
  [284,-68,128],[301,-53,167],[300,-42,173],[315,-42,155],[318,-48,148],
  [332,-39,121],[336,-20,100]);
const H = sampler(data);
for (let a = 0; a < 48; a++) {
  const phi = a * Math.PI / 24, x = 430*Math.cos(phi), y = 430*Math.sin(phi);
  marks.push([x, y, H(mid[0]+100*x, mid[1]+100*y)/100]);
}
for (const [x,y] of [[-262,-253],[-203,-243],[-116,-212],[0,-290],[84,-235],[189,-165],[280,-141],[313,-204],[-275,240],[0,227],[125,255],[270,228]]) {
  marks.push([x,y,H(mid[0]+100*x,mid[1]+100*y)/100]);
}
const realCount = marks.length;
marks.push([-4000,-2500,0],[4000,-2500,0],[0,5000,0]);
function face(i,j,k) {
  const disk = circle(marks[i],marks[j],marks[k]);
  return disk && { ids:[i,j,k], ...disk };
}
let triangles = [face(realCount,realCount+1,realCount+2)];
for (let i=0;i<realCount;i++) {
  const [x,y] = marks[i], edges = new Map();
  triangles = triangles.filter(t => {
    if ((x-t.x)**2 + (y-t.y)**2 > t.radius2+1e-7) return true;
    for (let q=0;q<3;q++) {
      const a=t.ids[q], b=t.ids[(q+1)%3], key=Math.min(a,b)*marks.length+Math.max(a,b);
      if (edges.has(key)) edges.delete(key); else edges.set(key,[a,b]);
    }
    return false;
  });
  for (const [a,b] of edges.values()) {
    const t=face(a,b,i);
    if(t) triangles.push(t);
  }
}
const surface = Float64Array.from(base);
const tiles = new Map();
const tile = (i,j) => (i+32)*100+j+32;
for (const {ids} of triangles) {
  if (ids.some(i=>i>=realCount)) continue;
  const [a,b,c]=ids.map(i=>marks[i]);
  const indices = [0,1].map(d => [Math.floor(Math.min(a[d],b[d],c[d])/40), Math.floor(Math.max(a[d],b[d],c[d])/40)]);
  for (let i=indices[0][0];i<=indices[0][1];i++) for(let j=indices[1][0];j<=indices[1][1];j++){
    const key=tile(i,j);
    if(!tiles.has(key)) tiles.set(key,[]);
    tiles.get(key).push([a,b,c]);
  }
}
for(let k=0;k<count;k++){
  const x=localX(k), y=localY(k);
  const u=x+7*noise(x/54,y/48,23)+2*noise(x/19,y/17,27);
  const v=y+9*noise(x/57,y/62,11)+2*noise(x/23,y/18,17);
  for(const [a,b,c] of tiles.get(tile(Math.floor(u/40),Math.floor(v/40)))||[]){
    const dx=u-a[0],dy=v-a[1], bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1];
    const det=bx*cy-by*cx, s=(dx*cy-dy*cx)/det,t=(bx*dy-by*dx)/det;
    if(s>=-1e-8 && t>=-1e-8 && s+t<=1.00000001) {
      surface[k]=a[2]+s*(b[2]-a[2])+t*(c[2]-a[2]);
      break;
    }
  }
}
function smoothGrid(src, passes) {
  let a=src.slice(), b=a.slice();
  for(let n=0;n<passes;n++){
    for(let i=1;i<grid.nx-1;i++) for(let j=1;j<N-1;j++){
      const k=i*N+j;
      b[k]=(4*a[k]+a[k-1]+a[k+1]+a[k-N]+a[k+N])/8;
    }
    [a,b]=[b,a];
  }
  return a;
}
const rock = smoothGrid(surface,10);
for(let k=N+1;k<count-N-1;k++){
  const x=localX(k), y=localY(k);
  const gx=(rock[k+N]-rock[k-N])/(2*step), gy=(rock[k+1]-rock[k-1])/(2*step);
  const slope=Math.hypot(gx,gy);
  // Folded rock dipping diagonally across the slopes. Strongest on steep ground.
  const strike=(x*0.74+y*0.48+12*noise(x/52,y/47,42))/28;
  const dip=(-x*0.32+y*0.84)/59;
  const joint=Math.abs(noise(strike,dip,82)+0.32*noise(strike*2.17,dip*2.17,94));
  const cut=1.0 - Math.exp(-joint*joint*15);
  rock[k]+=ease(0.19,1.18,slope)*(5.6*(cut-0.45)+2.1*noise(x/17,y/14,51)+0.85*noise(x/7,y/9,47));
}

// Exact hard locks include an extra interpolation cell on every side.
const free = new Float64Array(count);
for(let k=0;k<count;k++){
  const x=localX(k),y=localY(k),r=Math.hypot(x,y), wx=mid[0]+100*x,wy=mid[1]+100*y;
  const off = Math.atan2(y, x) - wayIn - Math.PI;
  const bearing = Math.atan2(Math.sin(off), Math.cos(off)) * 180 / Math.PI;
  const cliffKeep = ease(-31, -22, bearing) * (1 - ease(15.5, 24, bearing)) *
    (1 - ease(158, 183, r));
  free[k]=Math.min(ease(78,101,r),1-cliffKeep,1-ease(355,462,r));
  if(wetAt(data,wx,wy)) free[k]=0;
}
function protect(x,y,radius,fade, endX=x,endY=y) {
  const dx=endX-x,dy=endY-y,len2=dx*dx+dy*dy,reach=radius+fade;
  const i0=Math.max(0,Math.floor((Math.min(x,endX)-reach-localX(0))/step));
  const i1=Math.min(grid.nx-1,Math.ceil((Math.max(x,endX)+reach-localX(0))/step));
  const j0=Math.max(0,Math.floor((Math.min(y,endY)-reach-localY(0))/step));
  const j1=Math.min(N-1,Math.ceil((Math.max(y,endY)+reach-localY(0))/step));
  for(let i=i0;i<=i1;i++)for(let j=j0;j<=j1;j++){
    const k=i*N+j,px=localX(k)-x,py=localY(k)-y;
    const t=len2 ? clip((px*dx+py*dy)/len2) : 0;
    free[k]=Math.min(free[k],ease(radius,reach,Math.hypot(px-t*dx,py-t*dy)));
  }
}
const relative=([x,y])=>[(x-mid[0])/100,(y-mid[1])/100];
for(const line of [data.meta.silverRoad,...data.meta.roads]){
  const p=line.map(relative);
  for(let i=1;i<p.length;i++) protect(...p[i-1],35,25,...p[i]);
}
for(const [x,y,r] of data.meta.houses) protect(...relative([x,y]),r/100+33,23);
// Dec 9 mouth positions plus older documented clearings. The cliff corridor
// includes the connecting ledges; the road mask also covers both road aprons.
for(const p of [[63073,36870],[39890,23512],[43000,57800]]) {
  protect(...relative(p),23,19);
}
for(const p of [[55978,63481],[51455,66442],[52361,66693],[46794,64659]]) {
  protect(...relative(p),18,16);
}
for(const p of [[44924,40629],[50599,29878],[41700,55900]]) {
  protect(...relative(p),16,16);
}
for(const c of data.meta.caves) protect(...relative([c.x,c.y]),32,26);
for(let i=0;i<world.nx;i++)for(let j=0;j<world.ny;j++){
  if(!data.wet[i*world.ny+j]) continue;
  const p=relative([world.x0+i*world.step,world.y0+j*world.step]);
  if(Math.hypot(...p)<486)protect(...p,6,12);
}

// Carry the difference along the hillside from each protected edge. Screening
// the harmonic extension lets the hand-drawn ribs recover away from the shelf.
let corr=Float64Array.from(base,(z,k)=>(z-rock[k])*(1-free[k])), next=corr.slice();
for(let n=0;n<220;n++){
  for(let i=1;i<grid.nx-1;i++)for(let j=1;j<N-1;j++){
    const k=i*N+j,w=free[k];
    if(!w)continue;
    const adjacent=(corr[k-1]+corr[k+1]+corr[k-N]+corr[k+N])*0.2494;
    next[k]=mix(base[k]-rock[k],adjacent,1-(1-w)**6);
  }
  [corr,next]=[next,corr];
}
// Limit the new rock face by the run available above the nearest fixed ground.
// Eight directions approximate the talus cone; diagonal lengths are in metres.
function riseLimit(maxSlope) {
  const limit=Float64Array.from(base,(z,k)=>free[k] ? 1e4 : z);
  const axial=step*maxSlope, diagonal=axial*Math.SQRT2;
  for(let pass=0;pass<3;pass++){
    for(let k=N+1;k<count-N-1;k++) limit[k]=Math.min(limit[k],limit[k-1]+axial,limit[k-N]+axial,limit[k-N-1]+diagonal,limit[k-N+1]+diagonal);
    for(let k=count-N-2;k>N;k--) limit[k]=Math.min(limit[k],limit[k+1]+axial,limit[k+N]+axial,limit[k+N+1]+diagonal,limit[k+N-1]+diagonal);
  }
  return limit;
}
const allowed=smoothGrid(riseLimit(2.3),26);
const heights=Float32Array.from(rock,(z,k)=>{
  if(!free[k])return data.mount[k];
  const target=z+corr[k];
  const limiter=Math.max(base[k],allowed[k]);
  const round=Math.max(0,12-Math.abs(target-limiter));
  return (Math.min(target,limiter)-round*round/48*free[k])*100;
});

// Cut the large couloirs first. Each pair of ribs shares a drainage outlet.
// The upper cut has rock shoulders; the runout spreads and shallows in talus.
const chutes=[
  [[-193,19],[-196,10],[-193,-1],[-185,-16],[-185,-28],[-174,-43],[-167,-54]],
  [[-202,17],[-207,4],[-214,-5],[-216,-20],[-233,-36],[-237,-58],[-247,-81]],
  [[-213,23],[-229,17],[-240,13],[-248,0],[-266,-13],[-284,-33],[-301,-59]],
  [[-228,27],[-242,31],[-252,23],[-276,18],[-290,8],[-313,0],[-332,-16]],
  [[-186,25],[-184,38],[-174,48],[-174,64],[-164,84],[-165,112],[-150,149]],
  [[-211,39],[-215,54],[-228,67],[-234,88],[-252,114],[-260,148],[-274,183],[-283,217]],
  [[171,57],[187,54],[199,42],[215,36],[241,34],[263,17],[283,11]],
  [[164,63],[165,76],[177,92],[182,113],[190,137],[213,172]],
  [[141,55],[140,74],[129,91],[126,113],[115,137],[105,152]]
];
const relief=new Float32Array(count);
for(const [id,line] of chutes.entries()){
  let along=0;
  const lengths=line.slice(1).map(([x,y],i)=>Math.hypot(x-line[i][0],y-line[i][1]));
  const total=lengths.reduce((s,v)=>s+v,0);
  for(let n=0;n<lengths.length;n++){
    const [x,y]=line[n],dx=line[n+1][0]-x,dy=line[n+1][1]-y,len=lengths[n];
    const i0=Math.floor((Math.min(x,x+dx)-30-localX(0))/step),i1=Math.ceil((Math.max(x,x+dx)+30-localX(0))/step);
    const j0=Math.floor((Math.min(y,y+dy)-30-localY(0))/step),j1=Math.ceil((Math.max(y,y+dy)+30-localY(0))/step);
    for(let i=i0;i<=i1;i++)for(let j=j0;j<=j1;j++){
      const k=i*N+j,px=localX(k)-x,py=localY(k)-y,t=clip((px*dx+py*dy)/(len*len));
      const s=(along+t*len)/total,d=Math.hypot(px-t*dx,py-t*dy);
      const fan=id===2 || id===5 || id===6;
      const width=(fan ? 5.5+19*s : 3.5+14*s)+1.6*Math.sin(5*s+id);
      const shape=Math.exp(-1.5*(d/width)**1.45);
      const depth=(9+id%3*2.3+(fan ? 6 : 0))*ease(0,0.16,s)*(1-ease(0.62,1,s));
      relief[k]=Math.max(relief[k],depth*shape);
    }
    along+=len;
  }
}
const uncut=heights.slice();
for(let i=1;i<grid.nx-1;i++)for(let j=1;j<N-1;j++){
  const k=i*N+j,w=free[k];
  if(!w)continue;
  const x=localX(k),y=localY(k);
  const gx=(uncut[k+N]-uncut[k-N])/(200*step),gy=(uncut[k+1]-uncut[k-1])/(200*step);
  const steep=ease(0.26,1.25,Math.hypot(gx,gy));
  const u=(0.65*x+0.76*y)/18+noise(x/46,y/44,132)*0.53;
  const v=(-0.76*x+0.65*y)/32;
  const plates=1-Math.abs(noise(u,v,89)+0.25*noise(2.1*u,2.1*v,123));
  heights[k]+=100*w*(steep*(5.7*(plates-0.57)+1.4*noise(x/9,y/12,76))-relief[k]);
}

// Wear the ends of the old ledges into the new shoulders. The ladder corridor
// and mouth clearings remain pinned while the ledges pinch out across the rock.
const cliffWear = new Float32Array(count);
for (let k = 0; k < count; k++) {
  const x = localX(k), y = localY(k), r = Math.hypot(x, y);
  const off = Math.atan2(y, x) - wayIn - Math.PI;
  const bearing = Math.abs(Math.atan2(Math.sin(off), Math.cos(off))) * 180 / Math.PI;
  cliffWear[k] = Math.sqrt(free[k]) * ease(78, 96, r) * (1 - ease(155, 192, r)) *
    ease(11, 19, bearing) * (1 - ease(40, 56, bearing));
}
const weathered = heights.slice();
const cliffPasses = 25;
for (let pass = 0; pass < cliffPasses; pass++) {
  for (let i = 1; i < grid.nx - 1; i++) for (let j = 1; j < N - 1; j++) {
    const k = i * N + j;
    if (!cliffWear[k]) continue;
    const mean = (weathered[k - 1] + weathered[k + 1] + weathered[k - N] + weathered[k + N]) / 4;
    next[k] = mix(weathered[k], mean, cliffWear[k] * 0.48);
  }
  for (let k = 0; k < count; k++) if (cliffWear[k]) weathered[k] = next[k];
}
heights.set(weathered);

// Round four concentrated summits into their immediate rock shoulders. The
// lift spreads a few metres of relief onto the crest's flanks and runout.
const shoulders = [[-192,20,1.0],[170,65,3.5],[145,88,2.0],[213,5,1.0]];
const crestTrims = [[-187,22,12,3.5],[177,70,13,2.4],[146,88,16,5.5],[213,5,14,3.9],
  [-146,410,19,13]];
for (let k = 0; k < count; k++) {
  if (!free[k]) continue;
  const x = localX(k), y = localY(k);
  for (const [a, b, lift] of shoulders) {
    const r = Math.hypot(x - a, y - b);
    const gain = ease(3, 10, r) * (1 - ease(14, 25, r));
    const trim = 0.33 * (1 - ease(0, 9, r));
    heights[k] += 100 * free[k] * lift * (gain - trim);
  }
  const secondaryCrest = Math.hypot((x - 174) / 36, (y - 66) / 30);
  heights[k] -= 410 * free[k] * (1 - ease(0.2, 1, secondaryCrest));
  for (const [a, b, width, cut] of crestTrims) {
    const r = Math.hypot(x - a, y - b) / width;
    heights[k] -= 100 * free[k] * cut * (1 - ease(0, 1, r));
  }
}

// Give the low north spur one continuous ridgeline and a widening apron.
// Where two survey segments meet, use the nearest point on the whole line.
const northSpur = [[201,8,230],[216,-1,214],[231,-9,204],[244,-20,195],
  [257,-28,188],[274,-35,181],[298,-43,172],[321,-43,130]];
for (let k = 0; k < count; k++) {
  const x = localX(k), y = localY(k);
  if (!free[k] || x < 172 || x > 351 || y < -74 || y > 39) continue;
  let distance = Infinity, crest = 0, station = 0;
  for (let i = 1; i < northSpur.length; i++) {
    const [ax, ay, az] = northSpur[i - 1], [bx, by, bz] = northSpur[i];
    const dx = bx - ax, dy = by - ay;
    const t = clip(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
    const d = Math.hypot(x - ax - t * dx, y - ay - t * dy);
    if (d < distance) {
      distance = d;
      crest = mix(az, bz, t);
      station = mix(ax, bx, t);
    }
  }
  const reach = mix(22, 32, ease(210, 304, station));
  const weight = free[k] * (1 - ease(7, reach, distance)) *
    ease(201, 221, station) * (1 - ease(305, 321, station));
  const slope = crest - 0.37 * distance - 0.016 * distance * distance;
  heights[k] = mix(heights[k], slope * 100, weight);
}

// Small runoff channels fan out onto the floor below the west cirque.
for (let k = 0; k < count; k++) {
  const y = localY(k);
  if (y < 195 || y > 354 || !free[k]) continue;
  const x = localX(k), s = (y - 195) / 159;
  const grade = ease(0, 0.26, s) * (1 - ease(0.59, 1, s));
  for (const [start, bend, width, depth] of [[-226,-26,9,3.9],[-201,-6,11,4.8],[-178,22,8,3.3]]) {
    const bank = start + bend * s + 4 * Math.sin(s * Math.PI * 2);
    const cross = Math.exp(-(((x - bank) / width) ** 2));
    heights[k] -= 100 * free[k] * grade * depth * cross;
  }
}

// Keep inherited protected hollows; give each editable hollow an outlet.
const outletMask = Uint8Array.from(base, (z, k) =>
  Math.hypot(localX(k), localY(k)) > data.meta.reach / 100 - 4 ||
  (z < 15 && wetAt(data, mid[0] + 100 * localX(k), mid[1] + 100 * localY(k))));
const skip = k => outletMask[k];
const oldFill=pits(data.mount,grid,skip).fill;
// Drain protected hollows along the cheapest available breach in the new
// landscape. Cost grows with the section of rock that must be excavated.
function breach(start, level, flood) {
  const cost=new Float64Array(count).fill(Infinity), prev=new Int32Array(count).fill(-1);
  const heap=[];
  function push(k,c) {
    let i=heap.length;
    while(i>0){
      const p=(i-1)>>1;
      if(heap[p][1]<=c)break;
      heap[i]=heap[p];i=p;
    }
    heap[i]=[k,c];
  }
  function pop() {
    const first=heap[0],last=heap.pop();
    if(heap.length){
      let i=0;
      while(i*2+1<heap.length){
        let j=i*2+1;
        if(j+1<heap.length && heap[j+1][1]<heap[j][1])j++;
        if(last[1]<=heap[j][1])break;
        heap[i]=heap[j];i=j;
      }
      heap[i]=last;
    }
    return first;
  }
  cost[start]=0;push(start,0);
  while(heap.length){
    const [k,c]=pop();
    if(c!==cost[k])continue;
    if(flood[k]<=level){
      const pathCells=[];
      for(let q=k;q!==-1;q=prev[q])pathCells.push(q);
      return pathCells;
    }
    for(const d of [-1,1,-N,N]){
      const q=k+d;
      if(q<0 || q>=count || (Math.abs(d)===1 && Math.floor(k/N)!==Math.floor(q/N)))continue;
      const cut=Math.max(0,(heights[q]-level)/100);
      if(cut>0 && !free[q])continue;
      const work=1+cut*cut*(1+5*(1-free[q]))+cut*0.7;
      if(c+work>=cost[q])continue;
      cost[q]=c+work;prev[q]=k;push(q,cost[q]);
    }
  }
  return null;
}
function carveOutlet(channel, level) {
  for (const p of channel) {
    const depth = (heights[p] - level) / 100;
    if (depth <= 0) continue;
    const width = Math.max(5, Math.min(90, depth / 0.83 + 4));
    const cells = Math.ceil(width / step);
    const pi = Math.floor(p / N), pj = p % N;
    for (let i = Math.max(0, pi - cells); i <= Math.min(grid.nx - 1, pi + cells); i++) {
      for (let j = Math.max(0, pj - cells); j <= Math.min(N - 1, pj + cells); j++) {
        const q = i * N + j, d = step * Math.hypot(i - pi, j - pj);
        if (!free[q] || d >= width) continue;
        const bottom = level + 100 * (0.45 * d + 0.025 * d * d);
        const w = 1 - ease(0.55 * width, width, d);
        heights[q] = Math.min(heights[q], mix(heights[q], bottom, w));
      }
    }
  }
}

// Lower the sills of large hollows before filling the shallow remainder. A
// fill alone would turn the lower cirque into a flat field across the fan.
const initialFlood = pits(heights, grid, skip);
for (const basin of initialFlood.list) {
  if (basin.area < 4000 || basin.depth < 200 || !free[basin.k]) continue;
  const level = initialFlood.fill[basin.k] - Math.min(800, basin.depth);
  const currentFlood = pits(heights, grid, skip).fill;
  if (currentFlood[basin.k] <= level) continue;
  const outlet = breach(basin.k, level, currentFlood);
  if (outlet) carveOutlet(outlet, level);
}

for(let attempt=0;;attempt++){
  const flood=pits(heights,grid,skip).fill;
  let excess=0.75, seed=-1;
  for(let k=0;k<count;k++){
    if(!free[k] && flood[k]-oldFill[k]>excess){excess=flood[k]-oldFill[k];seed=k;}
  }
  if(seed<0)break;
  if(attempt>150)throw Error('Breach did not converge');
  const level=oldFill[seed];
  const channel=breach(seed,level,flood);
  if (!channel) throw Error('No outlet from protected terrain');
  carveOutlet(channel, level);
}

const finalFlood=pits(heights,grid,skip);
const newFill=finalFlood.fill;
const filled = new Uint8Array(count);
for(let k=0;k<count;k++){
  if(!free[k])continue;
  const depth=Math.max(0,oldFill[k]-data.mount[k])*(1-free[k]);
  if (newFill[k] - depth - heights[k] > 0.05 && depth < 0.05) filled[k] = 1;
  heights[k]=Math.max(heights[k],newFill[k]-depth);
}

// Grade a wide, fully editable fill into its spillway. Distances follow the
// connected level surface, so each raised cell still has a route downhill.
const flatDistance = new Int32Array(count).fill(-1);
const queue = [];
const offsets = [-N, N, -1, 1];
for (const basin of finalFlood.list) {
  if (basin.area < 3500 || !filled[basin.k]) continue;
  const level = newFill[basin.k];
  for (let i = 1; i < grid.nx - 1; i++) for (let j = 1; j < N - 1; j++) {
    const k = i * N + j;
    if (flatDistance[k] !== -1 || Math.abs(heights[k] - level) > 0.05) continue;
    if (!offsets.some(d => heights[k + d] < level - 0.05)) continue;
    flatDistance[k] = 0;
    queue.push(k);
  }
  for (let head = 0; head < queue.length; head++) {
    const k = queue[head];
    for (const d of offsets) {
      const q = k + d;
      if (q <= N || q >= count - N || q % N === 0 || q % N === N - 1) continue;
      if (flatDistance[q] !== -1 || Math.abs(heights[q] - level) > 0.05) continue;
      flatDistance[q] = flatDistance[k] + 1;
      queue.push(q);
    }
  }
  for (const k of queue) {
    if (filled[k]) heights[k] += Math.min(420, 13 * flatDistance[k]) * free[k];
  }
  queue.length = 0;
}
const checked=pits(heights,grid,skip);
let newPondCells=0, deeperCells=0, lockedChange=0;
for(let k=0;k<count;k++){
  const depth=checked.fill[k]-heights[k], was=oldFill[k]-data.mount[k];
  if(depth>=30 && was<30)newPondCells++;
  if(depth>=30 && depth>was+1)deeperCells++;
  if(!free[k])lockedChange=Math.max(lockedChange,Math.abs(heights[k]-data.mount[k]));
}
console.log('New pond cells:',newPondCells,'deepened by over 1 cm:',deeperCells,'maximum locked change (cm):',lockedChange);
if(newPondCells || deeperCells || lockedChange)throw Error('Drainage or protected terrain changed beyond its limit.');
for(const file of ['meta.json','water.u8'])fs.copyFileSync(path.join(dir,'base_'+file),path.join(dir,tag+'_'+file));
fs.writeFileSync(path.join(dir,tag+'_mount.f32'),Buffer.from(heights.buffer));
// The world grid has a different origin. Apply the bilinearly resampled
// change so unaffected world samples retain their original values exactly.
const difference=Float32Array.from(heights,(z,k)=>z-data.mount[k]);
const zeroWorld=new Float32Array(data.world.length);
const finalAt=sampler({...data,mount:heights,world:zeroWorld});
const influenceAt=sampler({...data,mount:Float32Array.from(free),world:zeroWorld});
const deltaAt=sampler({...data,mount:difference,world:new Float32Array(data.world.length)});
const coarse=data.world.slice();
for(let i=0;i<world.nx;i++)for(let j=0;j<world.ny;j++){
  const x=world.x0+i*world.step,y=world.y0+j*world.step,k=i*world.ny+j;
  if(data.wet[k] || Math.hypot(x-mid[0],y-mid[1])>=data.meta.reach)continue;
  coarse[k]=mix(coarse[k]+deltaAt(x,y),finalAt(x,y),influenceAt(x,y));
}
fs.writeFileSync(path.join(dir,tag+'_world.f32'),Buffer.from(coarse.buffer));

