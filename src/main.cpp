// Genesis Plus GX KO - standalone Windows frontend.
#include "player.h"
#include "shader.h"
#include "probe.h"
#include "filters.h"
static int filterMode=0;
static vector<uint16_t> filtered;
static bool showMenuAtStart=false;
static int startFull=-1;
int keys[12]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,'C','X','Z','V','D','S','A','F'};
vector<float> paramDefaults;
static HWND windowHandle;
static bool glReady=false, full=false, focused=true, redrawPending=false;
static fs::path shaderFile;
static wstring baseline=L"real-crt-phosphor-warm/02-Warm-Glass-Bezel.glslp";
static wstring appName=L"Genesis Plus GX KO";
static void display(){
 if(frame.empty()||!windowHandle)return;
 RECT r;GetClientRect(windowHandle,&r);int w=r.right,h=r.bottom;
 if(w<2||h<2)return;
 int sw=fw,sh=fh;
 const uint16_t *pixels=BasicFilter::apply(filterMode,frame.data(),sw,sh,filtered);
 bool gg=fw==160&&fh==144; // Use the original console's aspect, regardless of pre-scaling.
 if(glReady){Shader::render(pixels,sw,sh,w,h,gg);return;}
 struct PackedInfo{BITMAPINFOHEADER b;DWORD m[3];} info={};
 info.b.biSize=sizeof(info.b);info.b.biWidth=sw;info.b.biHeight=-sh;info.b.biPlanes=1;
 info.b.biBitCount=16;info.b.biCompression=BI_BITFIELDS;
 info.m[0]=0xf800;info.m[1]=0x7e0;info.m[2]=31;
 HDC dc=GetDC(windowHandle);float ratio=gg?10.f/9:4.f/3;
 int x=min(w,int(h*ratio+.5f)),y=min(h,int(w/ratio+.5f));
 PatBlt(dc,0,0,w,h,BLACKNESS);
 StretchDIBits(dc,(w-x)/2,(h-y)/2,x,y,0,0,sw,sh,pixels,(BITMAPINFO*)&info,DIB_RGB_COLORS,SRCCOPY);
 ReleaseDC(windowHandle,dc);
}
static wstring profile(){return L"Shader_"+shaderFile.stem().wstring();}
static bool applyShader(fs::path f){
 if(!glReady)return f.empty();
 string msg;
 if(!Shader::load(f.wstring(),msg)){
  lastError=wide(msg);logMsg("shader error %s\n",msg.c_str());return false;
 }
 shaderFile=f;paramDefaults.clear();
 for(auto &p:Shader::params()){
  paramDefaults.push_back(p.value);
  wstring v=pref(profile(),wide(p.id));
  if(!v.empty())p.value=clamp((float)_wtof(v.c_str()),p.min,p.max);
 }
 logMsg("shader=%s params=%u\n",f.u8string().c_str(),(unsigned)Shader::params().size());
 return true;
}
static int verify(const wchar_t *rom,const wchar_t *target,wstring scenario,fs::path effect){
 test=mute=quiet=true;local=fs::absolute(target);directories();
 qaLog=_wfopen((local/L"result.log").c_str(),L"wb");if(!qaLog)return 11;
 if(!core.connect()){logMsg("core not found\n");return 12;}
 bool ok=testCore(fs::absolute(rom),scenario);
 if(ok&&!effect.empty()){
  WNDCLASSW wc={};wc.lpszClassName=L"GXKO_Verify"; wc.hInstance=GetModuleHandleW(NULL);
  wc.lpfnWndProc=DefWindowProcW;wc.style=CS_OWNDC;RegisterClassW(&wc);
  windowHandle=CreateWindowW(wc.lpszClassName,L"GX KO",WS_POPUP,0,0,960,720,NULL,NULL,wc.hInstance,NULL);
  glReady=Shader::init(windowHandle);
  if(glReady){
   logMsg("GL %s %s\n",glGetString(GL_VERSION),glGetString(GL_RENDERER));
   if(effect==L"default")effect=root/L"shaders"/baseline;
   if(effect==L"plain")effect.clear();
   ok=applyShader(effect);
   if(ok){
    display();display();pendingShot=local/L"screen.bmp";display();
    logMsg("output=%d GL error=%x\n",int(pendingShot.empty()),glGetError());
    ok=pendingShot.empty();
   }
   Shader::close();
  }else{ok=false;logMsg("gl init failed\n");}
  DestroyWindow(windowHandle);
 }
 bool done=unload()&&ok;
 logMsg("result %d\n",done);fclose(qaLog);return done?0:15;
}
#if __has_include("desktop.h")
#include "desktop.h"
#else
static int desktop(HINSTANCE,int,wstring){return 99;}
#endif
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR,int show){
 SetProcessDPIAware();SetDllDirectoryW(L"");CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
 wchar_t file[4096];GetModuleFileNameW(NULL,file,4096);root=fs::path(file).parent_path();
 int n=0;auto args=CommandLineToArgvW(GetCommandLineW(),&n);int result=1;
 try{
  if(n>=4&&!wcscmp(args[1],L"--verify")){
   if(n>6)filterMode=clamp(_wtoi(args[6]),0,BasicFilter::count-1);
   result=verify(args[2],args[3],n>4?args[4]:L"idle",n>5?args[5]:L"");
  }else{
   wstring game;
   for(int i=1;i<n;++i){
    wstring a=args[i];
    if(a==L"--"){if(++i<n)game=args[i];break;}
    if(a==L"--fullscreen"||a==L"-f")startFull=1;
    else if(a==L"--windowed")startFull=0;
    else if(a==L"--show-menu")showMenuAtStart=true;
    else if(a==L"--hide-menu")showMenuAtStart=false;
    else if(game.empty())game=a;
   }
   result=desktop(inst,show,game);
  }
 }catch(const exception& e){if(!test)MessageBoxW(nullptr,wide(e.what()).c_str(),appName.c_str(),MB_ICONERROR);}
 LocalFree(args);CoUninitialize();return result;
}
