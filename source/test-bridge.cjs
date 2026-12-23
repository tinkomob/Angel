const fs=require('fs'),vm=require('vm'),assert=require('node:assert/strict');
const events=[],pending=new Set();
let playing=-1;
const clips={
 11:{start_time:16,end_time:32,loop_start:0,loop_end:4,start_marker:1,looping:1},
 12:{start_time:8,end_time:16,loop_start:1,loop_end:5,start_marker:1,looping:0},
 13:{start_time:48,end_time:4,loop_start:0,loop_end:4,start_marker:0,looping:1}
};
class LiveAPI{
 constructor(cb,path){this.id=path==="live_set"?1:path.startsWith('this_device')?2:Number(path.split(' ')[1]);this.type=this.id===2?'Track':'Clip';this.cb=cb;}
 goto(...a){assert.deepEqual(a,['clip_slots',playing,'clip']);this.id=13;}
 call(method){assert.equal(method,"get_notes_extended");return [JSON.stringify({notes:[{pitch:60,start_time:1,duration:.75}]})];}
 get(k){if(k==="tempo")return [88];if(k==='arrangement_clips')return ['id',11,'id',12];if(k==='playing_slot_index')return [playing];return [clips[this.id][k]];}
}
class Task{
 constructor(fn){this.fn=fn;}
 schedule(){pending.add(this);}
 cancel(){pending.delete(this);}
}
const ctx={error:console.error,Task,LiveAPI,outlet:(i,...args)=>events.push([i,...args.flat()])};
vm.createContext(ctx);vm.runInContext(fs.readFileSync('angel6.js','utf8'),ctx);
ctx.init();
while(pending.size){const t=[...pending][0];pending.delete(t);t.fn();}
assert.deepEqual(events.filter(e=>e[1]==='region'),[[0,'region',12,8,16,12,0,7,1],[0,'region',11,16,32,19,4,15,1]]);
playing=0;ctx.slot();assert.deepEqual(events.at(-3),[0,'region',13,48,1e9,52,4,48,0]);
assert.deepEqual(events.at(-2),[0,'events',1,60,.75]);
assert.deepEqual(events.at(-1),[0,'endsession']);
playing=-1;ctx.slot();assert.deepEqual(events.at(-1),[0,'arrange']);
for(let lang=0;lang<2;lang++){
 ctx.language(lang);const seen=new Set();let prev;
 for(let i=0;i<1000;i++){
  ctx.roll();const line=events.at(-2).slice(2).join(' ');
  assert(line&&!line.includes('"')&&line!==prev);prev=line;seen.add(line);
  assert.deepEqual(events.at(-1),[1,'bang']);
 }
 assert(seen.size>100);
}
const notes=Array.from({length:300},(_,i)=>({start_time:Math.floor(i/2),duration:(i%4+1)*.25,pitch:60+i%2}));
const raw=ctx.readNotes({call(){return [JSON.stringify({notes})]}},0,150);
assert.equal(raw.length,300);
assert.deepEqual(Array.from(raw[299]),[149,61,1]);
ctx.writeRegion({header:[4,0,150,150,0,0,0],notes:raw});
assert.equal(events.slice(-7).reduce((n,e)=>n+(e.length-2)/3,0),300);
assert.throws(()=>ctx.readNotes({call(){throw Error("busy")}},0,4));
assert(events.some(e=>e[1]==="tempo"&&e[2]===88));
console.log("PASS: arrangement, Session, tempo, 300 notes, chords, offsets and random phrases");
