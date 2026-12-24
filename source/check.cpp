#include "modern.hpp"
#include <iostream>
#include <fstream>
using namespace angel;
static int mpeTest(){
 MidiReader stream;
 Player p;
 p.setPoly(true);
 p.different=true;
 p.bank.render(Settings{});
 auto input=[&](initializer_list<int> data){
  for(int n:data)stream.byte(n,[&](int s,int a,int b){p.midi(s,a,b);});
 };
 input({0x91,60,112,0x92,64,0xf8,110,0xe1,0,56,0xd1,100,0xb1,74,127});
 for(int j=0;j<2400;j++)p.sample();
 auto &a=p.voices[60],&b=p.voices[64];
 if(abs(a.currentExpr.ratio-exp2(-.5))>.0001||a.currentExpr.pressure<.78||a.currentExpr.slide<.99)return 130;
 if(b.currentExpr.ratio!=1||b.currentExpr.pressure||b.currentExpr.slide)return 131;
 input({0x93,60,100,0xe3,127,127});
 if(p.activeCount!=3||p.highlights()[0]!=7)return 132;
 input({0x81,60,64,0x92,64,0});
 if(p.highlights()[0]!=4)return 133;
 input({0xb3,101,0,100,0,6,12,0xe3,127,127});
 for(int i=0;i<2400;i++)p.sample();
 if(abs(p.voices[0].currentExpr.ratio-2.)>.001)return 134;
 input({0xb0,123,0});
 if(p.highlights()[0])return 135;
 // Check the audio itself against a 622 Hz gate bending down one semitone.
 Player q;q.bank.pitches={622};q.bank.starts={0};q.bank.style=1;
 Clip c;c.root=440*exp2(6./12);c.rate=48000;c.gateMs=1000;
 for(int i=0;i<48000;i++)c.pcm.push_back(float(.25*sin(6.28318530718*c.root*i/c.rate)));
 q.bank.layers[0]={c};q.bank.whole[0]={c};q.bank.whole[10]={c};
 q.planned=2;q.midi(0x91,75,110);
 int count=0;double previous=0;
 for(int i=0;i<48000;i++){
  if(i==12000)q.midi(0xe1,85,62);
  double v=q.sample();
  if(i>=23000&&i<47000&&previous<=0&&v>0)count++;
  previous=v;
 }
 if(abs(count*2-587)>3||abs(q.lead.pos-48000)>2)return 136;
 cout<<"PASS: MPE 14-bit bend, slide, pressure, running status, unison, independent note-off, "
     <<count*2<<" Hz, unchanged gate"<<endl;
 return 0;
}
static int priorityTest(int singer){
 ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;cfg.expression=1;
 const string score=" 67 682 65 341 66 341 70 1364 70 1364 70 1364";
 for(int n=0;n<3;n++){
  cfg.text=n==0?"Sing my song and drift away":"Take my hand and fly away";
  // Keep the same phonemes but force a cache miss across repeated test runs.
  auto stamp=GetTickCount64();
  for(int bit=0;bit<32;bit++)cfg.text+=(stamp>>bit)&1?' ':'\t';
  auto start=GetTickCount64();
  if(n==0){
   job.launch(cfg);
   Sleep(50); // Live returned the clip after the initial lyrics request.
   job.submit(cfg,score,true);
  }else job.launch(cfg,score);
  Player p;bool got=false;
  for(;;){
   Bank b;int stage=job.poll(b);
   auto ms=GetTickCount64()-start;
   if(ms>180000)return 137;
   if(!stage){Sleep(12);continue;}
   cout<<singer<<" "<<n<<" stage "<<stage<<" "<<ms<<" ms"<<endl;
   if(stage==1)swap(p.bank,b);
   if(stage==4){
    if(!p.adoptTake(b.whole[10]))return 138;
    p.tempo(88);p.planned=1;p.midi(0x91,67,110);got=true;
    if(p.lead.layer<9)return 139;
    for(int j=0;j<4000;j++)p.sample();
   }
   if(stage==2){
    if(got){
     Player ref=p;p.expandModern(b);
     for(int j=0;j<4000;j++)if(p.sample()!=ref.sample())return 140;
    }else return 141;
    break;
   }
  }
 }
 return 0;
}
static bool checkXY(Player& p){
 p.reset();p.silence();p.setPoly(false);p.phrasing=2;
 p.note(60,110);
 for(int j=0;j<8000;j++)p.sample();
 auto held=p.highlights();
 double before=p.lead.age;
 vector<Player> testVoices(3,p);
 auto &neutral=testVoices[0],&bright=testVoices[1],&wide=testVoices[2];
 bright.toneTarget=1;wide.vibratoTarget=1;
 double toneDiff=0,vibratoDiff=0;
 for(int j=0;j<32000;j++){
  double dry=neutral.sample();
  toneDiff+=abs(bright.sample()-dry);
  vibratoDiff+=abs(wide.sample()-dry);
  p.toneTarget=j<16000?-1:1;
  p.vibratoTarget=j<16000?1:-1;
  double y=p.sample();
  if(!isfinite(y)||abs(y)>1||p.highlights()!=held)return false;
 }
 if(p.lead.age<=before||toneDiff<.1||vibratoDiff<.1)return false;
 p.setPoly(true);p.different=true;p.note(55,100);p.note(62,100);
 held=p.highlights();
 p.toneTarget=p.vibratoTarget=0;
 for(int j=0;j<9000;j++)if(!isfinite(p.sample()))return false;
 return held==p.highlights() && held[0]==3 && abs(p.tone)+abs(p.vibrato)<1.e-6;
}
static int phraseTest(int singer){
 ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;cfg.expression=1;
 cfg.text="Take my hand and fly away";
 Timeline timeline;
 Region region{0,16,8,8,17};
 region.notes={{0,67,1},{1,65,.5},{1.5,66,.5},{2,70,2},{4,70,2},{6,70,2}};
 region.prepare();timeline.clips.push_back(region);
 auto score=clipScore(&region,88.);
 if(score!=" 67 682 65 341 66 341 70 1364 70 1364 70 1364")return 111;
 region.notes[1].at=0;
 if(!clipScore(&region,88.).empty())return 112;
 job.launch(cfg);
 Player p;
 for(int pass=0;pass<2;pass++){
  if(pass)job.submit(cfg,score);
  for(int i=0;;i++){
   Bank next;
   int stage=job.poll(next);
   if(stage==2){
    if(pass){
     if(next.whole[10].size()!=6||!p.adoptTake(next.whole[10]))return 113;
    }else swap(p.bank,next);
    break;
   }
   if(stage==3||i>5000)return 114;
   Sleep(25);
  }
  p.reset();p.silence();p.tempo(88);p.transport(true);p.glide=.244;
  p.toneTarget=1;p.vibratoTarget=-1;p.tone=1;p.vibrato=-1;
  ofstream out(string(singer?"liee":"tiger")+(pass?"-phrase17.raw":"-fallback17.raw"),ios::binary);
  for(int cycle=0;cycle<2;cycle++){
   int idx=0;
   for(auto n:timeline.clips.front().notes){
    p.locate(timeline,n.at+8*cycle,.002);p.match(timeline,n.pitch);
    p.note(n.pitch,112);
    if((p.lead.layer>=9)!=bool(pass)||p.lead.index!=idx++)return 115;
    double energy=0;
    for(int j=0;j<int(round(p.spb*n.length));j++){
     float y=float(p.sample());
     if(!isfinite(y)||abs(y)>1)return 116;
     energy+=y*y;out.write((char*)&y,4);
    }
    if(energy<.1)return 117;
    if(pass && abs(p.lead.pos/44100.-n.length*60./88.)>.012)return 119;
    p.note(n.pitch,0);
   }
  }
  p.pitch(12);p.planned=1;p.note(67,100);
  if(p.lead.layer>=9)return 118;
  p.note(67,0);p.pitch(0);
 }
 cout<<"PASS: native phrase, clip, loop, XY, transposition fallback "<<singer<<endl;
 return 0;
}
static int highTest(int singer){
 ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;cfg.expression=1;
 for(bool vowels:{true,false}){
  cfg.text=vowels?"aaa uuu eee ooo":"Fly into the light";
  auto start=GetTickCount64();
  job.launch(cfg);
  Player p;
  for(;;){
   Bank b;
   int stage=job.poll(b);
   auto ms=GetTickCount64()-start;
   if(ms>120000)return 101;
   if(stage)cout<<singer<<" "<<cfg.text<<" "<<stage<<" "<<ms<<" ms"<<endl;
   if(stage==2){swap(b,p.bank);break;}
   Sleep(25);
  }
  if(p.bank.starts.size()!=4)return 102;
  ofstream out(string(singer?"liee":"tiger")+(vowels?"-high.raw":"-words.raw"),ios::binary);
  p.phrasing=2;
  for(int note:{72,76,79,74}){
   double secs=vowels?1.18:(note==79?.4:note==74?1.4:.75);
   p.planned=secs*p.sr/p.spb;
   p.note(note,115);
   double energy=0;
   for(int j=0;j<int((secs+.025)*p.sr);j++){
    if(j==int(secs*p.sr))p.note(note,0);
    float v=float(p.sample());
    if(!isfinite(v) || abs(v)>1.)return 103;
    out.write((char*)&v,4);
    energy+=v*v;
   }
   if(energy<1)return 104;
  }
 }
 return 0;
}
static int speedTest(int singer){
 ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;
 for(auto text:{"Dream in vivid color","When the sunlight fades","When the sunlight breaks","When the sunlight breaks"}){
  Player p;
  cfg.text=text;
  auto started=GetTickCount64();
  job.launch(cfg);
  bool preview=false;
  for(;;){
   Bank next;
   int stage=job.poll(next);
   auto ms=GetTickCount64()-started;
   if(ms>180000)return 89;
   if(!stage){Sleep(25);continue;}
   cout<<singer<<" "<<text<<(stage==1?" preview ":" full ")<<ms<<" ms"<<endl;
   if(stage==1){
    preview=true;swap(p.bank,next);
    p.setPoly(true);p.different=true;p.note(55,100);p.note(65,100);
    for(int j=0;j<6200;j++)p.sample();
   }else{
    if(preview){
     Player reference=p;
     p.expandModern(next);
     for(int j=0;j<4000;j++)if(p.sample()!=reference.sample())return 90;
     if(p.highlights()[0]!=3)return 91;
    }else swap(p.bank,next);
    if(p.bank.pitches.size()!=5||p.bank.starts.size()!=4)return 92;
    break;
   }
  }
 }
 return 0;
}
static int vowelTest(int singer){
 ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;cfg.expression=1;
 cfg.text="aaa uuu eee ooo";
 Player p;
 job.launch(cfg);
 for(int i=0;;i++){
  Bank next;
  if(job.poll(next)==2){swap(p.bank,next);break;}
  if(i>3000)return 93;
  Sleep(25);
 }
 if(p.bank.starts!=vector<int>{0,1,2,3}||p.bank.layers[0].size()!=4)return 94;
 p.phrasing=0;p.glide=.244;p.pitch(12);
 ofstream out(singer?"liee14.raw":"tiger14.raw",ios::binary);
 auto play=[&](double seconds){
  double power=0;
  for(int j=0;j<int(p.sr*seconds);j++){
   float sample=float(p.sample());
   if(!isfinite(sample))throw runtime_error("invalid sample");
   power+=sample*sample;
   out.write((char*)&sample,4);
  }
  return power;
 };
 for(int n:{60,56,55,60}){
  p.planned=1.705*p.sr/p.spb;
  p.note(n,115);
  if(play(1.40)<1 || play(.25)<.2)return 95;
  p.note(n,0);play(.14);
 }
 p.reset();p.silence();p.note(55,100);
 play(3.0);
 if(play(.4)<1)return 96;
 p.note(55,0);play(.15);
 if(abs(p.last)>.001)return 97;
 out.close();
 out.open(singer?"liee-phrase14.raw":"tiger-phrase14.raw",ios::binary);
 p.reset();p.silence();
 const double unit=60./88./2;
 for(int pass=0;pass<2;pass++){
  p.planned=unit*p.sr/p.spb;p.note(60,115);
  if(play(unit)<1)return 98;
  p.note(60,0);play(unit);
  p.planned=(unit+.02)*p.sr/p.spb;p.note(56,115);play(unit);
  p.planned=5*unit*p.sr/p.spb;p.note(55,115);
  play(.02);p.note(56,0);
  if(play(5*unit-.02)<1)return 99;
  p.note(55,0);
 }
 cout<<"PASS: Modern held vowels, +12 st, syllable, 1705ms and open gate, "<<singer<<endl;
 return 0;
}
static int checkModern(){
 for(int singer:{0,1}){
  Player p;
  ModernJob job;Settings cfg;cfg.modern=1;cfg.singer=singer;
  job.launch(cfg);
  for(int i=0;;i++){
   Bank next;
   int stage=job.poll(next);
   if(stage==2){swap(p.bank,next);break;}
   if(i>3000)return 81;
   Sleep(100);
  }
  if(p.bank.starts!=vector<int>{0,1,2,3} || p.bank.layers[0].size()!=6 || p.bank.pitches.size()!=5)return 82;
  ofstream out(singer?"liee.raw":"tiger.raw",ios::binary);
  for(int n:{60,63,58,60}){
   p.planned=60./88.*p.sr/p.spb;
   p.note(n,115);
   double energy=0;
   for(int j=0;j<int(60./88.*p.sr);j++){
    float y=float(p.sample());
    if(!isfinite(y)||abs(y)>1)return 83;
    out.write((char*)&y,4);energy+=y*y;
   }
   if(energy<1)return 84;
   p.note(n,0);
  }
  p.reset();p.silence();p.legato=true;
  p.note(55,100);
  for(int j=0;j<8000;j++)p.sample();
  p.note(62,100);
  if(p.index!=0 || p.lead.glideLeft==0)return 85;
  p.setPoly(true);p.different=true;
  for(int n:{48,56,60,67}){p.planned=.5;p.note(n,100);}
  if(p.highlights()[0]!=15)return 86;
  for(int j=0;j<12000;j++)if(!isfinite(p.sample()))return 87;
  for(int n:{48,56,60,67})p.note(n,0);
  for(int j=0;j<8000;j++)p.sample();
  if(p.activeCount || p.highlights()[0])return 88;
  if(!checkXY(p))return 105;
  cout<<"PASS: XY, Modern "<<singer<<", four notes, Legato, Poly, releases"<<endl;
 }
 return 0;
}
static int triggerTest(){
 Player p;p.bank.render(Settings{});
 if(p.bank.starts!=vector<int>{0,1,2,3})return 150;
 p.restartNote=36;p.startNote=35;p.stopNote=37;p.prevNote=38;p.nextNote=39;
 double heldHz=440.*exp2((60-69)/12.);
 // An idle Next only cues the phrase; the trigger itself stays silent.
 p.note(39,100,2);
 if(p.lead.index!=-1||p.key!=-1||p.held[39]!=0||p.index!=p.bank.starts[0])return 151;
 p.note(39,0,2);p.note(60,100,2);
 if(p.lead.index!=0||p.key!=60||p.held[60]!=100||p.index!=p.bank.starts[0])return 152;
 for(int i=0;i<1000;i++)p.sample();
 // Transport notes re-articulate the held note, never the trigger pitch.
 p.note(39,100,2);
 if(p.lead.index!=1||p.index!=p.bank.starts[1]||p.key!=60||p.held[60]!=100||p.held[39]!=0)return 153;
 if(abs(p.hz-heldHz)>.01||p.previous.release<0)return 154;
 p.note(39,0,2);
 // Previous moves backward, then wraps from the first word to the last.
 p.note(38,100,2);
 if(p.lead.index!=0||p.index!=p.bank.starts[0]||p.key!=60||p.held[60]!=100)return 155;
 if(abs(p.hz-heldHz)>.01)return 156;
 p.note(38,0,2);p.note(38,100,2);
 if(p.lead.index!=3||p.index!=p.bank.starts[3]||p.key!=60)return 157;
 p.note(38,0,2);p.note(39,100,2);
 if(p.lead.index!=0||p.key!=60)return 158;
 p.note(39,0,2);p.note(39,100,2);
 if(p.lead.index!=1)return 159;
 // Restart re-articulates the current held word (word 1) from its start.
 p.note(36,100,2);
 if(p.lead.index!=1||p.index!=p.bank.starts[1]||p.key!=60||p.held[36]!=0)return 160;
 p.note(36,0,2);
 // Start over restarts the whole phrase at word zero.
 p.note(35,100,2);
 if(p.lead.index!=0||p.index!=p.bank.starts[0]||p.key!=60||p.held[35]!=0)return 206;
 p.note(35,0,2);p.note(60,0,2);
 if(p.key!=-1||p.held[60]!=0||p.lead.release<0)return 161;
 for(int i=0;i<6000;i++)p.sample();
 if(p.lead.index!=-1)return 162;
 // Idle Previous cues the last word without sounding; Next note sings it.
 p.note(38,100,2);
 if(p.lead.index!=-1||p.key!=-1||p.index!=p.bank.starts[3])return 163;
 p.note(60,100,2);
 if(p.lead.index!=3)return 164;
 // Stop cuts and rewinds; its trigger is momentary and old key-ups are ignored.
 p.note(37,100,2);
 if(p.index!=-1||p.key!=-1||p.held[60]!=0||p.held[37]!=0)return 165;
 p.note(37,0,2);p.note(60,0,2);
 for(int i=0;i<2500;i++)p.sample();
 if(p.lead.index!=-1||p.activeCount!=0)return 166;
 p.note(60,100,2);
 if(p.lead.index!=0||p.key!=60)return 167;
 p.note(60,0,2);
 // A trigger on another channel remains a normal sung note.
 p.triggerChannel=2;p.note(39,100,0);
 if(p.lead.index!=1||p.key!=39||p.held[39]!=100||p.index!=p.bank.starts[1])return 168;
 p.note(39,0,0);
 p.reset();p.silence();
 p.note(39,100,1);
 if(p.lead.index!=-1||p.key!=-1||p.held[39]!=0)return 169;
 p.note(60,100,1);
 if(p.lead.index!=0)return 170;
 p.note(60,0,1);
 for(int i=0;i<6000;i++)p.sample();
 // Channel All listens everywhere; Stop wins if two actions share a note.
 p.triggerChannel=0;p.note(60,100,5);
 if(p.lead.index!=1)return 171;
 p.note(38,100,5);
 if(p.lead.index!=0||p.key!=60)return 172;
 p.note(38,0,5);p.note(60,0,5);
 p.restartNote=36;p.stopNote=36;
 p.note(60,100,0);
 if(p.lead.index!=1)return 173;
 p.note(36,100,0);
 if(p.index!=-1||p.key!=-1||p.held[60]!=0||p.held[36]!=0)return 174;
 // Poly: every held voice moves by one word while its key and pitch stay put.
 p.restartNote=36;p.startNote=35;p.stopNote=37;p.prevNote=38;p.nextNote=39;p.triggerChannel=0;
 p.setPoly(true);p.different=true;p.reset();p.silence();
 p.note(60,100,0);p.note(64,100,0);
 if(p.voices[60].lead.index!=0||p.voices[64].lead.index!=1||p.activeCount!=2)return 175;
 for(int i=0;i<1000;i++)p.sample();
 p.note(39,100,0);
 if(p.voices[60].lead.index!=1||p.voices[64].lead.index!=2||p.activeCount!=2)return 176;
 if(p.held[60]!=100||p.held[64]!=100||p.held[39]!=0||p.key!=64)return 177;
 if(abs(p.voices[60].hz-440.*exp2((60-69)/12.))>.01||abs(p.voices[64].hz-440.*exp2((64-69)/12.))>.01)return 178;
 p.note(38,100,0);
 if(p.voices[60].lead.index!=0||p.voices[64].lead.index!=1||p.held[60]!=100||p.held[64]!=100)return 179;
 p.note(36,100,0);
 if(p.voices[60].lead.index!=0||p.voices[64].lead.index!=1)return 207;
 p.note(35,100,0);
 if(p.voices[60].lead.index!=0||p.voices[64].lead.index!=0)return 180;
 p.note(36,0,0);p.note(35,0,0);p.note(39,0,0);p.note(64,0,0);
 if(p.held[60]!=100||p.held[64]!=0)return 181;
 p.note(37,100,0);
 if(p.index!=-1||p.held[60]!=0||p.held[37]!=0)return 182;
 for(int i=0;i<6000;i++)p.sample();
 if(p.activeCount||p.highlights()[0])return 183;
 // In a clip, a held note keeps its original remaining gate after navigation.
 Player q;q.bank.render(Settings{});
 Timeline map;Region region{0,16,8,8,301};
 region.notes={{0,60,1},{1,62,1},{2,64,1},{3,65,1}};region.prepare();map.clips.push_back(region);
 q.restartNote=36;q.startNote=35;q.nextNote=39;q.transport(true);q.locate(map,0,.002);q.match(map,60);q.note(60,100);
 double gate=q.spb/q.sr,left=gate*.75;
 for(int i=0;i<int(q.spb*.25);i++)q.sample();
 q.note(39,100,0);
 if(q.lead.index!=1||q.key!=60||q.held[39]!=0)return 184;
 if(abs(q.segment-left)>.01||abs(q.hz-heldHz)>.01)return 185;
 q.note(39,0,0);q.note(36,100,0);
 if(q.lead.index!=1||abs(q.segment-left)>.01)return 208;
 q.note(36,0,0);q.note(35,100,0);
 if(q.lead.index!=0||abs(q.segment-left)>.01)return 186;
 q.note(35,0,0);q.note(60,0,0);
 if(q.key!=-1||q.lead.release<0)return 187;
 // An idle cue overrides one upcoming clip-mapped word, then the trigger releases.
 Player r;r.bank.render(Settings{});r.nextNote=39;r.transport(true);
 r.note(39,100,0);
 r.locate(map,1,.002);r.match(map,62);r.note(62,100,0);
 if(r.lead.index!=0||r.held[39]!=0)return 188;
 r.note(62,0,0);r.locate(map,2,.002);r.match(map,64);r.note(64,100,0);
 if(r.lead.index!=1)return 189;
 r.note(64,0,0);r.locate(map,8,.002);r.match(map,60);r.note(60,100,0);
 if(r.lead.index!=0)return 190;
 // A trigger arriving in the same audio block acts on the newly started word:
 // "forever" is word 3, so Previous must lead to "you" (word 2), not "love".
 Player s;s.bank.render(Settings{});s.prevNote=38;s.nextNote=39;
 for(int word=0;word<3;word++){
  s.note(60,100,0);
  if(s.lead.index!=word)return 191;
  s.note(60,0,0);
  for(int i=0;i<6000;i++)s.sample();
 }
 s.note(60,100,0);
 if(s.lead.index!=3)return 192;
 s.note(38,100,0);
 if(s.lead.index!=2||s.key!=60||s.held[38]!=0||abs(s.hz-heldHz)>.01)return 193;
 if(s.previous.index!=-1)return 194;
 // The same onset can arrive in adjacent audio blocks; the fresh word must
 // still be dropped instead of fading its opening into the destination word.
 Player s2;s2.bank.render(Settings{});s2.prevNote=38;
 for(int word=0;word<3;word++){
  s2.note(60,100,0);s2.note(60,0,0);
  for(int i=0;i<6000;i++)s2.sample();
 }
 s2.note(60,100,0);
 for(int i=0;i<128;i++)s2.sample();
 if(s2.lead.index!=3||s2.lead.age<=0)return 201;
 s2.note(38,100,0);
 if(s2.lead.index!=2||s2.previous.index!=-1)return 202;
 // Reset when clip ends still wins when its first note is matched slightly
 // early while a Previous/Next override is active.
 Player t;t.bank.render(Settings{});t.nextNote=39;t.autoReset=true;t.transport(true);
 t.locate(map,0,.003);t.match(map,60);t.note(60,100,0);t.note(60,0,0);
 t.locate(map,1,.003);t.match(map,60);t.note(60,100,0);
 t.note(39,100,0);
 if(t.lead.index!=2||!t.manual)return 195;
 t.note(39,0,0);t.note(60,0,0);
 t.locate(map,7.99,.003);t.match(map,60);
 if(t.claimedCycle!=1||t.manual)return 196;
 t.note(60,100,0);
 if(t.lead.index!=0)return 197;
 t.locate(map,8.0,.003);
 if(t.manual||t.lead.index!=0)return 198;
 // Poly: simultaneous chord and trigger drop both unheard heads and navigate
 // each held voice from its newly mapped word.
 Player u;u.bank.render(Settings{});u.prevNote=38;u.setPoly(true);u.different=true;
 u.note(60,100,0);u.note(64,100,0);
 u.note(38,100,0);
 if(u.voices[60].lead.index!=3||u.voices[64].lead.index!=0)return 199;
 if(u.voices[60].previous.index!=-1||u.voices[64].previous.index!=-1)return 200;
 // Trigger notes embedded in a clip must not take a clip-map ordinal:
 // the normal C3 at beat 3 is still word 3 (forever), so Previous is "you".
 Region raw{0,16,8,8,401};
 raw.notes={{0,60,1},{1,62,1},{2,64,1},{3,24,1},{3,25,1},{3,26,1},{3,27,1},{3,28,1},{3,60,1}};
 raw.prepare();uint64_t defaultTriggers=0;for(int n=24;n<=28;n++)defaultTriggers|=uint64_t(1)<<n;
 raw.filter(defaultTriggers,0);
 if(raw.notes.size()!=4)return 203;
 Timeline clipped;clipped.clips.push_back(raw);
 Player w;w.bank.render(Settings{});w.prevNote=24;w.transport(true);
 for(int beat=0;beat<3;beat++){
  w.locate(clipped,beat,.003);w.match(clipped,beat==0?60:beat==1?62:64);
  w.note(beat==0?60:beat==1?62:64,100,0);w.note(beat==0?60:beat==1?62:64,0,0);
 }
 w.locate(clipped,3,.003);w.match(clipped,60);w.note(60,100,0);
 if(w.lead.index!=3)return 204;
 w.note(24,100,0);
 if(w.lead.index!=2||w.key!=60||w.held[24]!=0)return 205;
 // Restart cues the current/last word when silent; Start over cues word zero.
 Player x;x.bank.render(Settings{});x.restartNote=24;x.startNote=25;
 x.note(60,100,0);x.note(60,0,0);
 for(int i=0;i<6000;i++)x.sample();
 x.note(60,100,0);x.note(60,0,0);
 for(int i=0;i<6000;i++)x.sample();
 x.note(24,100,0);
 if(x.lead.index!=-1||x.key!=-1||x.index!=x.bank.starts[1])return 209;
 x.note(24,0,0);x.note(25,100,0);
 if(x.lead.index!=-1||x.key!=-1||x.index!=x.bank.starts[0])return 210;
 x.note(25,0,0);x.note(60,100,0);
 if(x.lead.index!=0)return 211;
 // Global shift transposes every trigger pitch and clamps at the MIDI range.
 Player sh;sh.bank.render(Settings{});sh.restartNote=24;sh.startNote=25;sh.triggerShift=-2;
 if(sh.isTransportNote(24,0)||!sh.isTransportNote(22,0)||!sh.isTransportNote(23,0))return 212;
 sh.note(60,100,0);sh.note(60,0,0);sh.note(60,100,0);
 if(sh.lead.index!=1)return 213;
 sh.note(23,100,0);
 if(sh.lead.index!=0||sh.key!=60||sh.held[23]!=0)return 214;
 sh.note(23,0,0);
 if(sh.isTransportNote(24,0))return 215;
 sh.triggerShift=24;sh.startNote=100;sh.restartNote=120;
 if(!sh.isTransportNote(124,0)||!sh.isTransportNote(127,0)||sh.isTransportNote(126,0))return 216;
 cout<<"PASS: Start over, Restart current word, global shift, transport, clip gate, channel filter and Poly"<<endl;
 return 0;
}
int main(int argc,char** argv){
 if(argc==3 && string(argv[1])=="--priority")return priorityTest(atoi(argv[2]));
 if(int result=mpeTest())return result;
 if(argc==3 && string(argv[1])=="--phrase")return phraseTest(atoi(argv[2]));
 if(argc==3 && string(argv[1])=="--high")return highTest(atoi(argv[2]));
 if(argc==3 && string(argv[1])=="--vowels")return vowelTest(atoi(argv[2]));
 if(argc==3 && string(argv[1])=="--speed")return speedTest(atoi(argv[2]));
 if(argc==2 && string(argv[1])=="--modern")return checkModern();
 if(int result=triggerTest())return result;
 Player xy;xy.bank.render(Settings{});
 if(!checkXY(xy))return 106;
 cout<<"PASS: XY drag, independent axes, held note and poly highlights"<<endl;
 Player p;p.phrasing=0;
 for(int i=0;i<20;i++){
  Settings s;s.voice=i;s.lang=i%2;s.text=s.lang?"hola mundo":"hello world";s.effort=i%3;s.style=(i/3)%3;
  Player q;q.bank.render(s);
  if(q.bank.layers[0].empty())return 1;
  for(double sr:{44100.,48000.}){
   q.sr=sr;
   for(int note:{36,48,55,60,67,72,84}){
    q.note(note,127);
    double peak=0;
    for(int n=0;n<sr*.45;n++){
     if(n==int(sr*.30))q.note(note,0);
     double v=q.sample();if(!isfinite(v)||abs(v)>1)return 9;
     peak=max(peak,abs(v));
    }
    if(abs(q.last)>.002 || peak<.0001){cerr<<i<<" "<<note<<" "<<q.last<<" "<<peak;return 10;}
   }
  }
 }
 p.bank.render(Settings{});if(p.bank.layers[0].size()!=6)return 2;
 ofstream wav("preview.raw",ios::binary);
 auto play=[&](int n){for(int i=0;i<n;i++){float y=p.sample();wav.write((char*)&y,4);}};
 for(int key:{60,64,67,69,67,64}){p.note(key,110);play(20000);p.note(key,0);play(4000);}
 if(p.index!=5)return 3;

 Timeline t;
 t.clips={{8,16,11,4,91},{16,20,20,0,92}};
 p.reset();p.transport(true);
 auto gate=[&](double beat,int want){
  p.locate(t,beat,.002);
  p.note(60,100);if(p.index!=want){cerr<<beat<<" "<<p.index;exit(4);}
  play(4000);p.note(60,0);play(5500);
 };
 gate(8,0);gate(9,1);gate(10.5,2);gate(10.999,0);gate(11.25,1);
 gate(15,0);gate(15.5,1);gate(16,0);gate(17,1);gate(20,0);
 gate(8,0);gate(9,1);gate(8,0);
 p.autoReset=false;gate(11,1);gate(16,2);gate(8,3);
 p.transport(false);p.transport(true);gate(8,4);
 p.autoReset=true;t.inSession=true;t.session={8,1e9,12,4,93};
 gate(9,0);gate(11,1);gate(12,0);gate(13,1);gate(16,0);
 p.note(67,100);play(50000);if(p.index!=1)return 5;
 p.note(65,90);p.note(65,0);if(p.key!=67||p.index!=2)return 6;
 Player test;test.phrasing=1;
 test.sr=44100;test.spb=test.sr*60/88;test.transport(true);
 test.bank.render({"The rhythm is all I need",0,0,0,2});
 Timeline track;track.clips={{0,16,4,4,1,{1,1,.5,.5,.5}}};
 ofstream sound("rhythm.raw",ios::binary);
 double pos=0;
 int notes[]={60,63,56,58,60};
 for(int j=0;j<5;j++){
  if(j==3){for(int i=0;i<int(test.spb*.5);i++){float y=test.sample();sound.write((char*)&y,4);}pos+=.5;}
  test.locate(track,pos,.001);test.note(notes[j],110);
  cout<<test.index<<".."<<test.until-1<<" ";
  double len=track.clips[0].gates[j];
  for(int i=0;i<int(test.spb*len);i++){float y=test.sample();sound.write((char*)&y,4);}
  test.note(notes[j],0);pos+=len;
 }
 for(int i=0;i<6000;i++){float y=test.sample();sound.write((char*)&y,4);}
 if(test.index!=6)return 7;
 test.pitch(12);test.note(69,100);if(abs(test.hz-880)>.01)return 8;
 test.pitch(-12);if(abs(test.hz-220)>.01)return 13;
 Player love;love.sr=44100;love.transport(true);
 love.bank.render(Settings{});Timeline song;song.clips={{0,16,4,4,7,{1,1,1,1}}};
 if(love.bank.starts.size()!=4)return 20;
 for(int bpm:{88,120,150}){
  love.reset();love.spb=love.sr*60/bpm;
  ofstream preview("love"+to_string(bpm)+".raw",ios::binary);
  for(int j=0;j<16;j++){
   love.locate(song,j,.001);love.note(60,110);
   if(!love.lead.word||love.lead.index!=j%4)return 21;
   for(int i=0;i<int(love.spb);i++){
    float y=love.sample();if(!isfinite(y))return 22;preview.write((char*)&y,4);
   }
   if(j%4==3 && love.lead.pos<love.bank.whole[5][3].pcm.size()*.94)return 23;
   love.note(60,0);
  }
  for(int i=0;i<5000;i++){float y=love.sample();preview.write((char*)&y,4);}
 }
 love.reset();love.transport(false);love.spb=love.sr*60./88;
 for(int word=0;word<4;word++){
  love.note(60,100);if(!love.lead.word||love.lead.index!=word)return 24;
  for(int i=0;i<int(love.spb);i++)love.sample();
  love.note(60,0);
 }
 love.reset();love.phrasing=1;love.transport(true);
 for(int word=0;word<4;word++){
  love.locate(song,word,.001);love.note(60,100);
  if(!love.lead.word||love.lead.index!=word)return 25;
  love.note(60,0);
 }
 // Test mixed lengths, playback from a later note, offsets and different
 // durations on the same beat. Use the same lookup as the Max external.
 Region clip{64,80,68,4,90};clip.origin=64;
 clip.notes={{0,60,.5},{.5,60,1.5},{2,60,1.25},{3.25,60,.75}};
 clip.prepare();Timeline map;map.clips.push_back(clip);
 Player notesTest;notesTest.sr=44100;notesTest.tempo(88);notesTest.transport(true);
 notesTest.bank.render(Settings{});
 ofstream mix("mixed.raw",ios::binary);
 for(int loop=0;loop<2;loop++)for(auto g:clip.notes){
  notesTest.locate(map,64+4*loop+g.at,.002);notesTest.match(map,g.pitch);
  notesTest.note(g.pitch,110);
  if(abs(notesTest.segment-g.length*60/88)>.0001)return 26;
  for(int i=0;i<int(notesTest.spb*g.length);i++){
   float y=notesTest.sample();mix.write((char*)&y,4);
  }
  if(notesTest.lead.index>=0 && notesTest.lead.pos<notesTest.bank.whole[5][notesTest.lead.index].pcm.size()*.98)return 27;
  notesTest.note(g.pitch,0);
 }
 notesTest.tempo(120);notesTest.locate(map,74.001,.002);notesTest.match(map,60);
 notesTest.note(60,110);if(abs(notesTest.segment-.625)>.0001)return 28;
 int idx=-1;Region many{0,500,500,0,1};
 for(int i=0;i<200;i++){many.notes.push_back({double(i),60,.25});many.notes.push_back({double(i),62,.75});}
 many.prepare();if(many.duration(199,62,.02,idx)!=.75||idx!=399)return 29;
 if(many.duration(199,60,.02,idx)!=.25||idx!=398)return 30;
 for(double sec:{.1,.125,.17,.245,.35,.45,.6,.75,1.,1.5}){
  Player fast;fast.bank.render({"forever",0,0,0,2});
  fast.transport(true);fast.planned=sec*fast.sr/fast.spb;fast.note(60,108);
  for(int j=0;j<int(sec*fast.sr);j++)fast.sample();
  if(fast.lead.pos<fast.bank.whole[5][0].pcm.size()*.98)return 31;
 }
 // The first note may arrive one DSP vector before the host announces the wrap.
 Player repeat;repeat.sr=44100;repeat.tempo(88);repeat.transport(true);
 repeat.bank.render({"I love you forever",17,0,0,2});
 Region four{64,80,68,4,91};four.origin=64;
 int melody[]={60,63,56,65};
 for(int i=0;i<4;i++)four.notes.push_back({double(i),melody[i],1});
 four.prepare();Timeline pattern;pattern.clips.push_back(four);
 ofstream loopAudio("milktoast.raw",ios::binary);
 bool drift=false;
 for(int i=0;i<16;i++){
  double beat=64+i;
  int key=melody[i%4];
  repeat.locate(pattern,beat-(i>0&&i%4==0?.009:0),.002);
  repeat.match(pattern,key);repeat.note(key,110);
  cout<<repeat.lead.index<<" ";drift|=repeat.lead.index!=i%4;
  for(int j=0;j<int(repeat.spb);j++){
   if(j==128)repeat.locate(pattern,beat+.001,.002);
   float y=repeat.sample();loopAudio.write((char*)&y,4);
  }
  repeat.note(key,0);
 }
 cout<<endl;
 if(drift)return 32;
 // MIDI before/after the clock, repeated transport jumps, and starts mid-loop.
 for(int mode=0;mode<3;mode++){
  repeat.reset();repeat.phrasing=mode;
  for(int j=0;j<256;j++){
   int slot=(j*7+j/9)%4;
   double time=64+4*((j/4)%4)+slot;
   double delta=((j%9)-4)*.005;
   repeat.locate(pattern,time+delta,.003);
   repeat.match(pattern,melody[slot]);
   repeat.note(melody[slot],100);
   if(repeat.index!=slot||repeat.ordinal!=-1||repeat.segment>1)return 33;
   repeat.locate(pattern,time+.023,.003);
   repeat.note(melody[slot],0);
  }
 }
 repeat.reset();repeat.phrasing=2;repeat.autoReset=false;
 for(int i=0;i<12;i++){
  int slot=(i+2)%4;
  repeat.locate(pattern,64+slot,.003);repeat.match(pattern,melody[slot]);
  repeat.note(melody[slot],100);
  if(repeat.lead.index!=i%4)return 34;
  repeat.note(melody[slot],0);
 }
 Region pickup=four;pickup.marker=1;pickup.origin=63;pickup.first=67;
 int order=-1;
 if(pickup.duration(64,63,.02,order)!=1||order!=0)return 35;
 if(pickup.duration(66.99,60,.02,order)!=1||order!=0)return 36;
 if(pickup.duration(68,63,.02,order)!=1||order!=1)return 37;
 cout<<"PASS: 768 jittered attacks, seeks, pickups and Reset Off"<<endl;

 // Mono: only overlapping MIDI gates slide. The pitch path is linear in semitones.
 Player chord;chord.bank.render(Settings{});chord.tempo(100);chord.transport(true);
 if(chord.poly)return 40;
 auto render=[&](int n,ofstream &file){
  for(int j=0;j<n;j++){
   float y=chord.sample();if(!isfinite(y)||abs(y)>1)exit(41);
   file.write((char*)&y,4);
  }
 };
 ofstream glideDemo("glide.raw",ios::binary);
 chord.glide=.16;
 chord.note(60,102);render(18000,glideDemo);
 chord.note(72,102);
 if(chord.lead.glideLeft!=7680||abs(chord.lead.hz-261.6256)>.02)return 42;
 render(3840,glideDemo);if(abs(chord.lead.hz-369.994)>.05)return 43;
 chord.note(60,0);render(3840,glideDemo);
 if(chord.lead.glideLeft||abs(chord.lead.hz-523.251)>.04)return 44;
 render(14000,glideDemo);chord.note(72,0);chord.note(67,100);
 if(chord.lead.glideLeft)return 45;
 render(19000,glideDemo);chord.note(64,100);chord.note(67,0);
 render(32000,glideDemo);chord.note(64,0);render(6000,glideDemo);
 Region trio{0,32,4,4,123};trio.origin=0;
 for(int k=0;k<4;k++)for(int n:{60,64,67})trio.notes.push_back({double(k),n,1});
 trio.prepare();Timeline chords;chords.clips.push_back(trio);
 for(bool different:{false,true}){
  chord.setPoly(true);chord.reset();chord.different=different;
  ofstream file(different?"different.raw":"same.raw",ios::binary);
  for(int j=0;j<8;j++){
   chord.locate(chords,j-.001,.003);
   for(int n:{67,64,60}){
    chord.match(chords,n);chord.note(n,108);
    int rank=n==60?0:n==64?1:2;
    if(chord.voices[n].lead.index!=(different?(j*3+rank)%4:j%4))return 46;
   }
   if(chord.activeCount!=3)return 47;
   render(26400,file);chord.note(64,0);
   if(chord.voices[60].lead.release>=0||chord.voices[67].lead.release>=0)return 48;
   render(2400,file);chord.note(60,0);chord.note(67,0);
  }
  render(6600,file);if(chord.activeCount)return 49;
 }
 chord.transport(false);chord.autoReset=false;chord.reset();chord.different=false;
 for(int i=0;i<4;i++){
  for(int n:{60,64,67}){chord.note(n,105);if(chord.voices[n].lead.index!=i)return 50;}
  for(int j=0;j<1000;j++)chord.sample();
  for(int n:{60,64,67})chord.note(n,0);
 }
 chord.setPoly(false);if(chord.activeCount||chord.key>=0)return 51;
 // Touching notes may be delivered in reverse event order within a vector.
 Region legato{0,8,4,4,101};legato.notes={{0,60,1},{1,64,1.25},{2,67,1}};legato.prepare();
 Timeline legatoClip;legatoClip.clips.push_back(legato);
 chord.transport(true);
 for(int i=0;i<3;i++){
  int n=legato.notes[i].pitch;
  chord.locate(legatoClip,i,.001);chord.match(legatoClip,n);chord.note(n,100);
  if((chord.lead.glideLeft>0)!=(i==2))return 52;
  if(i)chord.note(legato.notes[i-1].pitch,0);
  for(int j=0;j<int(chord.spb);j++)chord.sample();
 }
 chord.note(67,0);
 // Mono Legato: preserve cursor, attack and lyric position across the whole run.
 Player tie;tie.bank.render(Settings{});tie.tempo(100);tie.transport(true);
 if(tie.legato)return 53;
 tie.legato=true;tie.glide=.12;
 Region phrase{0,16,8,8,204};
 phrase.notes={{0,60,1.15},{1,64,1.12},{2,67,1},{3,65,1},{4,64,1.1},{5,62,.85},{6,60,2}};
 phrase.prepare();
 if(phrase.firstRun.lengths.size()!=4 || phrase.firstRun.lengths[0]!=3)return 54;
 Timeline slur;slur.clips.push_back(phrase);
 ofstream demo("legato.raw",ios::binary);
 auto tick=[&](int count){
  for(int j=0;j<count;j++){
   float y=tie.sample();if(!isfinite(y))exit(55);
   demo.write((char*)&y,4);
  }
 };
 int want[]={0,0,0,1,2,2,3};
 for(int pass=0;pass<2;pass++){
  tie.autoReset=pass==0;
  for(int j=0;j<7;j++){
   auto &g=phrase.notes[j];
   tie.locate(slur,pass*8+g.at,.002);tie.match(slur,g.pitch);
   double age=tie.age,cursor=tie.lead.pos;
   tie.note(g.pitch,112);
   if(tie.lead.index!=want[j])return 56;
   if(j==1||j==2||j==5){
    if(tie.age!=age || tie.lead.pos!=cursor || !tie.lead.glideLeft)return 57;
   }else if(tie.age!=0||tie.lead.glideLeft)return 58;
   if(j==0&&abs(tie.segment-1.8)>.0001)return 59;
   int n=int(tie.spb*(j==6?2.:1.));
   if(j==1||j==2||j==5){
    int gap=int(tie.spb*(phrase.notes[j-1].length-1));
    tick(gap);tie.note(phrase.notes[j-1].pitch,0);n-=gap;
   }
   if(j==5){int rest=int(tie.spb*.15);tick(n-rest);tie.note(g.pitch,0);tick(rest);}
   else{tick(n);if(j==2||j==3||j==6)tie.note(g.pitch,0);}
  }
 }
 Region nested{0,4,4,4,205};nested.notes={{0,60,3},{1,64,.25},{2,67,.25},{3,65,1}};nested.prepare();
 if(nested.firstRun.group!=vector<int>({0,0,0,1}))return 60;
 tie.transport(false);tie.reset();tie.glide=0;tie.note(60,100);
 for(int j=0;j<5000;j++)tie.sample();
 tie.note(67,100);
 if(tie.index!=0||tie.age<.1||tie.lead.glideLeft||abs(tie.lead.hz-392)>.1)return 61;
 tie.note(67,0);if(tie.key!=60||tie.index!=0)return 62;
 tie.note(60,0);tie.note(64,100);if(tie.index!=1)return 63;
 tie.setPoly(true);tie.different=true;tie.note(60,100);tie.note(64,100);
 if(tie.activeCount!=2||tie.voices[60].lead.index==tie.voices[64].lead.index)return 64;
 // The UI follows word positions, including repeated spellings and held unisons.
 Player light;light.bank.render({"go go forever",0,0,0,2});
 auto lit=[&](uint64_t want){if(light.highlights()!=Player::Highlights{want,0})exit(70);};
 lit(0);light.note(60,95);lit(1);light.note(60,0);lit(0);
 light.note(62,95);lit(2);light.legato=true;light.note(65,100);lit(2);
 light.note(62,0);lit(2);light.note(65,0);lit(0);
 light.setPoly(true);light.note(60,100);light.note(64,100);lit(1);
 light.note(60,0);lit(1);light.note(64,0);lit(0);
 light.reset();light.different=true;light.note(60,100);light.note(64,100);light.note(67,100);
 lit(7);light.note(64,0);lit(5);light.note(60,0);lit(4);light.reset();lit(0);
 light.setPoly(false);light.legato=false;light.phrasing=0;
 for(int k=0;k<5;k++){light.note(60,100);lit(k<2?1<<k:4);light.note(60,0);lit(0);}
 light.reset();light.bank.starts.clear();for(int i=0;i<128;i++)light.bank.starts.push_back(i);
 light.key=60;light.index=127;if(light.highlights()[1]!=(uint64_t(1)<<63))return 71;
 cout<<"PASS: word highlights, repeated words, Legato, Same/Different, syllables and note-offs"<<endl;
 Player automation;
 automation.bank.render(Settings{});automation.note(69,100);
 for(double st:{-24.,-12.5,-.5,0.,.5,12.5,24.}){
  automation.pitch(st);
  if(abs(automation.hz-440.*exp2(st/12.))>.00001)return 72;
 }
 automation.setPoly(true);automation.note(60,100);automation.note(69,100);
 automation.pitch(-.25);
 for(int n:{60,69})if(abs(automation.voices[n].hz-440.*exp2((n-69.25)/12.))>1.e-5)return 73;
 cout<<"PASS: continuous pitch including fractional semitones (Mono/Poly)"<<endl;
 cout<<"PASS: sustained word, pitch only, three-note ties, nested notes, release, zero glide, Poly isolation"<<endl;
 cout<<"PASS: legato glide, detached gates, shared/split chords, releases, reset, manual MIDI"<<endl;
 cout<<"PASS: variable durations, seek, tempo, chords, 400 notes"<<endl;
 cout<<"PASS: 4 words on 4 notes, Word, Fit, manual MIDI, 88/120/150 BPM"<<endl;
 cout<<"PASS: voices, notes, arrangement, offsets, session, wraps, reset off"<<endl;
}
