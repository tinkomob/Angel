const fs=require("node:fs"),assert=require("node:assert/strict");
const device=JSON.parse(fs.readFileSync("Angel.amxd").subarray(32,-1).toString()).patcher;
const boxes=device.boxes.map(entry=>entry.box);
const lines=device.lines.map(entry=>entry.patchline);
const byId=new Map(boxes.map(box=>[box.id,box]));
const byVar=new Map(boxes.filter(box=>box.varname).map(box=>[box.varname,box]));
const param=box=>box.saved_attribute_attributes?.valueof;
const wire=(a,b,o=0,i=0)=>lines.some(l=>l.source[0]===a.id&&l.source[1]===o&&l.destination[0]===b.id&&l.destination[1]===i);

assert.equal(device.devicewidth,910);
assert.deepEqual(device.openrect,[0,0,910,169]);
assert.equal(byId.get("obj-18").text,"I love you forever");
const oldIds={Lyrics:"obj-18",Personality:"obj-34",Contour:"obj-36",Effort:"obj-38",Language:"obj-40",
  Phrasing:"obj-42",Pitch:"obj-44",Volume:"obj-46",Mode:"obj-48",Glide:"obj-50",Legato:"obj-53",
  Words:"obj-55",Type:"obj-73",Singer:"obj-75",Expression:"obj-77",Tone:"obj-87",Vibrato:"obj-90"};
for(const [name,id] of Object.entries(oldIds))assert.equal(param(byId.get(id))?.parameter_longname,name);
assert.equal(param(byId.get("obj-32"))?.parameter_longname,"Reset when clip ends");
assert.deepEqual(Object.keys(device.parameters).slice(0,13),
  ["obj-18","obj-32","obj-34","obj-36","obj-38","obj-40","obj-42","obj-44","obj-46","obj-48","obj-50","obj-53","obj-55"]);

const channels=["All",...Array.from({length:16},(_,i)=>`Ch ${i+1}`)];
const expected=[
  ["RestartNote","restartnote","Restart note","note",25,1],
  ["StopNote","stopnote","Stop note","note",26,2],
  ["PrevNote","prevnote","Previous word note","note",27,3],
  ["NextNote","nextnote","Next word note","note",28,4],
  ["TriggerChannel","trigchannel","Trigger channel","channel",0,6],
  ["StartOverNote","startover","Start over note","note",24,0],
  ["TriggerShift","trigshift","Global shift","shift",0,5]
];
assert.deepEqual(device.parameters.parameterbanks["3"],
  {index:3,name:"Advanced",parameters:["RestartNote","StopNote","PrevNote","NextNote","TriggerChannel","StartOverNote","TriggerShift"].map(v=>byVar.get(v).id).concat(["-"])});
assert.deepEqual(device.parameters.parameterbanks["0"].parameters,
  ["obj-34","obj-36","obj-38","obj-40","obj-32","obj-42","obj-44","obj-46"]);
assert.deepEqual(device.parameters.parameterbanks["1"].parameters,
  ["obj-48","obj-50","obj-53","obj-55","obj-73","obj-75","obj-77","-"]);
assert.deepEqual(device.parameters.parameterbanks["2"].parameters,["obj-87","obj-90","-","-","-","-","-","-"]);

for(const [i,[varname,tag,name,kind,initial,col]] of expected.entries()){
  const control=byVar.get(varname),a=param(control);
  assert.equal(control.hidden,1);
  assert.equal(control.presentation,1);
  assert.equal(a.parameter_longname,name);
  if(kind==="note"){
    // Slider-style live.numbox shows Live MIDI names (C3 = 60); -1 is the
    // unfilled dash used for Off. Defaults are chromatic notes from C0 (24).
    assert.equal(control.maxclass,"live.numbox");
    assert.equal(control.appearance,2);
    assert.deepEqual([a.parameter_type,a.parameter_initial[0],a.parameter_mmin,a.parameter_mmax,a.parameter_unitstyle],
      [1,initial,-1,127,8]);
    assert.equal(a.parameter_enum,undefined);
    assert.equal(control.hint.includes("Drag to choose a MIDI note"),true);
    assert.deepEqual(control.presentation_rect,[20+126*col,64,118,28]);
    assert(control.hint.includes("Hold Shift for fine control"));
  }else if(kind==="shift"){
    assert.equal(control.maxclass,"live.numbox");
    assert.equal(control.appearance,2);
    assert.deepEqual([a.parameter_type,a.parameter_initial[0],a.parameter_mmin,a.parameter_mmax,a.parameter_unitstyle],
      [1,0,-24,24,7]);
    assert.equal(a.parameter_enum,undefined);
    assert.equal(control.hint.includes("Transpose all trigger notes"),true);
    assert.deepEqual(control.presentation_rect,[20+126*col,64,118,28]);
  }else{
    assert.equal(control.maxclass,"live.menu");
    assert.deepEqual(a.parameter_enum,channels);
    assert.deepEqual([a.parameter_type,a.parameter_initial[0],a.parameter_mmin,a.parameter_mmax],
      [2,0,0,channels.length-1]);
    assert.deepEqual(control.presentation_rect,[20+126*col,66,118,24]);
  }
  const pre=boxes.find(box=>box.maxclass==="newobj"&&box.text==="prepend "+tag);
  assert(pre&&wire(control,pre)&&wire(pre,byVar.get("engine")||boxes.find(box=>box.text==="angelvoice25~")));
}

const panel=byVar.get("advPanel");
assert.equal(panel.hidden,1);
assert.equal(panel.maxclass,"textbutton");
assert.equal(panel.background,0);
assert.deepEqual(panel.presentation_rect,[0,0,910,169]);
assert.equal(byVar.get("advSep").background,0);
const panelIndex=boxes.indexOf(panel);
const advancedLayer=boxes.slice(0,panelIndex+1);
for(const box of advancedLayer)assert.equal(box.hidden,1,"Advanced layer must start collapsed: "+box.varname);
for(const name of ["advTitle","advSubtitle","advInfo","advDone","advSep","advFooter","advRestartNoteLabel",
  "advStartOverNoteLabel","advStopNoteLabel","advPrevNoteLabel","advNextNoteLabel","advTriggerShiftLabel",
  "advTriggerChannelLabel","advRestartNoteHint","advStartOverNoteHint","advStopNoteHint","advPrevNoteHint",
  "advNextNoteHint","advTriggerShiftHint","advTriggerChannelHint"])assert.equal(byVar.get(name)?.hidden,1,name);
const openButton=byVar.get("advOpen"),done=byVar.get("advDone");
assert(openButton&&done);
assert.equal(openButton.hidden,undefined);
assert.equal(openButton.presentation,1);
const [ox,oy,ow,oh]=openButton.presentation_rect;
const overlap=new Set(["live.menu","live.tab","live.dial","live.numbox","textedit","textbutton","jsui"]);
const hits=boxes.filter(box=>box!==openButton&&!advancedLayer.includes(box)&&box.presentation===1&&box.presentation_rect&&overlap.has(box.maxclass))
  .filter(box=>{const [x,y,w,h]=box.presentation_rect;return x<ox+ow&&x+w>ox&&y<oy+oh&&y+h>oy;});
assert.deepEqual(hits.map(box=>box.id),[],"Advanced button must not cover a main control");
const idx=box=>boxes.indexOf(box);
assert(idx(byVar.get("RestartNote"))<idx(panel));
assert(idx(byVar.get("StartOverNote"))<idx(panel));
assert(idx(byVar.get("TriggerShift"))<idx(panel));
assert(idx(done)<idx(panel));
assert(idx(panel)<idx(byVar.get("advOpen")));
assert(idx(panel)<idx(boxes.find(box=>box.maxclass==="textbutton"&&box.text==="⚄")));
assert(idx(panel)<idx(boxes.find(box=>box.filename==="angel-lyrics.js")));

const patch=boxes.find(box=>box.maxclass==="newobj"&&box.text==="thispatcher");
const show=boxes.find(box=>box.maxclass==="message"&&String(box.text).startsWith("script show advTitle"));
const hide=boxes.find(box=>box.maxclass==="message"&&String(box.text).startsWith("script hide advTitle"));
assert(openButton&&patch&&show&&hide&&wire(openButton,show)&&wire(show,patch)&&wire(done,hide)&&wire(hide,patch));
const names=message=>Array.from(String(message.text).matchAll(/script (?:show|hide) ([A-Za-z0-9_]+)/g),m=>m[1]);
assert.deepEqual(new Set(names(show)),new Set(advancedLayer.map(box=>box.varname)));
assert.deepEqual(new Set(names(hide)),new Set(names(show)));
assert.equal(names(show).length,names(hide).length);
assert.equal(new Set(names(show)).size,names(show).length);
for(const box of boxes)if(box.presentation_rect&&!box.hidden){
  const [x,y,w,h]=box.presentation_rect;
  assert(x>=0&&y>=0&&x+w<=910&&y+h<=169,`out of slot: ${box.id} ${box.varname||box.text}`);
}
assert(device.dependency_cache.some(d=>d.name==="angelvoice25~.mxe64"&&d.type==="mx64"));
assert(boxes.some(box=>box.text==="v25.1"));
// A stored revision drives the one-time migration for sets that kept the old
// "-" values on existing parameter IDs.
const stamp=byVar.get("DefaultsVersion"),sa=param(stamp);
assert.equal(stamp.maxclass,"live.numbox");
assert.equal(stamp.hidden,1);
assert.equal(stamp.presentation_rect,undefined);
assert.deepEqual([sa.parameter_type,sa.parameter_initial[0],sa.parameter_mmin,sa.parameter_mmax,sa.parameter_invisible],
  [1,0,0,1,1]);
assert(!device.parameters.parameterbanks["3"].parameters.includes(stamp.id));
const ready=boxes.find(box=>box.text==="live.thisdevice");
assert(wire(ready,stamp));
const selLine=lines.find(l=>l.source[0]===stamp.id&&l.source[1]===0&&l.destination[1]===0);
const sel=byId.get(selLine.destination[0]);
assert.equal(sel.text,"sel 0");
const trigLine=lines.find(l=>l.source[0]===sel.id&&l.source[1]===0&&l.destination[1]===0);
const trig=byId.get(trigLine.destination[0]);
assert.equal(trig.text,"t b b b b b b b");
const order=lines.filter(l=>l.source[0]===trig.id).sort((a,b)=>a.source[1]-b.source[1]);
assert.deepEqual(order.map(l=>l.source[1]),[0,1,2,3,4,5,6]);
const migrateTargets=order.map(l=>byId.get(l.destination[0]));
assert.deepEqual(migrateTargets.map(b=>b.text),["1","25","24","26","27","28","0"]);
assert(wire(migrateTargets[0],stamp));
const defaultControls=["RestartNote","StartOverNote","StopNote","PrevNote","NextNote","TriggerShift"].map(v=>byVar.get(v));
for(const [k,control] of defaultControls.entries())assert(wire(migrateTargets[k+1],control));
console.log("PASS: Advanced drawer, Start over, default C0+ notes, global shift, one-time migration and routing");
