#include "voice.hpp"
#include <iostream>
#include <fstream>
using namespace angel;
int main(){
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
