#include "modern.hpp"
#include "ext.h"
#include "ext_obex.h"
#include "z_dsp.h"
using namespace angel;
#include <string_view>
struct Event {string_view name;double value;int velocity;};
struct State {
 mutex lock; MidiReader midi; Player p; Settings cfg;
 Bank pending; ModernJob job;
 vector<Clip> pendingTake;
 bool takeReady=false;
 int selectedClip=-1;
 double bpm=120;
 bool mono=true,wordMode=true;
 string score(){
  if(!mono||!wordMode)return {};
  const Region* r=map.at(p.lastBeat);
  if(!r && map.inSession && map.session.id)r=&map.session;
  if(!r && !map.inSession && !map.clips.empty())r=&map.clips.front();
  return clipScore(r,bpm);
 }
 atomic<int> milliseconds{0};
 Player::Highlights previousWords{};
 atomic<uint64_t> low{0},high{0};
 atomic<unsigned> sequence{0};
 Timeline map;
 vector<Region> edits;
 bool launched=false;
 bool ready=false,expand=false;
 int triggerNote[5]={-1,-1,-1,-1,-1},triggerShift=0;
 uint64_t ignoreLow=0,ignoreHigh=0;
 array<Event,512> events;
 size_t count=0;
 void rebuildMask(){
  ignoreLow=ignoreHigh=0;
  for(int base:triggerNote)if(base>=0){
   int n=max(0,min(127,base+triggerShift));
   if(n<64)ignoreLow|=uint64_t(1)<<n;
   else ignoreHigh|=uint64_t(1)<<(n-64);
  }
  for(auto &r:map.clips)r.filter(ignoreLow,ignoreHigh);
  map.session.filter(ignoreLow,ignoreHigh);
 }
 void setTrigger(int which,int note){
  triggerNote[which]=clamp(note,-1,127);rebuildMask();
 }
 void setShift(int shift){
  triggerShift=clamp(shift,-24,24);rebuildMask();
 }
 void add(Event e){
  // If DSP is off, coalesce redundant transport updates and guard against stuck keys.
  if(count && (e.name=="beat"||e.name=="spb") && events[count-1].name==e.name){events[count-1]=e;return;}
  if(count==events.size()){count=1;events[0]={"reset",0,0};}
  events[count++]=e;
 }
};
struct Angel {t_pxobject obj; State* s; void* queue; void* timer; void* status; void* meter; void* timing; void* ui; void* display;};
static t_class* klass;
// Send UI changes on the Max main thread, never from the audio callback.
static void showWords(Angel*x){
 auto &s=*x->s;
 auto before=s.sequence.load();
 Player::Highlights words{s.low.load(),s.high.load()};
 if((before&1)||before!=s.sequence.load()){qelem_set(x->ui);return;}
 t_atom indices[128];int n=0;
 for(int i=0;i<128;i++)if(words[i/64]&(uint64_t(1)<<(i%64))){
  atom_setlong(indices+n,i);++n;
 }
 outlet_anything(x->display,gensym("activewords"),n,indices);
}
static void showTiming(Angel*x){
 int ms=x->s->milliseconds.load();
 t_atom a[3];atom_setsym(a,gensym(ms?"Clip":"MIDI"));
 atom_setlong(a+1,ms);atom_setsym(a+2,gensym("ms"));
 outlet_anything(x->timing,gensym("set"),ms?3:1,a);
}
static void pollModern(Angel*x){qelem_set(x->queue);}
static void status(Angel*x,const char* text){
 t_atom a;atom_setsym(&a,gensym(text));outlet_anything(x->status,gensym("set"),1,&a);
}
static void render(Angel *x){
 Settings cfg;
 {lock_guard<mutex> g(x->s->lock);cfg=x->s->cfg;}
 auto &job=x->s->job;
 clock_unset(x->timer);
 Bank b;bool expand=false,preview=false;
 if(cfg.modern && !cfg.text.empty()){
  try{
   if(!job.active() || job.input!=ModernJob::payload(cfg)){
    // Don't sing stale lyrics or a Default voice during inference.
    {lock_guard<mutex> g(x->s->lock);swap(x->s->pending,b);x->s->ready=true;x->s->expand=false;x->s->takeReady=false;}
    b=Bank{};
    string notes;{lock_guard<mutex> g(x->s->lock);notes=x->s->score();}
    job.launch(cfg,notes);
    status(x,"Rendering...");
   }else if(!job.finished && !job.previewSent && job.priority.empty() && job.score.empty()){
    // Clip discovery can finish while the singer is still loading.
    string notes;{lock_guard<mutex> g(x->s->lock);notes=x->s->score();}
    if(!notes.empty())job.submit(cfg,notes,true);
   }
   if(job.finished){
    string notes;
    {lock_guard<mutex> g(x->s->lock);notes=x->s->score();}
    if(notes.empty()||notes==job.score)return;
    job.submit(cfg,notes);
    status(x,"Singing...");
   }
   int stage=job.poll(b);
   if(stage<2)clock_delay(x->timer,12);
   if(!stage)return;
   if(stage==4 || (!job.score.empty() && !job.takeSent)){
    if(stage==2||stage==4){
     {lock_guard<mutex> g(x->s->lock);
      x->s->pendingTake.swap(b.whole[10]);x->s->takeReady=true;}
     status(x,"Phrase ready");
    }else status(x,"Word playback");
    clock_delay(x->timer,12);
    return;
   }
   if(stage==2)clock_delay(x->timer,12);
   preview=stage==1;
   expand=!preview&&job.previewSent;
   b.style=cfg.style;
  }catch(const std::exception& e){
   if(!job.score.empty()){
    job.finished=true;status(x,"Word playback");
    object_error((t_object*)x,"Using word playback: %s",e.what());return;
   }
   job.cancel();status(x,"Modern unavailable");
   object_error((t_object*)x,"Modern: %s",e.what());return;
  }
 }else{
  job.cancel();
  {lock_guard<mutex> g(x->s->lock);x->s->takeReady=false;}
  if(!cfg.modern)b.render(cfg);
 }
 auto count=b.layers[0].size(),words=b.starts.size();
 t_atom line[129];atom_setsym(line,gensym(cfg.text.c_str()));
 for(size_t i=0;i<b.sourceTokens.size();i++)atom_setlong(line+1+i,b.sourceTokens[i]);
 outlet_anything(x->display,gensym("lyrics"),long(words+1),line);
 {lock_guard<mutex> g(x->s->lock);
  x->s->expand=expand&&!x->s->ready;
  swap(x->s->pending,b);x->s->ready=true;
 }
 if(preview){status(x,job.priority.empty()?"Playable ...":"Singing...");return;}
 if(job.takeSent){status(x,job.takeSkipped?"Word playback":"Phrase ready");return;}
 t_atom label[5];
 atom_setlong(label,words);atom_setsym(label+1,gensym(words==1?"word":"words"));
 atom_setsym(label+2,gensym("/"));atom_setlong(label+3,count);
 atom_setsym(label+4,gensym(count==1?"syllable":"syllables"));
 outlet_anything(x->status,gensym("set"),5,label);
}
static void applyEvent(Player&p,const Event &e){
 auto name=e.name;double f=e.value;int v=int(f);
 if(name=="midi")p.midi(v,e.velocity>>8,e.velocity&255);
 else if(name=="note")p.note(v,e.velocity);
 else if(name=="reset"||name=="bang")p.reset();
 else if(name=="poly")p.setPoly(v!=0);
 else if(name=="different"){p.different=v!=0;p.sharedFrom=-1;}
 else if(name=="legato")p.legato=v!=0;
 else if(name=="glide")p.glide=clamp(f,0.,2000.)*.001;
 else if(name=="autoreset")p.autoReset=bool(v);
 else if(name=="pitch")p.pitch(f);
 else if(name=="fit")p.phrasing=2-clamp(v,0,2);
 else if(name=="contour")p.bank.style=v;
 else if(name=="tone")p.toneTarget=clamp(f*.01,-1.,1.);
 else if(name=="vibrato")p.vibratoTarget=clamp(f*.01,-1.,1.);
 else if(name=="volume")p.gain=clamp(f/100.,0.,1.);
 else if(name=="tempo")p.tempo(f);
 else if(name=="running")p.transport(bool(v));
 else if(name=="restartnote")p.restartNote=clamp(v,-1,127);
 else if(name=="startover")p.startNote=clamp(v,-1,127);
 else if(name=="stopnote")p.stopNote=clamp(v,-1,127);
 else if(name=="prevnote")p.prevNote=clamp(v,-1,127);
 else if(name=="nextnote")p.nextNote=clamp(v,-1,127);
 else if(name=="trigchannel")p.triggerChannel=clamp(v,0,16);
 else if(name=="trigshift")p.triggerShift=clamp(v,-24,24);
}
static void message(Angel*x,t_symbol*sym,long ac,t_atom*av){
 string_view name(sym->s_name);
 lock_guard<mutex> g(x->s->lock);
 auto &c=x->s->cfg;
 double f=ac && atom_gettype(av)!=A_SYM?atom_getfloat(av):0;int v=int(f);
 State &s=*x->s;
 if(name=="midibyte"){
  s.midi.byte(v,[&](int status,int a,int b){s.add({"midi",double(status),(a<<8)|b});});
  return;
 }
 if(name=="tempo" && f>0)s.bpm=f;
 if(name=="poly")s.mono=!v;
 if(name=="fit")s.wordMode=v==0;
 if(c.modern && (name=="tempo"||name=="poly"||name=="fit"||name=="endmap"||
      name=="endsession"||name=="arrange"))qelem_set(x->queue);
 if(name=="beginmap"){s.edits.clear();return;}
 if(name=="endmap"){
  for(auto &r:s.edits)r.prepare();
  s.map.clips.swap(s.edits);
  for(auto &r:s.map.clips)r.filter(s.ignoreLow,s.ignoreHigh);
  return;
 }
 if(name=="arrange"){s.map.inSession=false;return;}
 if(name=="stoppedslot"){s.map.inSession=true;s.map.session=Region{};return;}
 if(name=="region"&&ac>=7){
  Region r{atom_getfloat(av+1),atom_getfloat(av+2),atom_getfloat(av+3),atom_getfloat(av+4),v};
  r.origin=atom_getfloat(av+5);r.marker=atom_getfloat(av+6);
  s.edits.push_back(move(r));return;
 }
 if(name=="events"&&!s.edits.empty()){
  auto &notes=s.edits.back().notes;
  for(int i=0;i+2<ac;i+=3)notes.push_back({atom_getfloat(av+i),int(atom_getlong(av+i+1)),atom_getfloat(av+i+2)});
  return;
 }
 if(name=="endsession"&&!s.edits.empty()){
  auto &r=s.edits.back();r.prepare();
  s.launched=!s.map.inSession||s.map.session.id!=r.id||abs(s.map.session.start-r.start)>.0001;
  s.map.inSession=true;s.map.session=move(r);
  s.map.session.filter(s.ignoreLow,s.ignoreHigh);return;
 }
 if(name=="restartnote"||name=="stopnote"||name=="prevnote"||name=="nextnote"||name=="startover"){
  int which=name=="restartnote"?0:name=="stopnote"?1:name=="prevnote"?2:name=="nextnote"?3:4;
  s.setTrigger(which,v);
 }
 if(name=="trigshift")s.setShift(v);
 if(name=="vocaltype"||name=="singer"||name=="expression"||name=="text"||name=="voice"||name=="language"||name=="effort"||name=="style"){
  if(name=="vocaltype")c.modern=clamp(v,0,1);
  else if(name=="singer")c.singer=clamp(v,0,1);
  else if(name=="expression")c.expression=clamp(v,0,2);
  else if(name=="text"){
   c.text.clear();
   for(int i=0;i<ac&&c.text.size()<1024;i++){
    if(i)c.text+=' ';
    if(atom_gettype(av+i)==A_SYM)c.text+=atom_getsym(av+i)->s_name;
    else c.text+=to_string(atom_getlong(av+i));
   }
  }else if(name=="voice")c.voice=clamp(v,0,19);
  else if(name=="language")c.lang=clamp(v,0,1);
  else if(name=="effort")c.effort=clamp(v,0,2);
  else if(name=="style")c.style=clamp(v,0,2);
  else return;
  if(c.modern && name=="style"){
   s.add({"contour",double(c.style),0});
   if(s.ready)s.pending.style=c.style;
   return;
  }
  if((c.modern && (name=="voice"||name=="effort")) ||
    (!c.modern && (name=="singer"||name=="expression")))return;
  qelem_set(x->queue);
 }else x->s->add({name,f,ac>=2?int(atom_getlong(av+1)):0});
}
static void reset(Angel*x){lock_guard<mutex> g(x->s->lock);x->s->add({"reset",0,0});}
static void perform(Angel*x,t_object*,double**,long,double**out,long,long frames,long,void*){
 bool refresh=false;
 unique_lock<mutex> g(x->s->lock,try_to_lock);
 if(g){
  State &s=*x->s;
  if(s.ready){
   refresh=true;
   if(s.expand && s.p.bank.pitches.size()==1 && s.pending.pitches.size()==5)
    s.p.expandModern(s.pending);
   else{swap(s.p.bank,s.pending);s.p.changed();}
   s.ready=false;s.expand=false;
  }
  if(s.takeReady && s.p.adoptTake(s.pendingTake))s.takeReady=false;
  // Live may deliver a downbeat's MIDI before its transport message.
  // Read the clock first, then process all MIDI in its original order.
  for(size_t i=0;i<s.count;i++){
   auto &e=s.events[i];
   if(e.name!="note"&&e.name!="midi"&&e.name!="beat")applyEvent(s.p,e);
  }
  for(size_t i=0;i<s.count;i++)if(s.events[i].name=="beat")
   s.p.locate(s.map,s.events[i].value,min(.04,(frames+.5)/s.p.spb));
  if(s.launched){
   // A delayed slot notification must not fire a second attack.
   if(s.p.autoReset){s.p.manual=false;s.p.pendingReset=!(s.p.key>=0 && s.p.age<.075);}
   s.launched=false;
  }
  // Start normal notes first so a transport note arriving in the same audio
  // block acts on the newly started word, not on the previous one.
  for(size_t i=0;i<s.count;i++)if(s.events[i].name=="note"||s.events[i].name=="midi"){
   auto &e=s.events[i];
   bool raw=e.name=="midi";
   int note=raw?e.velocity>>8:int(e.value),vel=raw?e.velocity&255:e.velocity,ch=raw?int(e.value)&15:0;
   bool on=raw?(int(e.value)&240)==144&&vel>0:vel>0;
   if(on&&s.p.isTransportNote(note,ch))continue;
   if(raw?((int(e.value)&240)==144 && (e.velocity&255)):e.velocity!=0){
    s.p.match(s.map,note);
    if(s.cfg.modern && s.p.planned>0 && s.selectedClip!=s.p.claimedRegion){
     s.selectedClip=s.p.claimedRegion;qelem_set(x->queue);
    }
    s.milliseconds.store(int(round(1000*s.p.planned*s.p.spb/s.p.sr)));
    qelem_set(x->meter);
   }
   applyEvent(s.p,e);
  }
  for(size_t i=0;i<s.count;i++){
   auto &e=s.events[i];
   if(e.name!="note"&&e.name!="midi")continue;
   bool raw=e.name=="midi";
   int note=raw?e.velocity>>8:int(e.value),vel=raw?e.velocity&255:e.velocity,ch=raw?int(e.value)&15:0;
   bool on=raw?(int(e.value)&240)==144&&vel>0:vel>0;
   if(on&&s.p.isTransportNote(note,ch))applyEvent(s.p,e);
  }
  s.count=0;g.unlock();
 }
 // If a message is in flight, finish this block and consume it on the next one.
 auto &audio=*x->s;
 for(long i=0;i<frames;i++)out[0][i]=audio.p.sample();
 auto words=audio.p.highlights();
 if(refresh||words!=audio.previousWords){
  audio.previousWords=words;
  audio.sequence.fetch_add(1);audio.low.store(words[0]);audio.high.store(words[1]);
  audio.sequence.fetch_add(1);qelem_set(x->ui);
 }
}
static void dsp(Angel*x,t_object*chain,short*,double sr,long,long){
 x->s->p.spb*=sr/x->s->p.sr;x->s->p.sr=sr;
 object_method(chain,gensym("dsp_add64"),x,perform,0,nullptr);
}
static void angel_destroy(Angel*x){dsp_free(&x->obj);clock_unset(x->timer);object_free(x->timer);qelem_free(x->ui);qelem_free(x->queue);qelem_free(x->meter);delete x->s;}
static void* create(){
 auto*x=(Angel*)object_alloc(klass);
 if(x){dsp_setup(&x->obj,0);x->display=outlet_new(x,nullptr);x->timing=outlet_new(x,nullptr);x->status=outlet_new(x,nullptr);outlet_new(x,"signal");
 x->s=new State;x->timer=clock_new(x,(method)pollModern);x->ui=qelem_new(x,(method)showWords);x->meter=qelem_new(x,(method)showTiming);x->queue=qelem_new(x,(method)render);qelem_set(x->queue);}
 return x;
}
extern "C" __declspec(dllexport) void ext_main(void*){
 klass=class_new("angelvoice25~",(method)create,(method)angel_destroy,sizeof(Angel),nullptr,0);
 class_addmethod(klass,(method)dsp,"dsp64",A_CANT,0);
 class_addmethod(klass,(method)message,"anything",A_GIMME,0);
 class_addmethod(klass,(method)reset,"bang",0);
 class_dspinit(klass);class_register(CLASS_BOX,klass);
}
