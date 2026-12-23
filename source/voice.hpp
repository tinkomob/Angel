#pragma once
#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <sstream>
#include <mutex>
#include <atomic>
#include <tispeech/capi.h>
namespace angel {
using namespace std;
struct Clip {
 vector<float> pcm;
 bool wordStart=false;
 int tail=0,loop=0, span=0, fade=0;
 double root=220;
 // Look for a high-energy, periodic section inside the syllable.
 void prepare(int hz,int left,int right){
  int period=int(round(11025./hz)), n=int(pcm.size());
  root=hz;
  double best=-1;
  for(int i=left+period+(right-left)/3;i+3*period<right;i+=period/2){
   double power=0,err=0;
   for(int j=i;j<i+2*period;j++){
    double a=pcm[j], b=pcm[j+period];
    power+=a*a; err+=(a-b)*(a-b);
   }
   double score=(.2+double(i)/n)*power/(1+10*err/(power+.001));
   if(score>best){best=score;loop=i+period;}
  }
  if(best<.0001){loop=n;span=0;fade=0;return;}
  // Crossfade into a phase-matched earlier cycle, preserving the release.
  fade=period;
  double cost=1e20;
  for(int cycles=3;cycles<=14;cycles++){
   int avg=int(round(11025.*cycles/hz));
   for(int d=avg-2;d<=avg+2 && d+fade<=loop-left;d++){
    double e=0;
    for(int j=loop-fade;j<loop;j++){
     double diff=pcm[j]-pcm[j-d]; e+=diff*diff;
    }
    if(e<cost){cost=e;span=d;root=11025.*cycles/d;}
   }
  }
  if(!span){span=period;root=hz;}
 }
 float read(double p)const{
  int i=int(p);if(i<0||i+1>=int(pcm.size()))return 0;
  double x=p-i;
  double a=pcm[max(0,i-1)], b=pcm[i], c=pcm[i+1], d=pcm[min(i+2,int(pcm.size())-1)];
  return float(b+.5*x*(c-a+x*(2*a-5*b+4*c-d+x*(3*(b-c)+d-a))));
 }
};
struct Settings { string text="I love you forever"; int voice=0,lang=0,effort=0,style=2; };
struct Bank {
 static constexpr int roots[]={98,131,165,196,220,262,330,392,440,523,659};
 array<vector<Clip>,11> layers,whole;
 vector<int> starts,sourceTokens;
 int style=2;
 void render(Settings cfg){
  style=cfg.style;
  for(char &c:cfg.text)if((unsigned char)c<128 && !isalnum((unsigned char)c) && c!='\'') c=' ';
  istringstream words(cfg.text);string word;
  unsigned lang=cfg.lang+1;
  int token=-1;
  while(words>>word && layers[0].size()<128){
   ++token;
   if(word.size()>80)continue;
   char ph[4096]={};
   if(tispeech_text_to_phonemes(lang,word.c_str(),ph,sizeof ph))continue;
   // Isolated function words should keep their full vowel on a sung beat.
   if(lang==1 && (word=="to" || word=="To" || word=="TO")) strcpy(ph," TUW4");
   if(lang==1){
    if(!strcmp(ph," YUW"))strcpy(ph," YUW4");
    if(!strcmp(ph," FOHREH4VER"))strcpy(ph," FOH3REH4VER");
   }
   array<vector<Clip>,11> part;
   array<Clip,11> continuous;
   for(int b=0;b<11;b++){
    int hz=roots[b];
    tispeech_voice_options v{cfg.voice,hz,153,cfg.effort,style==0?0:2,style==0?25:0,0,-1,-1};
    uint8_t *pcm=nullptr;int n=0,sr=0,k=0;tispeech_event *ev=nullptr;
    if(tispeech_synthesize_events(lang,ph,&v,TISPEECH_EVENTS_SYLLABLE|TISPEECH_EVENTS_PHONEME,&pcm,&n,&sr,&ev,&k))continue;
    int a=0,z=n;while(a<z&&abs(int(pcm[a])-128)<3)a++;
    while(z>a&&abs(int(pcm[z-1])-128)<3)z--;
    vector<int> cuts{max(0,a-64)}; bool first=true;
    for(int i=0;i<k;i++)if(ev[i].code==TISPEECH_EVENT_SYLLABLE){
     if(!first && ev[i].sample>cuts.back()+320 && ev[i].sample<z-320)cuts.push_back(ev[i].sample);
     first=false;
    }
    cuts.push_back(min(n,z+48));
    if(z>a)for(size_t i=1;i<cuts.size();i++){
     Clip c;
     for(int j=cuts[i-1];j<cuts[i];j++)c.pcm.push_back((int(pcm[j])-128)/128.f);
     if(c.pcm.size()>64){
      c.wordStart=i==1;
      // Use the vowel nucleus only. A voiced nasal or fricative at the end of
      // a syllable can have more energy than its vowel.
      int left=0,right=0;
      for(int m=0;m<k;m++){
       if(ev[m].code!=TISPEECH_EVENT_PHONEME)continue;
       int at=ev[m].sample-cuts[i-1];
       if(at>=int(c.pcm.size()))break;
       if(right){right=at;break;}
       int code=ev[m].value;
       if(at>=-300 && ((code>=5 && code<=26)||(code>=31&&code<=53))){
        left=max(0,at);right=int(c.pcm.size());
       }
      }
      if(!right){left=0;right=int(c.pcm.size());}
      c.prepare(hz,left,right);
      c.tail=c.loop;
      for(int m=0;m<k;m++)if(ev[m].code==TISPEECH_EVENT_PHONEME && ev[m].value>4 &&
        ev[m].sample>cuts[i-1]+c.loop && ev[m].sample<cuts[i]-180){
       c.tail=ev[m].sample-cuts[i-1];break;
      }
      c.tail=max(c.tail,int(c.pcm.size())-1620);
      // Take the edge off short transients and level very quiet syllables.
      double power=0,peak=0;
      for(float f:c.pcm){power+=f*f;peak=max(peak,abs(double(f)));}
      double scale=min({1.9,.94/max(.01,peak),pow(.135/sqrt(power/c.pcm.size()+1e-8),.64)});
      for(int j=0;j<int(c.pcm.size());j++){
       double edge=min(j,int(c.pcm.size())-1-j);
       c.pcm[j]*=float(scale*min(1.,edge/70.));
       // Restore consonant detail without boosting the steady vowel.
       if(j>0 && (j<c.loop-c.span || j>c.tail)){
        double edgeMix=min(1.,(j<c.loop-c.span?c.loop-c.span-j:j-c.tail)/180.);
        c.pcm[j]=float(clamp(c.pcm[j]*(1.+edgeMix*.45),-.98,.98));
       }
      }
      part[b].push_back(move(c));}
    }
    // Retain full, uninterrupted speech, including transitions over syllable boundaries.
    if(!part[b].empty()){
     auto &w=continuous[b];
     const Clip &last=part[b].back();
     int offset=cuts.back()-cuts.front()-int(last.pcm.size());
     w.root=last.root;w.loop=offset+last.loop;w.span=last.span;w.fade=last.fade;
     w.tail=offset+last.tail;
     double energy=0,peak=0;
     for(int j=cuts.front();j<cuts.back();j++){
      double f=(int(pcm[j])-128)/128.;
      energy+=f*f;peak=max(peak,abs(f));w.pcm.push_back(float(f));
     }
     double gain=min({2.2,.92/max(.01,peak),pow(.16/sqrt(energy/w.pcm.size()+1e-8),.75)});
     double prev=0;
     for(int j=0;j<int(w.pcm.size());j++){
      double y=w.pcm[j],edge=min(j,int(w.pcm.size())-1-j);
      w.pcm[j]=float(clamp((y+.32*(y-prev))*gain*min(1.,edge/48.),-.97,.97));
      prev=y;
     }
    }
    tispeech_free_events(ev);tispeech_free_samples(pcm);
   }
   if(part[5].empty())continue;
   sourceTokens.push_back(token);
   starts.push_back(int(layers[5].size()));
   for(int b=0;b<11;b++){
    whole[b].push_back(part[b].size()==part[5].size()?continuous[b]:continuous[5]);
    auto &src=part[b].size()==part[5].size()?part[b]:part[5];
    for(auto &c:src)layers[b].push_back(c);
   }
  }
 }
};
inline double ramp(double x){
 x=clamp(x,0.,1.);return x*x*(3-2*x);
}
struct Head {
 int index=-1,layer=0;
 double pos=0,age=0,release=-1,hz=220,amp=0,goal=0,fadeTime=.055;
 bool exiting=false,word=false;
 int steps=0,extra=0;
 int glideLeft=0;
 double glideRatio=1;
 void slide(double from,double to,double seconds,double sr){
  glideLeft=int(round(seconds*sr));
  if(glideLeft<=0||from==to){glideLeft=0;hz=to;return;}
  hz=from;glideRatio=exp(log(to/from)/glideLeft);
 }
 double skip=0,skipAt=0,window=0;
 // Remove short pitch-aligned spans across the word when the gate is short.
 // Crossfading each join preserves consonants at the original MIDI pitch.
 void compress(const Clip &clip,double seconds){
  double speed=11025.*hz/clip.root;
  // Fit the whole source into the requested gate. Distribute pitch-aligned
  // skips over the interior, leaving the attack and the final consonant intact.
  double period=11025./clip.root;
  double budget=max(0.018,seconds-.004)*speed;
  double excess=clip.pcm.size()-budget;
  if(excess<period*.45)return;
  int periods=max(1,int(round(excess/period)));
  int joins=max(1,min(periods,int(budget/max(125.,period*2.1))));
  int stride=(periods+joins-1)/joins;
  joins=max(1,periods/stride);
  skip=period*stride;
  double residual=excess-joins*skip;
  // Spread the residual periods over remaining joins.
  extra=max(0,int(round(residual/period)));
  steps=joins;
  goal=budget/(joins+1);
  window=min(goal*.88,max(period*1.45, 80.));
  skipAt=goal-window*.5;
  exiting=true;
 }
 double outro=-1;
 void off(double seconds){
  if(release<0){release=0;fadeTime=seconds;}
 }
 double next(const Bank &bank,double sr,double target,double duration){
  if(index<0)return 0;
  auto &c=word?bank.whole[layer][index]:bank.layers[layer][index];
  double dt=1/sr;
  if(glideLeft){
   hz*=glideRatio;
   if(!--glideLeft)hz=target;
  }else hz+=(target-hz)*min(1.,dt/.004);
  double speed=11025.*hz/c.root;
  if(bank.style==2)speed*=1+.0055*sin(33*age)*ramp((age-.06)/.20);
  // Exit only at a complete loop seam. Reserve time for the word ending.
  if(!c.span)exiting=true;
  if(!exiting&&pos<c.loop-c.fade &&
      (release>=0 || age+(c.pcm.size()-pos+c.span)/speed>=duration-.006))exiting=true;
  if(!exiting&&release>=0&&outro<0&&c.span&&c.tail-pos>400&&c.tail<c.pcm.size()-250){
   outro=c.tail-120;
   fadeTime=max(fadeTime,.105);
  }
  double val=c.read(pos);
  if(steps>0 && pos>=skipAt){
   int more=(extra+steps-1)/steps;
   double jump=skip+more*11025./c.root;
   val+=(c.read(pos+jump)-val)*ramp((pos-skipAt)/window);
   if(pos>=skipAt+window){
    pos+=jump;skipAt+=jump+goal;
    extra-=more;--steps;
   }
  }
  if(outro>=0){
   val+=(c.read(outro)-val)*ramp(release/.014);
   outro+=speed*dt;
  }
  pos+=speed*dt;
  if(!exiting&&pos>=c.loop){
   pos-=c.span*(1+floor((pos-c.loop)/c.span));
   if(release>=0 || age+(c.pcm.size()-pos+c.span)/speed>=duration-.006)exiting=true;
  }
  double env=ramp(age/.006);
  if(release>=0){
   env*=1-ramp((release/fadeTime-.16)/.84);
   release+=dt;
   if(release>=fadeTime)index=-1;
  }
  age+=dt;
  if(pos>=c.pcm.size())index=-1;
  return val*env*amp;
 }
};
// Loop boundaries are measured in Live quarter-note beats, including pickup offsets.
struct Gate { double at; int pitch; double length; };
// Connected runs of overlapping MIDI gates. The farthest held end matters
// when a long note surrounds several shorter notes. Touching gates stay separate.
struct LegatoMap {
 int base=0;
 vector<int> group;
 vector<double> lengths;
 void build(const vector<Gate>&notes,int first,double limit){
  base=first;group.clear();lengths.clear();
  double onset=0,end=0;
  for(int i=base;i<int(notes.size());i++){
   const auto &n=notes[i];
   if(n.at>=limit)break;
   if(lengths.empty()||n.at>=end-1e-6){
    onset=n.at;end=onset;lengths.push_back(0);
   }
   end=max(end,min(limit,n.at+n.length));
   lengths.back()=end-onset;
   group.push_back(int(lengths.size())-1);
  }
 }
};
struct Region {
 double start=0,end=0,first=0,period=0;
 int id=0;
 vector<double> gates; // Small phrase layout for Fit
 double origin=0,marker=0;
 vector<Gate> notes;
 vector<int> chord;
 vector<double> chordLengths;
 LegatoMap firstRun,loopRun;
 const LegatoMap &runs(long long pass)const{return pass>0?loopRun:firstRun;}
 void prepare(){
  double limit=(period>0?min(end,first):end)-origin;
  firstRun.build(notes,offset(0),limit);
  if(period>0)loopRun.build(notes,offset(1),first-origin);
  gates.clear();
  chord.clear();chordLengths.clear();
  double onset=-1e30;
  for(auto &n:notes){
   if(notes.size()<=128)gates.push_back(n.length);
   if(chordLengths.empty()||n.at-onset>1e-6){
    onset=n.at;chordLengths.push_back(n.length);
   }else chordLengths.back()=min(chordLengths.back(),n.length);
   chord.push_back(int(chordLengths.size())-1);
  }
 }
 // Search both sides of the wrap. The host clock may trail a MIDI attack
 // by a vector. Return a note index relative to this pass, excluding pickups.
 int offset(double pass)const{
  double left=pass>0?first-origin-period:marker;
  return int(lower_bound(notes.begin(),notes.end(),left-1e-6,
   [](const Gate &g,double at){return g.at<at;})-notes.begin());
 }
 double duration(double beat,int key,double tolerance,int &ordinal,long long *matchedPass=nullptr)const{
  double distance=1e10,result=0;
  ordinal=-1;
  long long lo=cycle(beat-tolerance),hi=cycle(beat+tolerance);
  for(long long pass=lo;pass<=hi && pass<=lo+2;pass++){
   double local=beat-origin-pass*period;
   double boundary=period>0?min(end,first+pass*period):end;
   int base=offset(pass);
   auto it=lower_bound(notes.begin()+base,notes.end(),local-tolerance,
    [](const Gate &g,double at){return g.at<at;});
   for(;it!=notes.end()&&it->at<=local+tolerance;++it){
    if(it->pitch!=key)continue;
    double error=abs(it->at-local),room=boundary-(origin+pass*period+it->at);
    if(error>=distance || room<=0)continue;
    distance=error;ordinal=int(it-notes.begin())-base;
    if(matchedPass)*matchedPass=pass;
    result=min(it->length,room);
   }
  }
  return result;
 }
 long long cycle(double beat)const{
  return period>0 && beat>=first ? 1+(long long)floor((beat-first)/period) : 0;
 }
};
struct Timeline {
 vector<Region> clips;
 Region session;
 bool inSession=false;
 const Region* at(double beat)const{
  if(inSession)return session.id && beat<session.end ? &session : nullptr;
  auto it=upper_bound(clips.begin(),clips.end(),beat,[](double b,const Region&r){return b<r.start;});
  if(it==clips.begin())return nullptr;
  --it;
  return beat<it->end ? &*it : nullptr;
 }
};
// Each key has its own audio cursors and release, sharing immutable speech samples.
struct Voice {
 Head lead,previous;
 bool wholeNote=false;
 int index=-1,until=0,velocity=0;
 double remaining=0,segment=1e6,hz=220,age=0;
 void begin(const Bank &bank,int next){
  if(bank.layers[0].empty())return;

  index=next;
  previous=lead;previous.off(.042);
  lead=Head{};lead.index=index;lead.hz=hz;lead.amp=velocity/127.;
  while(lead.layer<10 && hz*hz>Bank::roots[lead.layer]*Bank::roots[lead.layer+1])lead.layer++;
  age=0;
  if(wholeNote){
   lead.word=true;
   lead.index=int(lower_bound(bank.starts.begin(),bank.starts.end(),index)-bank.starts.begin());
   segment=remaining;
   const Clip& c=bank.whole[lead.layer][lead.index];
   lead.compress(c,segment);

   return;
  }
  double sum=0;
  for(int j=index;j<until;j++)sum+=bank.layers[lead.layer][j].pcm.size();
  segment=remaining*bank.layers[lead.layer][index].pcm.size()/sum;
  remaining-=segment;
  lead.compress(bank.layers[lead.layer][index],segment);
  age=0;
 }
 double renderSample(const Bank &bank,double sr,bool down){
  if(!wholeNote&&down&&index>=0&&index+1<until&&age>=segment)begin(bank,index+1);
  double y=lead.next(bank,sr,hz,segment)+previous.next(bank,sr,previous.hz,0.);
  age+=1/sr;
  return y;
 }
};
struct Player : Voice {
 Bank bank;
 bool poly=false,different=false,legato=false;
 double glide=.080;
 array<Voice,128> voices{};
 int active[128]={},activeCount=0;
 bool sounding[128]={};
 double mixGain=1;
 long long frame=0,lastOn=-100000;
 int sharedFrom=-1,sharedGate=0,lastSlot=-1,lastRegion=-1;
 long long lastCycle=-1;
 bool clipOverlap=false;
 double transpose=0;
 int phrasing=2;
 int gateCount=0,gateIndex=0;
 double gates[128]={};
 int key=-1;
 int held[128]={}, order[128]={}, serial=0;
 double sr=48000,spb=24000,gain=.8,last=0;
 double level=.8,baseline=0,filter=0;
 bool playing=false,autoReset=true,valid=false;
 double lastBeat=0,planned=0,tolerance=.025;
 int ordinal=-1;
 bool pendingReset=false;
 int claimedRegion=0;
 long long claimedCycle=-1;
 void layout(const Region*r,long long pass){
  int base=r&&!r->notes.empty()?r->offset(pass):0;
  if(r && legato && !poly && !r->runs(pass).lengths.empty()){
   const auto &dur=r->runs(pass).lengths;
   gateCount=dur.size()<=128?int(dur.size()):0;
   if(gateCount)copy_n(dur.data(),gateCount,gates);
   return;
  }
  if(r && poly && !different && base<int(r->chord.size())){
   int group=r->chord[base],n=int(r->chordLengths.size())-group;
   gateCount=n<=128?n:0;
   if(gateCount)copy_n(r->chordLengths.data()+group,gateCount,gates);
   return;
  }
  gateCount=r?clamp(int(r->gates.size())-base,0,128):0;
  if(gateCount)copy_n(r->gates.data()+base,gateCount,gates);
 }
 void match(const Timeline &map,int midi){
  planned=0;ordinal=-1;clipOverlap=false;
  if(!playing||!valid)return;
  // Look into the next region as well if a note is just ahead of the clock.
  const Region*r=map.at(lastBeat);
  const Region*next=map.at(lastBeat+tolerance);
  long long pass=0;
  if(r)planned=r->duration(lastBeat,midi,tolerance,ordinal,&pass);
  if(!planned && next && next!=r){
   r=next;planned=r->duration(lastBeat,midi,tolerance,ordinal,&pass);
  }
  if(planned>0){
   int base=r->offset(pass),slot=base+ordinal;
   if(poly && !different && slot<int(r->chord.size()))
    ordinal=r->chord[slot]-r->chord[base];
   if(legato && !poly && ordinal<int(r->runs(pass).group.size())){
    const auto &runs=r->runs(pass);
    int group=runs.group[ordinal];
    clipOverlap=ordinal>0 && runs.group[ordinal-1]==group;
    planned=runs.lengths[group];
    ordinal=group;
   }else if(!poly && key>=0 && slot>base){
    const auto &prior=r->notes[slot-1];
    clipOverlap=prior.at+prior.length>r->notes[slot].at+1e-6;
   }
   layout(r,pass);
   claimedRegion=r->id;claimedCycle=pass;
  }else claimedCycle=-1;
 }
 void tempo(double bpm){
  if(bpm<=0)return;
  double before=spb;spb=sr*60./bpm;
  if(poly && before>0)for(int i=0;i<activeCount;i++){
   auto &v=voices[active[i]];
   if(v.segment<1e5){v.segment=v.age+max(0.,v.segment-v.age)*spb/before;v.remaining*=spb/before;}
  }
  if(key>=0 && segment<1e5 && before>0){
   double ratio=spb/before;
   segment=age+max(0.,segment-age)*ratio;remaining*=ratio;
  }
 }
 int region=0;
 long long cycle=0;
 void pitch(double semis){
  transpose=clamp(semis,-24.,24.);
  if(key>=0)hz=440*exp2((key+transpose-69)/12.);
  if(poly)for(int i=0;i<activeCount;i++){
   int k=active[i];voices[k].hz=440*exp2((k+transpose-69)/12.);
  }
 }
 void silence(){
  for(int i=0;i<activeCount;i++)sounding[active[i]]=false;
  activeCount=0;lead=previous=Head{};sharedFrom=-1;
 }
 void setPoly(bool value){
  if(poly==value)return;
  reset();silence();poly=value;mixGain=1;
 }
 void stopNotes(){
  for(int i=0;i<activeCount;i++)voices[active[i]].lead.off(.02);
  sharedFrom=-1;key=-1;fill_n(held,128,0);serial=0;lead.off(.02);}
 void reset(){pendingReset=false;claimedCycle=-1;index=-1;stopNotes();valid=false;}
 void transport(bool run){
  if(playing==run)return;
  playing=run;valid=false;gateCount=0;pendingReset=false;claimedCycle=-1;
  if(!run){stopNotes();if(autoReset)index=-1;}
 }
 void locate(const Timeline &map,double beat,double ahead){
  if(!playing)return;
  tolerance=clamp(ahead*2.5,.025,.12);
  double now=beat+ahead;
  const Region*r=map.at(now);

  int id=r?r->id:0;
  long long loop=r?r->cycle(now):0;
  layout(r,loop);
  if(valid && autoReset && (beat<lastBeat-.00001 || id!=region || cycle!=loop)){
   // Commit a rewind only on note-on. Never rewind an active word or a
   // first note that was already matched to the incoming loop.
   bool claimed=id==claimedRegion && loop==claimedCycle && beat>=lastBeat;
   pendingReset=!claimed;
  }
  lastBeat=beat;valid=true;region=id;cycle=loop;
 }
 void changed(){
  silence();index=-1;
  if(poly){stopNotes();return;}
  if(key>=0)start();
 }
 // Allocate extra syllables to longer notes, keeping word boundaries when possible.
 int groupEnd(int from,int notes,int gate){
  const auto &clips=bank.layers[5];
  int available=int(clips.size())-from;
  if(notes<=1)return int(clips.size());
  if(available<=notes)return from+1;
  double total=0;
  for(int j=gate;j<gateCount;j++)total+=gates[j];
  double ideal=available*gates[gate]/max(.001,total);
  int best=1;double cost=1e9;
  for(int k=1;k<=available-notes+1;k++){
   double penalty=abs(k-ideal)+(clips[from+k].wordStart?0:1.55); if(available-k>notes-1 && gates[gate]>.8 && *max_element(gates+gate+1,gates+gateCount)<gates[gate]*.75)penalty+=2;
   if(penalty<cost){best=k;cost=penalty;}
  }
  return from+best;
 }
 void start(){
  int count=int(bank.layers[5].size());
  if(!count)return;
  bool same=poly&&!different&&sharedFrom>=0&&frame-lastOn<=sr*.012
    && (ordinal<0 || (lastSlot==ordinal && claimedRegion==lastRegion && claimedCycle==lastCycle));
  if(autoReset && pendingReset && !same)index=-1;
  pendingReset=false;
  if(index<0)gateIndex=0;
  int from=index<0?0:until%count;
  bool known=playing&&gateCount>0;
  int gate=known?(ordinal>=0&&ordinal<gateCount?ordinal:gateIndex%gateCount):0;
  // With Reset on, use the actual MIDI slot rather than the number of
  // received note-ons. This also handles seeks and missed/muted attacks.
  if(autoReset && ordinal>=0){
   gateIndex=ordinal;
   if(phrasing==2 || (phrasing==1 && gateCount==int(bank.starts.size())))
    from=bank.starts[ordinal%bank.starts.size()];
   else if(phrasing==1 && known && count>gateCount){
    from=0;
    for(int g=0;g<gate;g++)from=groupEnd(from,gateCount-g,g);
   }else from=ordinal%count;
  }
  if(same){from=sharedFrom;gate=sharedGate;}
  else{
   sharedFrom=from;sharedGate=gate;lastOn=frame;lastSlot=ordinal;
   lastCycle=claimedCycle;lastRegion=claimedRegion;
  }
  until=from+1;
  auto it=lower_bound(bank.starts.begin(),bank.starts.end(),from);
  bool atWord=it!=bank.starts.end()&&*it==from;
  int endWord=atWord&&it+1!=bank.starts.end()?*(it+1):count;
  if(atWord && (phrasing==2 || (phrasing==1 && known && autoReset && gateCount==int(bank.starts.size()))))until=endWord;
  else if(phrasing==1&&known&&autoReset&&count>gateCount)
   until=groupEnd(from,gateCount-gate,gate);
  wholeNote=atWord && until==endWord && phrasing!=0;
  remaining=planned>0?planned*spb/sr:(known?gates[gate]*spb/sr:1e6);
  bool timed=planned>0||known;
  planned=0;ordinal=-1;
  if(wholeNote&&!timed)remaining=1e6;
  if(!same)gateIndex++;
  begin(bank,from);
 }
 void note(int n,int vel){
  if(n<0||n>127)return;

  if(poly){
   held[n]=vel;
   if(!vel){
    if(sounding[n])voices[n].lead.off(.09);
    if(key==n){key=-1;for(int i=0;i<activeCount;i++)if(held[active[i]])key=active[i];}
    return;
   }
   if(bank.layers[0].empty())return;
   key=n;velocity=vel;hz=440*exp2((n+transpose-69)/12.);
   start();
   Head old=sounding[n]?voices[n].lead:Head{};
   old.off(.015);
   voices[n]=static_cast<const Voice&>(*this);
   voices[n].previous=old;
   if(!sounding[n]){sounding[n]=true;active[activeCount++]=n;}
   return;
  }
  bool tied=legato && vel>0 && key>=0 && lead.release<0 && (ordinal<0 || clipOverlap);
  bool overlap=key>=0 && key!=n && lead.release<0 && age>0
     && (ordinal<0 || clipOverlap);
  double fromHz=lead.hz;
  held[n]=vel;
  if(vel)order[n]=++serial;
  else if(key!=n)return;
  else{n=-1;for(int i=0;i<128;i++)if(held[i]&&(n<0||order[i]>order[n]))n=i;}
  key=n;
  if(key<0){lead.off(.09);return;}
  velocity=held[n];pitch(transpose);
  if(tied){
   // Keep the original cursor, envelope and lyric. Only its pitch moves.
   // The next detached attack consumes the next group, including with Reset on.
   lead.slide(fromHz,hz,glide,sr);
   planned=0;ordinal=-1;clipOverlap=false;
   return;
  }
  if(vel){
   start();
   if(overlap&&glide>0){
    double seconds=min(glide,segment);
    // Retiming accounts for the slower/faster read rate during the pitch ramp.
    if(segment<1e5 && lead.index>=0 && abs(fromHz-hz)>.01){
     const Clip &clip=wholeNote?bank.whole[lead.layer][lead.index]:bank.layers[lead.layer][lead.index];
     double ratio=fromHz/hz;
     double equivalent=segment+seconds*((ratio-1)/log(ratio)-1);
     lead.steps=lead.extra=0;lead.exiting=false;
     lead.compress(clip,equivalent);
    }
    lead.slide(fromHz,hz,seconds,sr);
   }
  }else lead.slide(fromHz,hz,glide,sr);
 }
 // Track held gates rather than release tails. Recompute the union so that
 // releasing one of several keys on the same word cannot clear the others.
 using Highlights=array<uint64_t,2>;
 Highlights highlights()const{
  Highlights mask{};
  auto mark=[&](const Voice&v){
   if(v.index<0||bank.starts.empty())return;
   auto it=upper_bound(bank.starts.begin(),bank.starts.end(),v.index);
   if(it==bank.starts.begin())return;
   size_t word=(it-bank.starts.begin())-1;
   if(word<128)mask[word/64]|=uint64_t(1)<<(word%64);
  };
  if(poly){
   for(int i=0;i<activeCount;i++){
    int k=active[i];
    if(held[k])mark(voices[k]);
   }
  }else if(key>=0)mark(*this);
  return mask;
 }
 double sample(){
  ++frame;
  double y=0;
  if(!poly)y=renderSample(bank,sr,key>=0);
  else{
   age+=1/sr;
   for(int i=0;i<activeCount;){
    int k=active[i];auto &v=voices[k];
    y+=v.renderSample(bank,sr,held[k]!=0);
    if(v.lead.index<0&&v.previous.index<0&&!held[k]){
     sounding[k]=false;active[i]=active[--activeCount];
    }else ++i;
   }
   double target=1./sqrt(double(max(1,activeCount)));
   mixGain+=(target-mixGain)*min(1.,(target<mixGain?800.:30.)/sr);
   y*=mixGain;
  }
  level+=(gain-level)*min(1.,180./sr);
  baseline+=(y-baseline)*min(1.,105./sr);
  filter+=(y-baseline-filter)*min(1.,23000./sr);
  last+=(filter*level-last)*min(1.,23000./sr);
  return clamp(last,-1.,1.);
 }
};
}
