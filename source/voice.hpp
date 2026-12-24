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
 int vowelStart=0,vowelEnd=0;
 double pulse=0;
 int gateMs=0;
 double root=220,rate=11025.;
 // Look for a high-energy, periodic section inside the syllable.
 void prepare(int hz,int left,int right){
  int period=int(round(rate/hz)), n=int(pcm.size());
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
   int avg=int(round(rate*cycles/hz));
   for(int d=avg-2;d<=avg+2 && d+fade<=loop-left;d++){
    double e=0;
    for(int j=loop-fade;j<loop;j++){
     double diff=pcm[j]-pcm[j-d]; e+=diff*diff;
    }
    if(e<cost){cost=e;span=d;root=rate*cycles/d;}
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
struct Settings { string text="I love you forever"; int voice=0,lang=0,effort=0,style=2,modern=0,singer=0,expression=0; };
struct Bank {
 static constexpr int roots[]={98,131,165,196,220,262,330,392,440,523,659};
 array<vector<Clip>,11> layers,whole;
 vector<int> starts,sourceTokens;
 int style=2;
 vector<int> pitches;
 int takeSlot=10;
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
// MIDI running status, preserving interleaved realtime bytes and channel.
struct MidiReader {
 int status=0,first=-1;
 template<class Emit>void byte(int value,Emit emit){
  if(value<0||value>=248)return;
  if(value>=128){status=value<240?value:0;first=-1;return;}
  if(!status)return;
  int kind=status&240;
  if(kind==192)return;
  if(kind==208){emit(status,value,0);return;}
  if(first<0){first=value;return;}
  emit(status,first,value);first=-1;
 }
};
struct Expression {
 double ratio=1,slide=0,pressure=0;
};
struct Member {
 int wheel=8192,msb=127,lsb=127;
 double range=48,slide=0,pressure=0;
 double bend()const{return (wheel-8192)*range/(wheel>=8192?8191.:8192.);}
};
struct Head {
 int index=-1,layer=0;
 // Advance the pitch phase independently of the timeline. Crossfade
 // adjacent periods so a sustained bend cannot consume the end of a word.
 double bendPhase=0,ratio=1;
 double pitched(const Clip& c,double at)const{
  if(bendPhase==0)return c.read(at);
  double period=c.rate/c.root;
  double readAt=at+bendPhase*period;
  double a=c.read(readAt);
  return a+(c.read(readAt-period)-a)*ramp(bendPhase);
 }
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
 // Pitch-synchronous overlap-add. Both heads move at the MIDI playback
 // rate. Their offsets differ by entire glottal cycles, avoiding hard wraps.
 double hop=0,anchor=0,shift=0,nextShift=0,stretchEnd=0,lengthDelta=0;
 double offsetAt(const Clip& c,double at)const{
  double period=c.rate/c.root;
  double start=c.vowelStart;
  if(at<=start)return 0;
  if(stretchEnd<0){
   // For an open MIDI gate, traverse the middle of the recorded vowel in
   // both directions. Each individual grain is always read forwards.
   double width=(c.vowelEnd-start)*.55;
   double phase=fmod(at-start,width*2.);
   return round((start+min(phase,2*width-phase)-at)/period)*period;
  }
  if(at>=stretchEnd)return -lengthDelta;
  double fraction=(at-start)/(stretchEnd-start);
  return -round(fraction*lengthDelta/period)*period;
 }
 // Crossfade neighboring pitch pulses at a slower local rate than the
 // advancing playhead. Keep the energy peak aligned and leave noise and
 // consonant attacks outside the vowel untouched.
 double vowelRead(const Clip& c,double at)const{
  double ratio=hz/c.root;
  if(ratio<=1.015 || at<=c.vowelStart || at>=c.vowelEnd)return pitched(c,at);
  double period=c.rate/c.root;
  double phase=(at-c.pulse)/period;
  phase-=floor(phase);
  double edge=ramp(min(at-c.vowelStart,c.vowelEnd-at)/(.016*c.rate));
  double delta=period*min(.42,(1.-1./ratio)*.8)*edge;
  double first=at-phase*delta;
  double a=pitched(c,first);
  return a+(pitched(c,first+delta)-a)*ramp(phase);
 }
 double stretched(const Clip& c){
  if(pos<anchor)return pitched(c,pos);
  if(pos>=anchor+hop){
   anchor+=hop;
   shift=nextShift;
   nextShift=offsetAt(c,anchor+hop);
  }
  double a=vowelRead(c,pos+shift);
  return a+(vowelRead(c,pos+nextShift)-a)*ramp((pos-anchor)/hop);
 }
 // Remove short pitch-aligned spans across the word when the gate is short.
 // Crossfading each join preserves consonants at the original MIDI pitch.
 void compress(const Clip &clip,double seconds){
  double speed=clip.rate*hz/clip.root;
  // Fit the whole source into the requested gate. Distribute pitch-aligned
  // skips over the interior, leaving the attack and the final consonant intact.
  double period=clip.rate/clip.root;
  double budget=max(0.018,seconds-.004)*speed;
  double excess=clip.pcm.size()-budget;
  hop=0;
  if(clip.vowelEnd>clip.vowelStart){
   double width=clip.vowelEnd-clip.vowelStart;
   double delta=round(-excess/period)*period;
   if(width+delta>=max(5*period,.048*clip.rate)){
    // Leave consonants and the attack intact. Distribute stretching over
    // the nucleus instead of copying a tiny fragment of a single cycle.
    anchor=clip.vowelStart;shift=0;
    lengthDelta=delta;
    stretchEnd=seconds>1e4?-1:clip.vowelEnd+delta;
    double targetWidth=stretchEnd<0?width:width+delta;
    hop=min({.037*clip.rate,width*.22,targetWidth*.32});
    if(stretchEnd>0)hop=targetWidth/ceil(targetWidth/hop);
    nextShift=offsetAt(clip,anchor+hop);
    exiting=true;
    return;
   }
  }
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
 double color=0,inflection=1,pressure=1,fStep=0,pStep=0;
 int contourFrames=0;
 void off(double seconds){
  if(release<0){release=0;fadeTime=seconds;}
 }
 double next(const Bank &bank,double sr,double target,double duration,double vibrato){
  if(index<0)return 0;
  auto &c=word?bank.whole[layer][index]:bank.layers[layer][index];
  double dt=1/sr;
  if(glideLeft){
   hz*=glideRatio;
   if(!--glideLeft)hz=target;
  }else hz+=(target-hz)*min(1.,dt/.004);
  double speed=c.rate*hz/c.root;
  if(ratio!=1){
   bendPhase+=speed*(ratio-1)*dt*c.root/c.rate;
   bendPhase-=floor(bendPhase);
  }
  double amount=1.+vibrato*(vibrato>0?1.7:1.);
  if(c.gateMs){
   // The take already has its pitch and duration. Bypass both sample
   // compression and formant processing, including on short syllables.
   double a=bank.style==1?.013*max(0.,vibrato):(bank.style==2?.007:.003)*amount;
   double v=a*ramp((age-.12)/.28)*sin((31+color*3)*age+.35*sin(5.1*age));
   double value=pitched(c,pos)*amp*ramp(age/.002);
   pos+=speed*(1+v)*dt;
   age+=dt;
   if(release>=0){
    value*=1-ramp(release/.014);
    release+=dt;
    if(release>=.014)index=-1;
   }
   if(pos>=c.pcm.size())index=-1;
   return value;
  }
  if(bank.pitches.empty() || bank.style==1){
   double depth=bank.style==2?.0055*amount:.016*max(0.,vibrato);
   if(depth>0)speed*=1+depth*sin(33*age)*ramp((age-.06)/.20);
  }else{
   // Each syllable has its own vibrato delay, phase and rate. Calculate
   // these slow changes once per 32 samples and interpolate between them.
   if(!contourFrames){
    contourFrames=32;
    double t=age+32*dt,upper=ramp((hz-320.)/350.);
    double rise=ramp((t-.10-.08*color)/.30);
    double fall=ramp((.135-(duration-t))/.135);
    double motion=sin(t*(7.4+color)+color*5.);
    double wave=sin((30.5+4.4*color)*t+.54*sin(4.5*t+color)+color*4.);
    double depth=amount*(bank.style==2?.0085:.0045)*(1+.36*upper);
    double bend=-(.012+.014*upper)*exp(-t*36.)-.006*fall;
    double drift=.0027*motion+.0016*sin(14.37*t+2*color);
    double pitch=1+bend+drift+depth*rise*(1+.24*motion)*wave;
    double level=1+.045*motion+.034*rise*wave-.11*fall-.065*ramp((t-.48)/1.1);
    fStep=(pitch-inflection)/32.;pStep=(level-pressure)/32.;
   }
   --contourFrames;inflection+=fStep;pressure+=pStep;
   speed*=inflection;
  }
  // Exit only at a complete loop seam. Reserve time for the word ending.
  if(!c.span)exiting=true;
  if(!exiting&&pos<c.loop-c.fade &&
      (release>=0 || age+(c.pcm.size()-pos+c.span)/speed>=duration-.006))exiting=true;
  if(!exiting&&release>=0&&outro<0&&c.span&&c.tail-pos>400*(c.rate/11025.)&&c.tail<c.pcm.size()-250*(c.rate/11025.)){
   outro=c.tail-120*(c.rate/11025.);
   fadeTime=max(fadeTime,.105);
  }
  if(hop && stretchEnd<0 && release>=0 && outro<0){
   outro=max(double(c.vowelStart),c.vowelEnd-.03*c.rate);
   fadeTime=max(fadeTime,.11);
  }
  double val=hop?stretched(c):pitched(c,pos);
  if(steps>0 && pos>=skipAt){
   int more=(extra+steps-1)/steps;
   double jump=skip+more*c.rate/c.root;
   val+=(pitched(c,pos+jump)-val)*ramp((pos-skipAt)/window);
   if(pos>=skipAt+window){
    pos+=jump;skipAt+=jump+goal;
    extra-=more;--steps;
   }
  }
  if(outro>=0){
   val+=(pitched(c,outro)-val)*ramp(release/.014);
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
  if(hop){
   if(stretchEnd>=0 && pos>=c.pcm.size()+lengthDelta)index=-1;
  }else if(pos>=c.pcm.size())index=-1;
  return val*env*amp*(bank.style==1?1.:pressure);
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
 vector<Gate> source;
 uint64_t ignoreLow=0,ignoreHigh=0;
 const LegatoMap &runs(long long pass)const{return pass>0?loopRun:firstRun;}
 void prepare(){
  source=notes;rebuild();
 }
 // Transport notes belong to the device, not the lyric map. Removing them
 // keeps them from taking an ordinal or changing chord/legato grouping.
 void filter(uint64_t low,uint64_t high){
  ignoreLow=low;ignoreHigh=high;rebuild();
 }
 void rebuild(){
  notes.clear();notes.reserve(source.size());
  for(auto &n:source){
   int p=max(0,min(127,n.pitch));
   bool skip=p<64?((ignoreLow>>p)&1ULL):((ignoreHigh>>(p-64))&1ULL);
   if(!skip)notes.push_back(n);
  }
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
 Expression targetExpr,currentExpr;
 double exprLow=0;
 void expression(Expression value,bool fresh=false){
  targetExpr=value;
  if(fresh){currentExpr=value;exprLow=0;}
 }
 bool wholeNote=false;
 int index=-1,until=0,velocity=0;
 double remaining=0,segment=1e6,hz=220,age=0;
 void begin(const Bank &bank,int next){
  if(bank.layers[0].empty())return;

  index=next;
  previous=lead;previous.off(.042);
  lead=Head{};lead.index=index;lead.hz=hz;lead.amp=velocity/127.;
  if(!bank.pitches.empty()){
   lead.color=fmod(.381966*index+.0137*hz+.017*velocity,1.);
   while(lead.layer+1<int(bank.pitches.size()) &&
     hz*hz>bank.pitches[lead.layer]*bank.pitches[lead.layer+1])lead.layer++;
  }else while(lead.layer<10 && hz*hz>Bank::roots[lead.layer]*Bank::roots[lead.layer+1])lead.layer++;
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
 double renderSample(const Bank &bank,double sr,bool down,double vibrato){
  if(!wholeNote&&down&&index>=0&&index+1<until&&age>=segment)begin(bank,index+1);
  double coefficient=min(1.,420./sr);
  auto& v=currentExpr;
  v.ratio+=(targetExpr.ratio-v.ratio)*coefficient;
  v.slide+=(targetExpr.slide-v.slide)*coefficient;
  v.pressure+=(targetExpr.pressure-v.pressure)*coefficient;
  lead.ratio=v.ratio;
  double y=lead.next(bank,sr,hz,segment,vibrato)+previous.next(bank,sr,previous.hz,0.,vibrato);
  exprLow+=(y-exprLow)*8800./(sr+8800.);
  y=(y+v.slide*(.8*y-exprLow))*(1.+.45*v.pressure);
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
 array<Member,16> channels{};
 int noteChannel[128]={},notePitch[128]={};
 Player(){channels[0].range=2;}
 Expression controls(int k)const{
  int ch=noteChannel[k];
  auto& m=channels[ch];auto& global=channels[0];
  return {exp2((m.bend()+(ch?global.bend():0.))/12.),
          clamp(m.slide+(ch?global.slide:0.),-1.,1.),
          min(1.,m.pressure+(ch?global.pressure:0.))};
 }
 void midi(int status,int a,int b){
  int ch=status&15,kind=status&240;
  auto &m=channels[ch];
  if(kind==144||kind==128){note(a,kind==144?b:0,ch);return;}
  if(kind==224)m.wheel=a+(b<<7);
  else if(kind==208)m.pressure=a/127.;
  else if(kind==176){
   if(a==74)m.slide=(b-64)/(b>=64?63.:64.);
   else if(a==101)m.msb=b;
   else if(a==100)m.lsb=b;
   else if(a==6 && m.msb==0 && m.lsb==0)m.range=clamp(b,0,96);
   else if(a==121){m=Member{};m.range=ch?48:2;}
   else if(a==120||a==123){
    if(!ch)stopNotes();
    else for(int k=0;k<128;k++)if(held[k]&&noteChannel[k]==ch)note(notePitch[k],0,ch);
    return;
   }else return;
  }else if(kind!=160)return;
  auto update=[&](int k,Voice& voice){
   if(k<0||!held[k]||(ch&&noteChannel[k]!=ch))return;
   if(kind==160){
    if(notePitch[k]==a)voice.targetExpr.pressure=b/127.;
   }else voice.expression(controls(k));
  };
  if(poly){for(int i=0;i<activeCount;i++)update(active[i],voices[active[i]]);}
  else update(key,*this);
 }
 int held[128]={}, order[128]={}, serial=0;
 double sr=48000,spb=24000,gain=.8,last=0;
 double level=.8,baseline=0,filter=0;
 double toneTarget=0,vibratoTarget=0,tone=0,vibrato=0,toneLow=0;
 bool playing=false,autoReset=true,valid=false;
 double lastBeat=0,planned=0,tolerance=.025;
 int ordinal=-1;
 bool pendingReset=false,manual=false;
 int restartNote=-1,startNote=-1,stopNote=-1,prevNote=-1,nextNote=-1,triggerChannel=0,triggerShift=0,forceStart=-1;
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
   // A manually navigated phrase yields when this note already belongs to the
   // next clip pass or region (Live may deliver its downbeat slightly early).
   if(manual && (r->id!=region || pass!=cycle))manual=false;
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
  if(key>=0)hz=440*exp2((notePitch[key]+transpose-69)/12.);
  if(poly)for(int i=0;i<activeCount;i++){
   int k=active[i];voices[k].hz=440*exp2((notePitch[k]+transpose-69)/12.);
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
 void reset(){for(auto&c:channels){c.wheel=8192;c.pressure=c.slide=0;}pendingReset=false;manual=false;claimedCycle=-1;index=-1;stopNotes();valid=false;}
 void transport(bool run){
  if(playing==run)return;
  playing=run;valid=false;gateCount=0;pendingReset=false;manual=false;claimedCycle=-1;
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
   if(manual)claimed=false;
   pendingReset=!claimed;manual=false;
  }
  lastBeat=beat;valid=true;region=id;cycle=loop;
 }
 // The preview is byte-identical to layer 2 in the expanded bank.
 // Move existing read heads with it, without retriggering or resetting lyrics.
 void expandModern(Bank& full){
  swap(bank,full);
  for(int slot:{9,10})bank.whole[slot].swap(full.whole[slot]);
  bank.takeSlot=full.takeSlot;
  auto remap=[](Voice& v){
   if(v.lead.layer==0)v.lead.layer=2;
   if(v.previous.layer==0)v.previous.layer=2;
  };
  remap(*this);
  for(int i=0;i<activeCount;i++)remap(voices[active[i]]);
 }
 void changed(){
  silence();index=-1;
  if(poly){stopNotes();return;}
  if(key>=0)start();
 }
 // Allocate extra syllables to longer notes, keeping word boundaries when possible.
 int groupEnd(int from,int notes,int gate){
  const auto &clips=bank.layers[0];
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
 // Never replace storage while either audio cursor still reads it.
 bool adoptTake(vector<Clip>& clips){
  int slot=bank.takeSlot==10?9:10;
  if((lead.index>=0 && lead.layer==slot)||(previous.index>=0 && previous.layer==slot))return false;
  bank.whole[slot].swap(clips);bank.takeSlot=slot;
  return true;
 }
 int wordAt(int syllable)const{
  if(syllable<0||bank.starts.empty())return -1;
  auto it=upper_bound(bank.starts.begin(),bank.starts.end(),syllable);
  if(it==bank.starts.begin())return -1;
  return int(it-bank.starts.begin())-1;
 }
 int currentWord()const{return wordAt(index);}
 int travel(int current,int delta,int count)const{
  return current<0?(delta>0?0:count-1):(current+delta+count)%count;
 }
 double timeLeft(const Voice& v)const{
  if(v.remaining>1e5)return -1.;
  double left=v.wholeNote?v.remaining-v.age:v.segment-v.age+v.remaining;
  return max(.02,left);
 }
 // Trigger notes are transport controls, never lyric gates. Preserve held
 // keys and the remaining gate, and only queue a position when nothing sounds.
 void cutVoices(){
  pendingReset=false;ordinal=-1;clipOverlap=false;sharedFrom=-1;
  planned=0;until=0;gateIndex=0;gateCount=0;claimedCycle=-1;claimedRegion=0;
  if(poly){
   for(int i=0;i<activeCount;i++){
    auto &v=voices[active[i]];v.lead.off(.02);
    if(v.previous.release<0)v.previous.off(.02);
   }
   fill_n(held,128,0);key=-1;
  }else stopNotes();
  index=-1;
 }
 void prepareTransport(int target,double left){
  pendingReset=false;ordinal=-1;clipOverlap=false;sharedFrom=-1;
  claimedCycle=-1;claimedRegion=0;gateCount=0;gateIndex=0;
  planned=left<0?0:left*sr/spb;manual=true;
  forceStart=bank.starts[target];
 }
 void rearticulateMono(int target){
  double left=timeLeft(*this);
  // Treat a just-started word as fresh even when Live delivers its two
  // simultaneous notes in adjacent audio blocks. It must not fade into the
  // transport destination, or the old word's onset is still audible.
  bool fresh=lead.index>=0&&lead.age<.12;
  Head keep=previous;
  prepareTransport(target,left);start();
  if(fresh)previous=keep;
 }
 void rearticulatePoly(int slot,int target){
  Voice &v=voices[slot];
  double left=timeLeft(v),savedHz=v.hz;
  int savedVel=v.velocity;
  Head old=v.lead;
  if(old.index>=0&&old.age<.12)old=v.previous;else old.off(.015);
  Expression targetExpr=v.targetExpr,currentExpr=v.currentExpr;double exprLow=v.exprLow;
  prepareTransport(target,left);
  hz=savedHz;velocity=savedVel;start();
  voices[slot]=static_cast<const Voice&>(*this);
  voices[slot].previous=old;
  voices[slot].targetExpr=targetExpr;voices[slot].currentExpr=currentExpr;voices[slot].exprLow=exprLow;
 }
 void transport(int action){
  int count=int(bank.starts.size());
  if(!count)return;
  auto targetFor=[&](int current){
   if(action==2)return 0;
   if(action==0)return current<0?0:current;
   return travel(current,action,count);
  };
  if(poly){
   bool found=false;
   for(int i=0;i<activeCount;i++){
    int k=active[i];
    if(!held[k])continue;
    int target=targetFor(wordAt(voices[k].index));
    rearticulatePoly(k,target);found=true;
   }
   sharedFrom=-1;
   if(found)return;
  }else if(key>=0&&held[key]&&lead.release<0){
   rearticulateMono(targetFor(currentWord()));return;
  }
  int target=targetFor(currentWord());
  prepareTransport(target,-1);
  index=bank.starts[target];until=index+1;
 }
 void triggerStop(){
  cutVoices();forceStart=-1;valid=false;manual=false;region=0;cycle=0;
  lastSlot=lastRegion=-1;lastCycle=-1;
 }
 bool triggerChannelMatches(int ch)const{return triggerChannel==0||triggerChannel-1==ch;}
 int effectiveNote(int note)const{
  return note<0?-1:max(0,min(127,note+triggerShift));
 }
 bool isTransportNote(int midiNote,int ch)const{
  if(!triggerChannelMatches(ch))return false;
  int n=midiNote;
  return (stopNote>=0&&n==effectiveNote(stopNote))||(startNote>=0&&n==effectiveNote(startNote))||
         (restartNote>=0&&n==effectiveNote(restartNote))||
         (nextNote>=0&&n==effectiveNote(nextNote))||(prevNote>=0&&n==effectiveNote(prevNote));
 }
 bool transportNote(int midiNote){
  if(stopNote>=0&&midiNote==effectiveNote(stopNote)){triggerStop();return true;}
  if(startNote>=0&&midiNote==effectiveNote(startNote)){transport(2);return true;}
  if(restartNote>=0&&midiNote==effectiveNote(restartNote)){transport(0);return true;}
  if(nextNote>=0&&midiNote==effectiveNote(nextNote)){transport(1);return true;}
  if(prevNote>=0&&midiNote==effectiveNote(prevNote)){transport(-1);return true;}
  return false;
 }
 void start(){
  int count=int(bank.layers[0].size());
  if(!count)return;
  int forced=forceStart;forceStart=-1;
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
  if(forced>=0){
   // A queued MIDI transport start uses a word boundary, independent of the
   // clip ordinal that happened to be under the playhead.
   from=clamp(forced,0,count-1);gateIndex=0;
  }else if(autoReset && ordinal>=0 && !manual){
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
  if(atWord && ((forced>=0 && phrasing!=0) || phrasing==2 ||
       (phrasing==1 && known && autoReset && gateCount==int(bank.starts.size()))))until=endWord;
  else if(phrasing==1&&known&&autoReset&&count>gateCount)
   until=groupEnd(from,gateCount-gate,gate);
  wholeNote=atWord && until==endWord && phrasing!=0;
  remaining=planned>0?planned*spb/sr:(known?gates[gate]*spb/sr:1e6);
  bool timed=planned>0||known;
  planned=0;ordinal=-1;
  if(wholeNote&&!timed)remaining=1e6;
  if(!same)gateIndex++;
  begin(bank,from);
  if(!poly && wholeNote && phrasing==2 && timed && !bank.pitches.empty()){
   const auto& take=bank.whole[bank.takeSlot];
   if(take.size()==bank.starts.size() && lead.index>=0 && lead.index<int(take.size())){
    const auto& c=take[lead.index];
    if(abs(c.root-hz)<.1 && abs(c.gateMs-segment*1000.)<2.){
     lead.layer=bank.takeSlot;lead.steps=lead.extra=0;lead.hop=0;
    }
   }
  }
 }
 void note(int midiNote,int vel,int ch=0){
  if(midiNote<0||midiNote>127||ch<0||ch>=16)return;
  if(vel>0&&triggerChannelMatches(ch)&&transportNote(midiNote))return;
  int n=midiNote;
  // Same pitch on different member channels gets independent cursors.
  for(int i=0;i<128;i++)if(held[i] && noteChannel[i]==ch && notePitch[i]==midiNote){n=i;break;}
  if(held[n] && (noteChannel[n]!=ch||notePitch[n]!=midiNote)){
   if(!vel)return;
   n=0;while(n<128 && held[n])++n;
   if(n==128)return;
  }
  if(!vel && !held[n])return;
  if(vel){noteChannel[n]=ch;notePitch[n]=midiNote;}

  if(poly){
   held[n]=vel;
   if(!vel){
    if(sounding[n])voices[n].lead.off(.09);
    if(key==n){key=-1;for(int i=0;i<activeCount;i++)if(held[active[i]])key=active[i];}
    return;
   }
   if(bank.layers[0].empty())return;
   key=n;velocity=vel;hz=440*exp2((midiNote+transpose-69)/12.);
   start();
   Head old=sounding[n]?voices[n].lead:Head{};
   old.off(.015);
   voices[n]=static_cast<const Voice&>(*this);
   voices[n].previous=old;voices[n].expression(controls(n),true);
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
  velocity=held[n];pitch(transpose);expression(controls(n),vel&&!tied);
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
  double slew=min(1.,120./sr);
  tone+=slew*(toneTarget-tone);
  vibrato+=slew*(vibratoTarget-vibrato);
  double y=0;
  if(!poly)y=renderSample(bank,sr,key>=0,vibrato);
  else{
   age+=1/sr;
   for(int i=0;i<activeCount;){
    int k=active[i];auto &v=voices[k];
    y+=v.renderSample(bank,sr,held[k]!=0,vibrato);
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
  double cutoff=bank.pitches.empty()?23000.:42000.;
  filter+=(y-baseline-filter)*min(1.,cutoff/sr);
  last+=(filter*level-last)*min(1.,cutoff/sr);
  // Tilt around 1.4 kHz after mixing. At center this is exactly dry.
  toneLow+=(last-toneLow)*(8800./(sr+8800.));
  double bright=last-toneLow;
  // Keep the top end of the Modern pad bright without exaggerating
  // metallic partials or the frication of unvoiced consonants.
  double boost=bank.pitches.empty()?1.35:.55;
  double shaped=last+tone*((tone>0?boost:.85)*bright-(bank.pitches.empty()?.22:.18)*toneLow);
  return clamp(shaped,-1.,1.);
 }
};
}
