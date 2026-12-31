// Windows frontend for Genesis Plus GX. See LICENSE.txt.
#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <xinput.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <deque>
#include <array>
#include <map>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <chrono>
#include <cstdarg>
#include <libretro.h>
#include "media.h"
namespace fs=std::filesystem;
using namespace std;
using Bytes=vector<unsigned char>;
using Clock=chrono::steady_clock;
static fs::path root,local,ini;
static string sysDir,saveDir;
static wstring wide(const string& s){
 if(s.empty())return {};
 int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),0,0);
 wstring w(n,0);MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n);return w;
}
static string utf(const wstring& w){
 if(w.empty())return {};
 int n=WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),0,0,0,0);
 string s(n,0);WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),s.data(),n,0,0);return s;
}
static wstring pref(wstring group,wstring k,wstring v=L""){
 wchar_t x[4096]={};GetPrivateProfileStringW(group.c_str(),k.c_str(),v.c_str(),x,4096,ini.c_str());return x;
}
static int num(wstring group,wstring k,int v){return GetPrivateProfileIntW(group.c_str(),k.c_str(),v,ini.c_str());}
static void setp(wstring group,wstring k,wstring v){WritePrivateProfileStringW(group.c_str(),k.c_str(),v.c_str(),ini.c_str());}
static bool writeAtomic(const fs::path& name,const void* ptr,size_t n){
 fs::path t=name.wstring()+L".new";
 ofstream out(t,ios::binary|ios::trunc);
 if(!out.write((const char*)ptr,n))return false;
 out.close();return out && MoveFileExW(t.c_str(),name.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
static Bytes readBytes(const fs::path& name,size_t maxLen){
 ifstream f(name,ios::binary|ios::ate);if(!f||f.tellg()<0||size_t(f.tellg())>maxLen)return {};
 Bytes a((size_t)f.tellg());f.seekg(0);if(!f.read((char*)a.data(),a.size()))return {};return a;
}
static wstring lastError;
static FILE* qaLog=nullptr;
static void logMsg(const char *fmt,...){
 if(!qaLog)return;
 va_list ap;va_start(ap,fmt);vfprintf(qaLog,fmt,ap);va_end(ap);fflush(qaLog);
}
struct Audio {
 HWAVEOUT dev=nullptr;
 struct Block {WAVEHDR h{}; int16_t pcm[4096]{};};
 Block slots[8];unsigned index=0;
 void stop(){
  if(!dev)return;
  waveOutReset(dev);
  for(auto &b:slots)if(b.h.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(dev,&b.h,sizeof b.h);
  waveOutClose(dev);dev=nullptr;
 }
 bool start(int rate){
  stop();WAVEFORMATEX fmt={WAVE_FORMAT_PCM,2,DWORD(rate),DWORD(rate*4),4,16,0};
  if(waveOutOpen(&dev,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){dev=nullptr;return false;}
  return true;
 }
 void send(const int16_t*p,size_t n){
  while(dev&&n){
   auto &b=slots[index%8];
   if(b.h.dwFlags&WHDR_INQUEUE)return;
   if(b.h.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(dev,&b.h,sizeof b.h);
   size_t k=min(n,size_t(2048));memcpy(b.pcm,p,k*4);
   b.h={};b.h.lpData=(LPSTR)b.pcm;b.h.dwBufferLength=DWORD(k*4);
   if(waveOutPrepareHeader(dev,&b.h,sizeof b.h)==0)waveOutWrite(dev,&b.h,sizeof b.h);
   index++;p+=k*2;n-=k;
  }
 }
} audio;
#define FUNCTIONS(F) F(set_environment) F(set_audio_sample) F(set_audio_sample_batch) F(set_video_refresh) F(set_input_poll) F(set_input_state) F(init) F(api_version) F(get_system_info) F(deinit) F(get_system_av_info) F(set_controller_port_device) F(reset) F(run) F(serialize_size) F(serialize) F(unserialize) F(load_game) F(unload_game) F(get_memory_data) F(get_memory_size)
struct Engine {
 HMODULE dll=nullptr;
 #define DECL(n) decltype(&retro_##n) n=nullptr;
 FUNCTIONS(DECL)
 #undef DECL
 bool connect(){
  dll=LoadLibraryExW((root/L"genesis_plus_gx_libretro.dll").c_str(),NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
  if(!dll)return false;
  #define RESOLVE(n) if(!(n=reinterpret_cast<decltype(n)>(GetProcAddress(dll,"retro_" #n))))return false;
  FUNCTIONS(RESOLVE)
  #undef RESOLVE
  return api_version()==RETRO_API_VERSION;
 }
} core;
#undef FUNCTIONS
static vector<uint16_t> frame;
static int fw=0,fh=0,fmt=RETRO_PIXEL_FORMAT_0RGB1555;
static unsigned pad[2]={};static bool mute=false,quiet=false,loaded=false,test=false;
static bool pauseGame=false, stepOnce=false, stickyFast=false, stickySlow=false,dirtyOpt=false;
static bool writeBlocked=false;
static double fps=60;static int sampleRate=48000;
static string fileName; static fs::path content,sramPath;
static size_t saveSize=0, stateSize=0;
static Bytes lastSave;
static deque<Bytes> history;
static map<string,string> vars;
static int slot=0;
static uint64_t ticks=0;
static void RETRO_CALLCONV retroLog(enum retro_log_level level,const char* format,...){
 char b[2048];va_list a;va_start(a,format);vsnprintf(b,sizeof b,format,a);va_end(a);
 logMsg("%s",b);if(level==RETRO_LOG_ERROR)lastError=wide(b);
}
static bool RETRO_CALLCONV env(unsigned id,void* data){
 switch(id){
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*(const char**)data=sysDir.c_str();return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)data=saveDir.c_str();return true;
 case RETRO_ENVIRONMENT_GET_LANGUAGE:*(unsigned*)data=RETRO_LANGUAGE_KOREAN;return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)data=true;return true;
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((retro_log_callback*)data)->log=retroLog;return true;
 case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:fmt=*(int*)data;return fmt>=0 && fmt<=2;
 case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
 case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
 case RETRO_ENVIRONMENT_SET_GEOMETRY:
 case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:return true;
 case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:{auto t=((retro_system_av_info*)data)->timing;
   if(t.fps>10&&t.fps<150)fps=t.fps;
   if(t.sample_rate>8000&&sampleRate!=int(t.sample_rate)){sampleRate=int(t.sample_rate);if(audio.dev)audio.start(sampleRate);}return true;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)data=dirtyOpt;dirtyOpt=false;return true;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned*)data=1;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:{
  auto* v=id==RETRO_ENVIRONMENT_SET_CORE_OPTIONS? (retro_core_option_definition*)data:((retro_core_options_intl*)data)->us;
  if(!v)return false;
  for(;v->key;v++)if(v->default_value)vars.emplace(v->key,v->default_value);
  return true;}
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
  auto*v=(retro_variable*)data;auto i=vars.find(v->key?v->key:"");
  v->value=i==vars.end()?nullptr:i->second.c_str();return v->value!=nullptr;}
 case RETRO_ENVIRONMENT_SET_MESSAGE:logMsg("%s\n",((const retro_message*)data)->msg);return true;
 default:return false;
 }
}
static void RETRO_CALLCONV video(const void *pixels,unsigned w,unsigned h,size_t pitch){
 if(!pixels||pixels==RETRO_HW_FRAME_BUFFER_VALID||!w||!h||w>2048||h>1024)return;
 fw=int(w);fh=int(h);frame.resize(w*h);
 for(unsigned y=0;y<h;y++){
  auto src=(const unsigned char*)pixels+y*pitch;
  auto dst=frame.data()+w*y;
  if(fmt==RETRO_PIXEL_FORMAT_RGB565){memcpy(dst,src,w*2);continue;}
  for(unsigned x=0;x<w;x++){
   if(fmt==RETRO_PIXEL_FORMAT_XRGB8888){
    auto p=((const uint32_t*)src)[x];dst[x]=((p>>8)&0xf800)|((p>>5)&0x7e0)|((p>>3)&31);
   }else{auto p=((const uint16_t*)src)[x];dst[x]=((p&0x7fe0)<<1)|(p&31)|((p>>4)&32);}
  }
 }
}
static size_t RETRO_CALLCONV samples(const int16_t*p,size_t n){if(!quiet&&!mute&&!test)audio.send(p,n);return n;}
static void RETRO_CALLCONV sample(int16_t l,int16_t r){int16_t p[]={l,r};samples(p,1);}
static void RETRO_CALLCONV poll(){}
static int16_t RETRO_CALLCONV buttons(unsigned p,unsigned device,unsigned,unsigned id){
 if(p>=2||device!=RETRO_DEVICE_JOYPAD)return 0;
 return id==RETRO_DEVICE_ID_JOYPAD_MASK?(int16_t)pad[p]:(id<16?((pad[p]>>id)&1):0);
}
static void initCore(){
 core.set_environment(env);core.set_video_refresh(video);core.set_audio_sample_batch(samples);
 core.set_audio_sample(sample);core.set_input_poll(poll);core.set_input_state(buttons);core.init();
}
static bool flushSave(){
 if(!loaded||writeBlocked||!saveSize)return !writeBlocked;
 auto* p=(uint8_t*)core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
 if(!p||(!lastSave.empty()&&!memcmp(p,lastSave.data(),saveSize)))return true;
 if(!writeAtomic(sramPath,p,saveSize))return false;
 lastSave.assign(p,p+saveSize);return true;
}
static bool unload(){
 if(!loaded)return true;
 if(!writeBlocked&&!flushSave()){lastError=L"저장 파일을 기록할 수 없습니다. saves 폴더의 권한과 용량을 확인하세요.";return false;}
 audio.stop();core.unload_game();core.deinit();loaded=false;
 history.clear();frame.clear();fw=fh=0;ticks=0;saveSize=0;lastSave.clear();
 return true;
}
static bool startGame(fs::path file){
 lastError.clear();
 error_code ec;
 if(!fs::is_regular_file(file,ec)){lastError=L"파일을 찾지 못했습니다.";return false;}
 if(!unload())return false;
 auto launch=Media::prepare(file.wstring(),(local/L"cache").wstring(),lastError);
 if(launch.empty())return false;
 Media::discover(wide(sysDir));
 vars.clear();fmt=0;initCore();
 content=file;fileName=utf(launch);
 retro_game_info g{fileName.c_str(),nullptr,0,nullptr};
 if(!core.load_game(&g)){
  core.deinit();if(lastError.empty())lastError=L"게임 파일 형식이나 CD BIOS를 확인하세요.";return false;
 }
 loaded=true;pauseGame=stepOnce=stickySlow=stickyFast=false;
 core.set_controller_port_device(0,RETRO_DEVICE_JOYPAD);
 core.set_controller_port_device(1,RETRO_DEVICE_JOYPAD);
 retro_system_av_info av{};core.get_system_av_info(&av);
 fps=av.timing.fps>1?av.timing.fps:60;sampleRate=int(av.timing.sample_rate);
 saveSize=core.get_memory_size(RETRO_MEMORY_SAVE_RAM);
 stateSize=core.serialize_size();writeBlocked=false;lastSave.clear();
 logMsg("core %s\nfps %.4f audio %d format %d ram %u state %u\n",fileName.c_str(),fps,sampleRate,fmt,(unsigned)saveSize,(unsigned)stateSize);
 sramPath=local/L"saves"/(file.stem().wstring()+L".srm");
 if(saveSize&&saveSize<=0x10000){
  auto*p=(uint8_t*)core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
  if(!p)saveSize=0;
  else{
   if(fs::exists(sramPath,ec)){
    auto b=readBytes(sramPath,saveSize);
    if(b.empty())writeBlocked=true;else memcpy(p,b.data(),b.size());
   }
   lastSave.assign(p,p+saveSize);
  }
 }else saveSize=0;
 if(!test&&!mute)audio.start(sampleRate);
 pad[0]=pad[1]=0;return true;
}
static Bytes capture(){
 if(!loaded||stateSize==0||stateSize>16*1024*1024)return {};
 Bytes b(stateSize);if(!core.serialize(b.data(),b.size()))return {};
 return b;
}
static fs::path statePath(){return local/L"states"/(content.filename().wstring()+L"."+to_wstring(slot)+L".state");}
static bool saveSlot(){auto b=capture();return !b.empty()&&writeAtomic(statePath(),b.data(),b.size());}
static bool loadSlot(){
 auto b=readBytes(statePath(),stateSize);if(b.size()!=stateSize||!stateSize)return false;
 if(!core.unserialize(b.data(),b.size()))return false;
 history.clear();return true;
}
static void nextFrame(bool keep){
 if(keep&&ticks%6==0){
  auto b=capture();
  if(!b.empty()){
   while(!history.empty()&&(history.size()+1)*b.size()>(64u<<20))history.pop_front();
   history.push_back(move(b));
  }
 }
 core.run();ticks++;
}
static bool backFrame(){
 if(history.empty())return false;
 auto b=move(history.back());history.pop_back();
 if(!core.unserialize(b.data(),b.size()))return false;
 core.run();return true;
}
