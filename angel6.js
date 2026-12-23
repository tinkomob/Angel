// Max js. LiveAPI access is confined to the low-priority thread.
inlets = 1;
outlets = 2;
var lang=0, last="";
var phrases=[
 [
  ["Meet me","Find me","Hold me","Follow me","Call my name","Dance with me","Kiss me","Stay with me"],
  ["under the stars","by the sea","in the dark","at sunrise","when the lights go out","in a dream","before the dawn","one last time","in the rain","tonight"]
 ],
 [
  ["Take my hand","Close your eyes","Catch the light","Lose yourself","Feel the beat","Let it go","Make a wish","Break the spell"],
  ["and fly away","and take it slow","and count to ten","and start again","and let me in","and breathe","and feel the sun","and touch the sky"]
 ],
 [
  ["The city","The moon","Your voice","My heart","The rhythm","The river","The night","Your shadow"],
  ["calls my name","pulls me closer","never sleeps","comes alive","is all I need","knows the way","takes me home","fades to blue"]
 ]
];
var spanish=[
 [
  ["Baila conmigo","Busca mi voz","Dame la mano","Canta conmigo","Mira la luna","Ven a mi lado","Sigue mi luz","Dime que sí"],
  ["bajo el sol","en la noche","junto al mar","al amanecer","una vez más","en la lluvia","hasta el final","en mis sueños"]
 ],
 [
  ["Tu voz","Mi corazón","La luna","El viento","El ritmo","La ciudad","La noche","Tu mirada"],
  ["me llama","me lleva al mar","nunca duerme","vuelve a brillar","me guía","sabe mi nombre","me hace bailar","vive en mí"]
 ]
];
function language(v){lang=Number(v);}
function pick(a){return a[Math.floor(Math.random()*a.length)];}
function roll(){
 var f=pick(lang?spanish:phrases),a=pick(f[0]),b=pick(f[1]);
 if(a+" "+b===last)b=f[1][(f[1].indexOf(b)+1)%f[1].length];
 last=a+" "+b;
 outlet(1,["set"].concat(last.split(" ")));
 outlet(1,"bang");
}
var song,track,trackWatch=[],clipWatch=[],sessionWatch=[],cache=[],slotId=-1;
var scanTask=new Task(scan,this),mapTask=new Task(sendMap,this),slotTask=new Task(slot,this);
function watch(id,prop,fn,group){
 var o=new LiveAPI(function(a){if(a[0]===prop)fn();},"id "+id);
 group.push(o);o.property=prop;
}
function clearGroup(g){
 while(g.length){var w=g.pop();w.property="";w.id=0;}
}
function num(obj,prop){var value=obj.get(prop);return Number(typeof value==="number"?value:value[0]);}
var initTask=new Task(init,this);
function tempoChanged(){
 var bpm=num(song,"tempo");
 if(bpm>0)outlet(0,"tempo",bpm);
}
function init(){
 clearGroup(trackWatch);clearGroup(clipWatch);clearGroup(sessionWatch);slotId=-1;
 song=new LiveAPI(null,"live_set");
 watch(song.id,"tempo",tempoChanged,trackWatch);
 tempoChanged();
 track=new LiveAPI(null,"this_device canonical_parent");
 for(var i=0;i<12 && track.id && String(track.type).toLowerCase()!=="track";i++)track.goto("canonical_parent");
 if(!track.id || String(track.type).toLowerCase()!=="track"){
  error("Angel: waiting for containing MIDI track\n");initTask.schedule(500);return;
 }
 watch(track.id,"arrangement_clips",function(){scanTask.schedule(5);},trackWatch);
 watch(track.id,"playing_slot_index",function(){slotTask.schedule(0);},trackWatch);
 scanTask.schedule(0);slotTask.schedule(0);
}
function scan(){
 if(!track||!track.id)return;
 clearGroup(clipWatch);cache=[];
 var ids=track.get("arrangement_clips");
 for(var i=0;i<ids.length;i++){
  var id=Number(ids[i]);if(!(id>0))continue;
  var c=new LiveAPI(null,"id "+id);
  if(!c.id)continue;
  cache.push(c);
  var props=["start_time","end_time","loop_start","loop_end","looping","start_marker","notes"];
  for(var j=0;j<props.length;j++)watch(id,props[j],dirtyMap,clipWatch);
 }
 mapTask.schedule(0);
}
function dirtyMap(){mapTask.cancel();mapTask.schedule(15);}
// Keep start time, MIDI pitch and duration together. Never discard an entire
// clip because it contains a chord, a muted note or more than 128 events.
function decodeNotes(raw){
 if(raw && raw.notes instanceof Array)return raw.notes;
 if(raw && raw.length===1 && raw[0] && raw[0].notes)return raw[0].notes;
 var data=String(raw), obj;
 if(data.indexOf("{")>=0)obj=JSON.parse(data.slice(data.indexOf("{"),data.lastIndexOf("}")+1));
 else{
  var id=raw && raw[0]==="dictionary"?raw[1]:data.replace(/^dictionary[ ,]/,"");
  if(!id)throw Error("empty note response");
  obj=JSON.parse(new Dict(id).stringify());
 }
 if(!obj || !obj.notes)throw Error("missing notes array");
 return obj.notes;
}
function readNotes(c,from,span){
 if(!(span>0))throw Error("invalid clip range");
 var notes=decodeNotes(c.call("get_notes_extended",0,128,from,span));
 var result=[];
 for(var i=0;i<notes.length;i++){
  var n=notes[i];
  if(Number(n.mute)||n.probability===0)continue;
  if(!isFinite(n.start_time)||!isFinite(n.pitch)||!(n.duration>0))throw Error("invalid MIDI note");
  result.push([Number(n.start_time),Number(n.pitch),Number(n.duration)]);
 }
 result.sort(function(a,b){return a[0]-b[0]||a[1]-b[1];});
 return result;
}
function region(c,session){
 var start=num(c,"start_time"),loop=num(c,"looping");
 var end=num(c,"end_time"),ls=num(c,"loop_start"),le=num(c,"loop_end");
 var marker=num(c,"start_marker"),origin=session?start:start-marker;
 var first=origin+le,len=loop?le-ls:0;
 if(session)end=loop?1e9:origin+end;
 var from=loop?Math.min(ls,marker):marker;
 var to=loop?le:end-origin;
 var notes=readNotes(c,from,to-from);
 return {header:[Number(c.id),start,end,first,Math.max(0,len),origin,marker],notes:notes};
}
function writeRegion(r){
 outlet(0,["region"].concat(r.header));
 for(var i=0;i<r.notes.length;i+=48){
  var packet=["events"];
  for(var j=i;j<Math.min(i+48,r.notes.length);j++)
   packet.push(r.notes[j][0],r.notes[j][1],r.notes[j][2]);
  outlet(0,packet);
 }
}
var failures=0,sessionFailures=0,previousRegions={};
function sendMap(){
 var list=[];
 try{
  var retry=false, fresh={};
  for(var i=0;i<cache.length;i++)if(cache[i].id){
   var id=String(cache[i].id);
   try{fresh[id]=region(cache[i],false);}
   catch(err){
    if(!failures&&!retry)error("Angel: retrying clip "+id+" ("+err+")\n");
    retry=true;fresh[id]=previousRegions[id];
   }
   if(fresh[id])list.push(fresh[id]);
  }
  previousRegions=fresh;
  list.sort(function(a,b){return a.header[1]-b.header[1];});
  outlet(0,"beginmap");
  for(i=0;i<list.length;i++)writeRegion(list[i]);
  outlet(0,"endmap");
  if(retry)mapTask.schedule(Math.min(2000,++failures*100));
  else failures=0;
 }catch(e){
  if(!failures++)error("Angel: cannot refresh arrangement notes, retrying. "+e+"\n");
  mapTask.schedule(Math.min(2000,failures*100));
 }
}
function dirtySlot(){slotTask.cancel();slotTask.schedule(0);}
function slot(){
 if(!track||!track.id)return;
 try{
  var index=num(track,"playing_slot_index");
  if(index<0){
   clearGroup(sessionWatch);slotId=-1;
   outlet(0,index===-2?"stoppedslot":"arrange");return;
  }
  var c=new LiveAPI(null,"id "+track.id);
  c.goto("clip_slots",index,"clip");
  if(!c.id)throw Error("waiting for session clip");
  if(slotId!==Number(c.id)){
   clearGroup(sessionWatch);slotId=Number(c.id);
   var props=["start_time","loop_start","loop_end","looping","start_marker","end_marker","playing_status","notes"];
   for(var j=0;j<props.length;j++)watch(c.id,props[j],dirtySlot,sessionWatch);
  }
  var r=region(c,true);
  outlet(0,"beginmap");writeRegion(r);outlet(0,"endsession");sessionFailures=0;
 }catch(e){
  if(!sessionFailures++)error("Angel: cannot refresh session notes, retrying. "+e+"\n");
  slotTask.schedule(Math.min(2000,sessionFailures*80));
 }
}
function notifydeleted(){initTask.cancel();scanTask.cancel();mapTask.cancel();slotTask.cancel();}
