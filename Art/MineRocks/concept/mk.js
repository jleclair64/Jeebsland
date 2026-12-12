const fs=require("fs");
const S=" Slightly stylised, not quite realistic and a tiny bit cartoonish: sleek natural proportions, crisp bevels, hand-painted textures, rich clean colours, no rust, no dirt.";
const H="Stylised 3D fantasy game prop, three-quarter view, whole object in frame on a plain white background. ";
const P={
 bodyA: H+"A single mineable boulder about waist high: a solid cool grey granite rock with broad flat facets and crisp bevelled edges, a few natural cracks and shallow crevices, a little wider than tall, a flat bottom. Plain grey stone only: no ore, no crystals, no moss, no plants."+S,
 bodyB: H+"A single tall craggy rock about chest high: a solid cool grey stone outcrop with two leaning angular peaks, broad flat facets and crisp bevelled edges, a few natural cracks, a flat bottom. Plain grey stone only: no ore, no crystals, no moss, no plants."+S,
 bodyC: H+"A low wide cluster of three fused grey stones about knee high: one large rounded-angular rock with two smaller rocks grown into its sides, broad flat facets and crisp bevelled edges, a few natural cracks, a flat bottom. Plain grey stone only: no ore, no crystals, no moss, no plants."+S,
 seam: H+"A rock outcrop jutting out of a cave wall, seen from the front: a wide tall slab of grey stone with stepped ledges, broad flat facets and crisp bevelled edges, a few natural cracks, a flat back and a flat bottom. Plain grey stone only: no ore, no crystals, no moss."+S,
 nugget: H+"A small cluster of four raw metal ore nuggets fused together: rough rounded lumps with crisp faceted bevels, plain neutral light grey colour with soft painted shading. No base, no stand."+S,
 crystal: H+"A small cluster of five clean pointed hexagonal crystals growing from one spot at different angles, one tall in the middle: clear pale white crystal with crisp facets and soft painted highlights. No rock, no base, no stand."+S,
};
for (const k in P) fs.writeFileSync(k+"_body.json", JSON.stringify({ai_model:"nano-banana-pro",prompt:P[k]}));
