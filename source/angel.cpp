#include "voice.hpp"
#include "ext.h"
#include "ext_obex.h"
#include "z_dsp.h"
using namespace angel;
#include <string_view>
struct Event {string_view name;double value;int velocity;};
struct State {
 mutex lock; Player p; Settings cfg;
 Bank pending;
 atomic<int> milliseconds{0};
 Player::Highlights previousWords{};
 atomic<uint64_t> low{0},high{0};
 atomic<unsigned> sequence{0};
 Timeline map;
 vector<Region> edits;
 bool launched=false;
 bool ready=false;
 array<Event,512> events;
 size_t count=0;
 void add(Event e){
  // If DSP is off, coalesce redundant transport updates and guard against stuck keys.
  if(count && (e.name=="beat"||e.name=="spb") && events[count-1].name==e.name){events[count-1]=e;return;}
  if(count==events.size()){count=1;events[0]={"reset",0,0};}
  events[count++]=e;
 }
};
struct Angel {t_pxobject obj; State* s; void* queue; void* status; void* meter; void* timing; void* ui; void* display;};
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
static void render(Angel *x){
 Settings cfg;
 {lock_guard<mutex> g(x->s->lock);cfg=x->s->cfg;}
 Bank b;b.render(cfg);
 auto count=b.layers[0].size(),words=b.starts.size();
 t_atom line[129];atom_setsym(line,gensym(cfg.text.c_str()));
 for(size_t i=0;i<b.sourceTokens.size();i++)atom_setlong(line+1+i,b.sourceTokens[i]);
 outlet_anything(x->display,gensym("lyrics"),long(words+1),line);
 {lock_guard<mutex> g(x->s->lock);swap(x->s->pending,b);x->s->ready=true;}
 t_atom label[5];
 atom_setlong(label,words);atom_setsym(label+1,gensym(words==1?"word":"words"));
 atom_setsym(label+2,gensym("/"));atom_setlong(label+3,count);
 atom_setsym(label+4,gensym(count==1?"syllable":"syllables"));
 outlet_anything(x->status,gensym("set"),5,label);
}
static void applyEvent(Player&p,const Event &e){
 auto name=e.name;double f=e.value;int v=int(f);
 if(name=="note")p.note(v,e.velocity);
 else if(name=="reset"||name=="bang")p.reset();
 else if(name=="poly")p.setPoly(v!=0);
 else if(name=="different"){p.different=v!=0;p.sharedFrom=-1;}
 else if(name=="legato")p.legato=v!=0;
 else if(name=="glide")p.glide=clamp(f,0.,2000.)*.001;
 else if(name=="autoreset")p.autoReset=bool(v);
 else if(name=="pitch")p.pitch(f);
 else if(name=="fit")p.phrasing=2-clamp(v,0,2);
 else if(name=="volume")p.gain=clamp(f/100.,0.,1.);
 else if(name=="tempo")p.tempo(f);
 else if(name=="running")p.transport(bool(v));
}
static void message(Angel*x,t_symbol*sym,long ac,t_atom*av){
 string_view name(sym->s_name);
 lock_guard<mutex> g(x->s->lock);
 auto &c=x->s->cfg;
 double f=ac && atom_gettype(av)!=A_SYM?atom_getfloat(av):0;int v=int(f);
 State &s=*x->s;
 if(name=="beginmap"){s.edits.clear();return;}
 if(name=="endmap"){
  for(auto &r:s.edits)r.prepare();
  s.map.clips.swap(s.edits);return;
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
  s.map.inSession=true;s.map.session=move(r);return;
 }
 if(name=="text"||name=="voice"||name=="language"||name=="effort"||name=="style"){
  if(name=="text"){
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
  qelem_set(x->queue);
 }else x->s->add({name,f,ac>=2?int(atom_getlong(av+1)):0});
}
static void reset(Angel*x){lock_guard<mutex> g(x->s->lock);x->s->add({"reset",0,0});}
static void perform(Angel*x,t_object*,double**,long,double**out,long,long frames,long,void*){
 bool refresh=false;
 unique_lock<mutex> g(x->s->lock,try_to_lock);
 if(g){
  State &s=*x->s;
  if(s.ready){refresh=true;swap(s.p.bank,s.pending);s.p.changed();s.ready=false;}
  // Live may deliver a downbeat's MIDI before its transport message.
  // Read the clock first, then process all MIDI in its original order.
  for(size_t i=0;i<s.count;i++){
   auto &e=s.events[i];
   if(e.name!="note"&&e.name!="beat")applyEvent(s.p,e);
  }
  for(size_t i=0;i<s.count;i++)if(s.events[i].name=="beat")
   s.p.locate(s.map,s.events[i].value,min(.04,(frames+.5)/s.p.spb));
  if(s.launched){
   // A delayed slot notification must not fire a second attack.
   if(s.p.autoReset)s.p.pendingReset=!(s.p.key>=0 && s.p.age<.075);
   s.launched=false;
  }
  for(size_t i=0;i<s.count;i++)if(s.events[i].name=="note"){
   auto &e=s.events[i];
   if(e.velocity){
    s.p.match(s.map,int(e.value));
    s.milliseconds.store(int(round(1000*s.p.planned*s.p.spb/s.p.sr)));
    qelem_set(x->meter);
   }
   applyEvent(s.p,e);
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
static void angel_destroy(Angel*x){dsp_free(&x->obj);qelem_free(x->ui);qelem_free(x->queue);qelem_free(x->meter);delete x->s;}
static void* create(){
 auto*x=(Angel*)object_alloc(klass);
 if(x){dsp_setup(&x->obj,0);x->display=outlet_new(x,nullptr);x->timing=outlet_new(x,nullptr);x->status=outlet_new(x,nullptr);outlet_new(x,"signal");
 x->s=new State;x->ui=qelem_new(x,(method)showWords);x->meter=qelem_new(x,(method)showTiming);x->queue=qelem_new(x,(method)render);qelem_set(x->queue);}
 return x;
}
extern "C" __declspec(dllexport) void ext_main(void*){
 klass=class_new("angelvoice11~",(method)create,(method)angel_destroy,sizeof(Angel),nullptr,0);
 class_addmethod(klass,(method)dsp,"dsp64",A_CANT,0);
 class_addmethod(klass,(method)message,"anything",A_GIMME,0);
 class_addmethod(klass,(method)reset,"bang",0);
 class_dspinit(klass);class_register(CLASS_BOX,klass);
}
