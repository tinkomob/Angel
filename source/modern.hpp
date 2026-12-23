#pragma once
#include "voice.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#define NOMINMAX
#include <windows.h>

namespace angel {
namespace fs=std::filesystem;
// Estimate the fundamental over several periods. On whistle-like vowels
// bring out the existing harmonics and air without boosting consonants.
// Two opposite passes avoid phase shift and compensate filter latency.
inline void balanceVowel(std::vector<float>& pcm,int start,int end,int hz){
 if(hz<380 || end-start<2000)return;
 const double angle=6.283185307179586*hz/44100.;
 const double co=cos(angle),si=sin(angle);
 const double alpha=hz/(44100.*3.);
 double x=0,y=0;
 std::vector<float> fundamental(end-start);
 for(int i=start;i<end;i++){
  double u=x*co-y*si;
  y=(y*co+x*si)*(1-alpha);
  x=u*(1-alpha)+pcm[i]*alpha;
  fundamental[i-start]=float(2*x);
 }
 x=y=0;
 double signal=1.e-8,other=0;
 for(int i=end-1;i>=start;i--){
  double u=x*co-y*si;
  y=(y*co+x*si)*(1-alpha);
  x=u*(1-alpha)+fundamental[i-start]*alpha;
  fundamental[i-start]=float(x);
  if(i-start>600 && end-i>600){
   signal+=pcm[i]*pcm[i];
   other+=(pcm[i]-x)*(pcm[i]-x);
  }
 }
 double mix=.73*ramp((hz-380.)/170.)*ramp((.36-other/signal)/.29);
 if(mix<=0)return;
 for(int i=start;i<end;i++){
  double edge=ramp(std::min(i-start,end-1-i)/1050.);
  double v=pcm[i]+edge*mix*(.92*pcm[i]-fundamental[i-start]);
  pcm[i]=float(std::clamp(v,-.99,.99));
 }
}

inline void readModern(const fs::path& path,Bank& bank){
 std::ifstream in(path,std::ios::binary);
 in.exceptions(std::ios::failbit|std::ios::badbit);
 auto number=[&](int low,int high){
  int value;in.read(reinterpret_cast<char*>(&value),4);
  if(value<low || value>high)throw std::runtime_error("Bad Modern bank");
  return value;
 };
 int format=number(0,0x7fffffff);
 if(format==0x314b4154){
  int words=number(1,128),total=0;
  for(int j=0;j<words;j++){
   int midi=number(0,127),ms=number(50,6000),n=number(512,44100*7);
   if((total+=n)>44100*40)throw std::runtime_error("Take too long");
   Clip c;c.root=440*exp2((midi-69)/12.);c.rate=44100;c.gateMs=ms;
   c.pcm.resize(n);
   in.read(reinterpret_cast<char*>(c.pcm.data()),n*4);
   for(float f:c.pcm)if(!std::isfinite(f)||std::abs(f)>1.01)
    throw std::runtime_error("Invalid take samples");
   for(int i=0;i<110;i++){
    c.pcm[i]*=float(ramp(i/110.));c.pcm[n-1-i]*=float(ramp(i/110.));
   }
   bank.whole[10].push_back(move(c));
  }
  return;
 }
 if(format!=0x31534441)throw std::runtime_error("Unknown Modern bank");
 int words=number(1,128),layers=number(1,11);
 size_t total=0;
 for(int l=0;l<layers;l++){
  int hz=number(80,1000);
  bank.pitches.push_back(hz);
  for(int w=0;w<words;w++){
   int idx=number(0,127),parts=number(1,128),samples=number(512,44100*60);
   if((total+=samples)>44100*600 || bank.layers[l].size()+parts>128)
    throw std::runtime_error("Modern bank too large");
   if(!l){
    bank.starts.push_back(int(bank.layers[l].size()));
    bank.sourceTokens.push_back(idx);
   }else if(bank.starts[w]!=int(bank.layers[l].size()) || idx!=bank.sourceTokens[w])
    throw std::runtime_error("Inconsistent Modern bank");
   struct Segment {int a,b,v,end;};
   std::vector<Segment> ranges;
   for(int j=0;j<parts;j++){
    int a=number(0,samples),b=number(a+128,samples);
    int v=number(a,b-1),end=number(v+1,b);
    ranges.push_back({a,b,v,end});
   }
   std::vector<float> pcm(samples);
   in.read(reinterpret_cast<char*>(pcm.data()),samples*4);
   for(float f:pcm)if(!std::isfinite(f)||std::abs(f)>1.01)
    throw std::runtime_error("Invalid samples");
   for(auto r:ranges)balanceVowel(pcm,r.v,r.end,hz);
   auto make=[&](int a,int b,int left,int right){
    Clip c;c.wordStart=a==0;c.rate=44100;
    // The soft singer sometimes produces 100 ms of air on each side.
    // Keep a small breath but align the audible note with the MIDI attack.
    if(parts==1 && right-left==76*512){
     constexpr int block=441;
     auto power=[&](int at){
      double sum=0;
      for(int j=0;j<block;j++)sum+=pcm[at+j]*pcm[at+j];
      return sum;
     };
     double peak=0;
     for(int j=a;j+block<=b;j+=block)peak=std::max(peak,power(j));
     int lo=a,hi=b;
     while(lo+block<left+8800 && power(lo)<peak*.035)lo+=block;
     while(hi-block>right-8800 && power(hi-block)<peak*.035)hi-=block;
     a=std::max(a,lo-2*block);b=std::min(b,hi+3*block);
     left=std::max(left,a);right=std::min(right,b);
    }
    c.pcm.assign(pcm.begin()+a,pcm.begin()+b);
    for(int j=0;j<192 && j<(b-a)/2;j++){
     float gain=float(ramp(j/192.));
     c.pcm[j]*=gain;c.pcm[b-a-1-j]*=gain;
    }
    // DiffSinger was conditioned on a known, constant F0. Keep that exact
    // period for phase alignment, and exclude the vowel transitions.
    c.root=hz;
    int margin=std::min(1800,(right-left)/5);
    c.vowelStart=left-a+margin;
    c.vowelEnd=right-a-margin;
    c.tail=c.vowelEnd;
    // Find a strong pitch pulse once at load time. All subsequent grains
    // are aligned by the exact vocoder period, even at fractional pitches.
    int mid=(c.vowelStart+c.vowelEnd)/2;
    int radius=std::min(int(c.rate/hz),(c.vowelEnd-c.vowelStart)/2);
    int peakAt=mid;
    for(int j=mid-radius;j<mid+radius;j++)
     if(std::abs(c.pcm[j])>std::abs(c.pcm[peakAt]))peakAt=j;
    c.pulse=peakAt;
    return c;
   };
   for(auto r:ranges)bank.layers[l].push_back(make(r.a,r.b,r.v,r.end));
   auto last=ranges.back();
   bank.whole[l].push_back(make(0,samples,last.v,last.end));
  }
  if(bank.layers[l].size()!=bank.layers[0].size())throw std::runtime_error("Missing syllables");
 }
}

// Allow repeated loops, but never flatten a chord or overlapping gates
// into an unrelated monophonic performance.
inline std::string clipScore(const Region* r,double bpm){
 if(!r||bpm<=0)return {};
 std::string result;
 int base=r->offset(0),msTotal=0;
 double limit=(r->period>0?std::min(r->first,r->end):r->end)-r->origin;
 for(int i=base;i<int(r->notes.size())&&i-base<32;i++){
  const auto& n=r->notes[i];
  if(n.at>=limit-1e-6)break;
  if(i>base && r->notes[i-1].at+r->notes[i-1].length>n.at+.001)return {};
  int ms=int(round(std::min(n.length,limit-n.at)*60000./bpm));
  if(ms<80||ms>6000||msTotal+ms>20000)break;
  msTotal+=ms;
  result+=" "+std::to_string(n.pitch)+" "+std::to_string(ms);
 }
 return result;
}

// All process and file work runs on the low-priority queue. Never wait for
// inference from a Live callback. Keep one warm worker per Modern device.
struct ModernJob {
 HANDLE child=nullptr,tree=nullptr;
 fs::path home,request,result,preview,take;
 unsigned revision=0,retries=0;
 bool previewSent=false,finished=false;
 std::string input,score,priority;
 bool takeSent=false,takeSkipped=false;
 bool active()const{return child && WaitForSingleObject(child,0)==WAIT_TIMEOUT;}
 void clearFiles(){
  std::error_code ec;
  for(auto &path:{request,result,preview,take})if(!path.empty())fs::remove(path,ec);
 }
 ~ModernJob(){cancel();}
 void cancel(){
  if(tree){CloseHandle(tree);tree=nullptr;}
  if(child){
   if(WaitForSingleObject(child,0)==WAIT_TIMEOUT)TerminateProcess(child,1);
   CloseHandle(child);child=nullptr;
  }
  clearFiles();request.clear();result.clear();preview.clear();input.clear();
 }
 static std::string payload(const Settings& s){
  return std::to_string(s.singer)+" "+std::to_string(s.lang)+" "+std::to_string(s.expression)+"\n"+s.text;
 }
 void launch(const Settings& s,const std::string& notes={}){
  if(active()){submit(s,notes,true);return;}
  cancel();
  const auto local=_wgetenv(L"LOCALAPPDATA");
  if(!local)throw std::runtime_error("No LocalAppData");
  home=fs::path(local)/L"Angel"/L"Modern";
  auto exe=home/L"runtime"/L"Scripts"/L"python.exe";
  auto script=home/L"modern18.py";
  if(!fs::exists(exe)||!fs::exists(script))throw std::runtime_error("Install Modern");
  static std::atomic<unsigned> serial{0};
  auto id=L"job-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(++serial);
  request=home/(id+L".req");
  submit(s,notes,true);
  auto cmd=L"\""+exe.wstring()+L"\" -I \""+script.wstring()+L"\" \""+request.wstring()+L"\"";
  STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
  // Windows venv launchers spawn a second Python process. Enclose both
  // in one kill-on-close job before the launcher gets a chance to run.
  tree=CreateJobObjectW(nullptr,nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if(!tree||!SetInformationJobObject(tree,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
   throw std::runtime_error("Worker group failed");
  if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED|CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS,
      nullptr,home.c_str(),&si,&pi))throw std::runtime_error("Python launch failed");
  child=pi.hProcess;
  if(!AssignProcessToJobObject(tree,child)||ResumeThread(pi.hThread)==DWORD(-1)){
   CloseHandle(pi.hThread);cancel();throw std::runtime_error("Worker start failed");
  }
  CloseHandle(pi.hThread);
 }
 void submit(const Settings& s,const std::string& notes={},bool combined=false){
  clearFiles();
  input=payload(s);score=combined?"":notes;priority=combined?notes:"";takeSent=takeSkipped=false;retries=0;previewSent=false;finished=false;
  auto suffix=L"."+std::to_wstring(++revision);
  result=request;result.replace_extension(suffix+L".done");
  take=request;take.replace_extension(suffix+L".take");
  preview=request;preview.replace_extension(suffix+L".preview");
  auto tmp=request;tmp.replace_extension(L".writing");
  std::ofstream out(tmp,std::ios::binary);
  auto message=input;
  if(!notes.empty()){message.insert(message.find('\n'),notes);message.insert(0,combined?"!":"@");}
  out<<revision<<"\n"<<message;out.close();
  if(!out)throw std::runtime_error("Request write failed");
  fs::rename(tmp,request);
 }
 // 0 pending, 1 playable center pitch, 2 complete, 3 skipped, 4 early take.
 int poll(Bank& b){
  if(!active())throw std::runtime_error("Worker exited");
  bool done=fs::exists(result);
  bool early=!priority.empty() && !takeSent && fs::exists(take);
  if(early && !previewSent)done=false;
  early=early && previewSent;
  if(!early && !done && (previewSent||!fs::exists(preview)))return 0;
  std::string key;
  std::ifstream f(early?take:(done?result:preview));
  if(!(f>>key) && retries++<10)return 0;
  f.close();
  if(early && key=="skip"){takeSent=takeSkipped=true;return 0;}
  if(key=="skip" && !score.empty()){clearFiles();finished=true;return 3;}
  if(key.size()!=64||key.find_first_not_of("0123456789abcdef")!=std::string::npos)
   throw std::runtime_error("See render-error.log");
  try{readModern(home/L"cache"/(key+".ads"),b);}
  catch(const std::ios_base::failure&){
   // A just-published file can briefly be locked on Windows.
   if(retries++<10){b=Bank{};return 0;}
   throw;
  }
  retries=0;
  if(early){takeSent=true;return 4;}
  if(done){clearFiles();finished=true;if(takeSent)score=priority;return 2;}
  previewSent=true;return 1;
 }
};
}
