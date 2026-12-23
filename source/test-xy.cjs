const fs = require("node:fs");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const calls = [];
const draws = [];
const ctx = {
  box: {rect:[764,28,898,120]},
  mgraphics:new Proxy({}, {get:(_,key)=>(...args)=>draws.push([key,...args])}),
  outlet:(n,v)=>calls.push([n,v])
};
vm.runInNewContext(fs.readFileSync("angel-xy.js","utf8"),ctx);
ctx.onclick(0,0);
ctx.ondrag(145,102,1);
ctx.ondrag(0,0,0);
ctx.ondblclick();
assert.deepEqual(calls,[[0,-100],[1,100],[0,100],[1,-100],[0,0],[1,0]]);
ctx.tone(100);ctx.vibrato(-100);ctx.paint();
assert.equal(calls.length,6);
assert.deepEqual(draws.filter(d=>d[0]==="ellipse").pop(),["ellipse",122,80,8,8]);
const device = JSON.parse(fs.readFileSync("Angel.amxd").subarray(32,-1).toString()).patcher;
const boxes=device.boxes.map(x=>x.box);
const pad=boxes.find(b=>b.filename==="angel-xy.js");
const lines=device.lines.map(l=>l.patchline);
for(const [i,name] of ["Tone","Vibrato"].entries()){
  const b=boxes.find(b=>b.varname===name);
  const a=b.saved_attribute_attributes.valueof;
  assert.deepEqual([a.parameter_initial[0],a.parameter_mmin,a.parameter_mmax,a.parameter_type],[0,-100,100,0]);
  assert(lines.some(l=>l.source[0]===pad.id && l.source[1]===i && l.destination[0]===b.id));
  const tag=boxes.find(t=>t.text==="prepend "+name.toLowerCase());
  for(const dst of [pad,boxes.find(t=>/^angelvoice/.test(t.text))]){
    assert(lines.some(l=>l.source[0]===tag.id && l.destination[0]===dst.id));
  }
}
console.log("PASS: XY bounds, reset, feedback, parameter ranges and routing");
