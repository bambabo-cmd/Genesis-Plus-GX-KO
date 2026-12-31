#pragma once
#include "controls.h"
static const wchar_t caption[]=L"Genesis Plus GX KO";
static HMENU mainMenu,videoMenu,recentMenu;
static vector<fs::path> effects;
static vector<wstring> recent;
static RECT normalPos{},openBox{},recentBox{};
static bool glStarted=false,inMenu=false,rewindEnabled=true;
static wstring note;
static ULONGLONG noteUntil=0;
enum Command {OPEN=101,CLOSE_GAME,QUIT,BIOS,RECENT_CLEAN,PAUSE,RESET,NEXT,SPEED,SLOW,REWIND,MUTE,SAVE,LOAD,
 SHOTS,OPEN_SAVE,OPEN_SHOTS,FULLSCREEN,SIZE2,SIZE3,SIZE4,NO_SHADER,CUSTOM_SHADER,REFRESH,PARAMS,RENDER,KEYS,ABOUT,
 SLOT0=201,RECENT0=251,PRESET0=400};
static void title(wstring message=L""){
 if(!message.empty()){note=message;noteUntil=GetTickCount64()+2300;}
 wstring t=caption;
 if(loaded)t+=L"   /   "+content.stem().wstring();
 if(mute)t+=L"   [음소거]";
 if(pauseGame)t+=L"   [일시 정지]";
 if(stickyFast)t+=L"   [3배속]";
 if(stickySlow)t+=L"   [½배속]";
 if(GetTickCount64()<noteUntil)t+=L"   ·   "+note;
 else noteUntil=0;
 SetWindowTextW(windowHandle,t.c_str());
}
static void warn(wstring s){MessageBoxW(windowHandle,s.c_str(),caption,MB_ICONWARNING);}
static void item(HMENU m,int id,wstring text){AppendMenuW(m,MF_STRING,id,text.c_str());}
static HMENU sub(HMENU m,const wchar_t* text){
 HMENU s=CreatePopupMenu();AppendMenuW(m,MF_POPUP,(UINT_PTR)s,text);return s;
}
static void line(HMENU m){AppendMenuW(m,MF_SEPARATOR,0,NULL);}
static bool down(int vk){return vk&&(GetAsyncKeyState(vk)&0x8000);}
static void pollInput(){
 pad[0]=pad[1]=0;
 static const int ids[]={4,5,6,7,1,0,8,3,10,9,11,2};
 for(int i=0;i<12;i++)if(down(keys[i]))pad[0]|=1u<<ids[i];
 static auto get=[](){
  const wchar_t *dlls[]={L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"};
  for(auto name:dlls){HMODULE h=LoadLibraryExW(name,NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);if(h){
   auto fn=reinterpret_cast<decltype(&XInputGetState)>(GetProcAddress(h,"XInputGetState"));if(fn)return fn;
  }}return (decltype(&XInputGetState))nullptr;}();
 if(!get)return;
 static ULONGLONG retry[2]={};
 for(int n=0;n<2;++n){
  if(GetTickCount64()<retry[n])continue;
  XINPUT_STATE state={};if(get(n,&state)!=0){retry[n]=GetTickCount64()+1200;continue;}
  auto& j=state.Gamepad;WORD b=j.wButtons;
  if(j.sThumbLX<-16000)b|=4;if(j.sThumbLX>16000)b|=8;
  if(j.sThumbLY>16000)b|=1;if(j.sThumbLY<-16000)b|=2;
  const int bits[]={1,2,4,8,XINPUT_GAMEPAD_X,XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_B,XINPUT_GAMEPAD_START,
   XINPUT_GAMEPAD_LEFT_SHOULDER,XINPUT_GAMEPAD_Y,XINPUT_GAMEPAD_RIGHT_SHOULDER,XINPUT_GAMEPAD_BACK};
  for(int i=0;i<12;i++)if(b&bits[i])pad[n]|=1u<<ids[i];
 }
}
static wstring pick(bool shader){
 wchar_t path[4096]={};
 OPENFILENAMEW d={sizeof d};d.hwndOwner=windowHandle;
 d.lpstrTitle=shader?L"셰이더 또는 프리셋 선택":L"게임 열기";
 d.lpstrFilter=shader?L"GLSL · Slang\0*.glslp;*.glsl;*.slangp;*.slang\0모든 파일\0*.*\0":
  L"지원하는 게임\0*.md;*.gen;*.bin;*.smd;*.sgd;*.mdx;*.68k;*.gg;*.sms;*.sg;*.cue;*.chd;*.iso;*.m3u;*.zip\0메가드라이브\0*.md;*.bin;*.gen;*.smd;*.zip\0게임기어 · 마스터 시스템\0*.gg;*.sms;*.sg;*.zip\0메가 CD\0*.cue;*.chd;*.m3u;*.iso\0모든 파일\0*.*\0";
 d.lpstrFile=path;d.nMaxFile=4096;d.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
 wstring last=shader?(root/L"shaders").wstring():pref(L"General",L"romdir");
 d.lpstrInitialDir=last.empty()?NULL:last.c_str();
 return GetOpenFileNameW(&d)?wstring(path):L"";
}
static void recentList(){
 while(GetMenuItemCount(recentMenu)>0)DeleteMenu(recentMenu,0,MF_BYPOSITION);
 for(int i=0;i<10;i++){
  if(i<(int)recent.size())item(recentMenu,RECENT0+i,to_wstring(i+1)+L"   "+fs::path(recent[i]).filename().wstring());
  setp(L"Recent",to_wstring(i),i<(int)recent.size()?recent[i]:L"");
 }
 if(!recent.empty())line(recentMenu);item(recentMenu,RECENT_CLEAN,L"목록 지우기");
}
static void scan(){
 while(GetMenuItemCount(videoMenu)>0)DeleteMenu(videoMenu,0,MF_BYPOSITION);
 item(videoMenu,NO_SHADER,L"원본 픽셀");effects.clear();
 error_code ec;auto d=root/L"shaders";
 for(auto it=fs::recursive_directory_iterator(d,fs::directory_options::skip_permission_denied,ec);
     !ec&&it!=fs::recursive_directory_iterator()&&effects.size()<1000;it.increment(ec)){
  auto e=it->path().extension().wstring();
  if(it->is_regular_file(ec)&&(!_wcsicmp(e.c_str(),L".glslp")||!_wcsicmp(e.c_str(),L".slangp")))effects.push_back(it->path());
 }
 sort(effects.begin(),effects.end());
 for(size_t i=0;i<effects.size();i++){
  auto name=effects[i].stem().wstring();
  if(name==L"02-Warm-Glass-Bezel")name=L"웜 글라스 · 베젤";
  else if(name==L"01-Warm-Glass")name=L"웜 글라스";
  item(videoMenu,PRESET0+i,name);
 }
 line(videoMenu);item(videoMenu,CUSTOM_SHADER,L"셰이더 파일 열기…");item(videoMenu,REFRESH,L"목록 새로 고침");item(videoMenu,PARAMS,L"효과 세부 조절…\tF4");
}
static void menus(){
 mainMenu=CreateMenu();
 HMENU f=sub(mainMenu,L"파일(&F)");item(f,OPEN,L"게임 열기…\tCtrl+O");recentMenu=sub(f,L"최근 게임");recentList();
 item(f,CLOSE_GAME,L"게임 닫기\tCtrl+W");line(f);item(f,BIOS,L"BIOS 폴더 열기");item(f,OPEN_SAVE,L"저장 폴더 열기");item(f,OPEN_SHOTS,L"화면 캡처 폴더 열기");line(f);item(f,QUIT,L"끝내기\tAlt+F4");
 HMENU e=sub(mainMenu,L"실행(&E)");item(e,PAUSE,L"일시 정지 / 계속\tSpace");item(e,NEXT,L"한 프레임 진행\tN");item(e,RESET,L"다시 시작\tCtrl+R");line(e);
 item(e,SPEED,L"3배속 고정\tF2");item(e,SLOW,L"느리게\tF3");item(e,REWIND,L"되감기 사용\tBackspace 길게");item(e,MUTE,L"음소거\tM");
 HMENU st=sub(mainMenu,L"저장(&S)");item(st,SAVE,L"현재 상태 저장\tF5");item(st,LOAD,L"저장 상태 불러오기\tF8");line(st);
 for(int j=0;j<10;j++)item(st,SLOT0+j,L"슬롯 "+to_wstring(j));
 HMENU v=sub(mainMenu,L"화면(&V)");item(v,FULLSCREEN,L"전체 화면\tF11");item(v,SIZE2,L"작은 창   640 × 480");item(v,SIZE3,L"기본 창   960 × 720");item(v,SIZE4,L"큰 창   1280 × 960");line(v);
 item(v,SHOTS,L"화면 캡처\tF12");
 videoMenu=sub(mainMenu,L"셰이더(&H)");scan();
 HMENU inputMenu=sub(mainMenu,L"입력(&I)");item(inputMenu,KEYS,L"키보드 설정…");item(inputMenu,ABOUT,L"버튼 안내 및 프로그램 정보");
 SetMenu(windowHandle,mainMenu);
}
static void updateMenu(){
 auto mark=[](int id,bool v){CheckMenuItem(mainMenu,id,MF_BYCOMMAND|(v?MF_CHECKED:MF_UNCHECKED));};
 for(int j=0;j<10;j++)mark(SLOT0+j,slot==j);
 mark(PAUSE,pauseGame);mark(REWIND,rewindEnabled);mark(SPEED,stickyFast);mark(SLOW,stickySlow);mark(MUTE,mute);mark(NO_SHADER,shaderFile.empty());mark(FULLSCREEN,full);
 for(size_t j=0;j<effects.size();++j)mark(PRESET0+j,effects[j]==shaderFile);
 EnableMenuItem(videoMenu,PARAMS,MF_BYCOMMAND|(!Shader::params().empty()?MF_ENABLED:MF_GRAYED));
 for(int k:{CLOSE_GAME,SAVE,LOAD,PAUSE,RESET,NEXT,SHOTS})EnableMenuItem(mainMenu,k,MF_BYCOMMAND|(loaded?MF_ENABLED:MF_GRAYED));
}
static void fullscreen(){
 if(!full){
  GetWindowRect(windowHandle,&normalPos);MONITORINFO mi={sizeof mi};
  GetMonitorInfoW(MonitorFromWindow(windowHandle,MONITOR_DEFAULTTONEAREST),&mi);auto r=mi.rcMonitor;
  full=true;SetMenu(windowHandle,NULL);SetWindowLongPtrW(windowHandle,GWL_STYLE,WS_POPUP|WS_VISIBLE);
  SetWindowPos(windowHandle,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
 }else{
  full=false;SetWindowLongPtrW(windowHandle,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);SetMenu(windowHandle,mainMenu);
  auto r=normalPos;SetWindowPos(windowHandle,NULL,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_NOZORDER);
 }
}
static void fit(int scale){
 if(full)fullscreen();
 RECT r{0,0,320*scale,240*scale};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,TRUE);
 int w=r.right-r.left,h=r.bottom-r.top;RECT a;SystemParametersInfoW(SPI_GETWORKAREA,0,&a,0);
 w=min(w,int(a.right-a.left));h=min(h,int(a.bottom-a.top));
 SetWindowPos(windowHandle,NULL,(a.left+a.right-w)/2,(a.top+a.bottom-h)/2,w,h,SWP_NOZORDER);
}
static void chooseShader(fs::path file,bool startup=false){
 if(!glStarted){glStarted=true;glReady=Shader::init(windowHandle);}
 if(!applyShader(file)){
  if(!startup)warn(glReady?L"셰이더를 불러오지 못했습니다.\n"+lastError:L"OpenGL을 사용할 수 없습니다.");
  else {if(glReady)applyShader({});title(L"셰이더를 쓸 수 없어 원본 화면으로 전환했습니다");}
  return;
 }
 if(!startup){
  auto rel=file.lexically_relative(root);
  setp(L"Video",L"preset",file.empty()?L"-":(!rel.empty()&&*rel.begin()!=L".."?rel:file).wstring());
 }
 display();
}
static void openGame(const wstring& name){
 if(name.empty())return;
 auto path=fs::absolute(fs::path(name)).lexically_normal();
 if(!startGame(path)){
  warn(L"게임을 열지 못했습니다.\n"+lastError+L"\n\n메가 CD는 bios 폴더의 지역별 BIOS를 확인하세요.");title();InvalidateRect(windowHandle,NULL,FALSE);return;
 }
 title(writeBlocked?L"기존 저장 파일 보호 중":L"");
 if(!glStarted){
  auto v=pref(L"Video",L"preset",L"shaders/"+baseline);
  chooseShader(v==L"-"?fs::path{}:root/fs::path(v),true);
 }
 recent.erase(remove(recent.begin(),recent.end(),path.wstring()),recent.end());
 recent.insert(recent.begin(),path.wstring());if(recent.size()>10)recent.resize(10);recentList();
 setp(L"General",L"romdir",path.parent_path().wstring());
}
static void command(int id){
 if(id>=RECENT0&&id<RECENT0+(int)recent.size()){openGame(recent[id-RECENT0]);return;}
 if(id>=PRESET0&&id<PRESET0+(int)effects.size()){chooseShader(effects[id-PRESET0]);return;}
 if(id>=SLOT0&&id<SLOT0+10){slot=id-SLOT0;title(L"슬롯 "+to_wstring(slot));return;}
 switch(id){
 case OPEN:openGame(pick(false));break;
 case RECENT_CLEAN:recent.clear();recentList();InvalidateRect(windowHandle,NULL,FALSE);break;
 case CLOSE_GAME:if(!unload())warn(lastError);else{pauseGame=stickyFast=stickySlow=false;title();InvalidateRect(windowHandle,NULL,FALSE);}break;
 case QUIT:PostMessageW(windowHandle,WM_CLOSE,0,0);break;
 case BIOS:case OPEN_SAVE:case OPEN_SHOTS:{
  auto dir=local/(id==BIOS?L"bios":id==OPEN_SAVE?L"saves":L"screenshots");ShellExecuteW(windowHandle,L"open",dir.c_str(),NULL,NULL,SW_NORMAL);break;}
 case PAUSE:if(loaded){pauseGame=!pauseGame;title();}break;
 case NEXT:if(loaded){pauseGame=stepOnce=true;title();}break;
 case RESET:if(loaded){core.reset();history.clear();pauseGame=false;title(L"다시 시작");}break;
 case SPEED:stickyFast=!stickyFast;stickySlow=false;title();break;
 case SLOW:stickySlow=!stickySlow;stickyFast=false;title();break;
 case REWIND:rewindEnabled=!rewindEnabled;history.clear();setp(L"General",L"rewind",rewindEnabled?L"1":L"0");break;
 case MUTE:mute=!mute;setp(L"General",L"mute",mute?L"1":L"0");if(mute)audio.stop();else if(loaded)audio.start(sampleRate);title();break;
 case SAVE:if(loaded)title(saveSlot()?L"상태 저장 · 슬롯 "+to_wstring(slot):L"저장 실패");break;
 case LOAD:if(loaded){bool ok=loadSlot();if(ok){pauseGame=false;stepOnce=false;}title(ok?L"불러옴 · 슬롯 "+to_wstring(slot):L"저장 상태가 없거나 형식이 다릅니다");}break;
 case SHOTS:if(!frame.empty()){
  auto name=local/L"screenshots"/(content.stem().wstring()+L"_"+to_wstring(chrono::system_clock::now().time_since_epoch().count())+L".bmp");
  if(glReady){pendingShot=name;display();}else saveFrame(name);
  title(fs::exists(name)?L"화면 캡처 저장":L"화면 캡처 실패");}break;
 case FULLSCREEN:fullscreen();break;
 case SIZE2:case SIZE3:case SIZE4:fit(id-SIZE2+2);break;
 case NO_SHADER:chooseShader({});break;
 case CUSTOM_SHADER:{auto file=pick(true);if(!file.empty())chooseShader(file);break;}
 case REFRESH:scan();break;
 case PARAMS:
  if(Shader::params().empty()){title(L"조절 항목이 있는 셰이더를 선택하세요");break;}
  CtrlUI::showParams(windowHandle,display);
  for(auto &p:Shader::params())setp(profile(),wide(p.id),to_wstring(p.value));display();break;
 case KEYS:CtrlUI::showKeys(windowHandle);for(int i=0;i<12;++i)setp(L"Keys",to_wstring(i),to_wstring(keys[i]));break;
 case ABOUT:MessageBoxW(windowHandle,
 L"Genesis Plus GX KO   1.0  ·  Windows x86\n\n메가드라이브 · 게임기어 · 마스터 시스템 · 메가 CD\n\n"
 L"키보드 기본값    방향키  /  A·B·C = C·X·Z  /  시작 = V\nXInput 패드    X·A·B  /  시작 = Start  /  최대 2인\n"
 L"Tab 길게    3배속        Backspace 길게    되감기\nF4    셰이더 조절        F11    전체 화면        Esc    창으로\n\n"
 L"Genesis Plus GX © Charles MacDonald, Eke-Eke 외\nReal CRT Phosphor · 건군 (gunkun)\n비상업적 이용 전용 · 동봉한 라이선스 참조",caption,MB_OK);break;
 }
}

static void home(HWND hwnd,HDC target){
 RECT a;GetClientRect(hwnd,&a);int w=a.right,h=a.bottom,c=w/2,v=h/2;
 if(w<1||h<1)return;
 HDC dc=CreateCompatibleDC(target);HBITMAP page=CreateCompatibleBitmap(target,w,h);auto prior=SelectObject(dc,page);
 auto box=[&](int x,int y,int dx,int dy,COLORREF color){
  RECT r{x,y,x+dx,y+dy};auto b=CreateSolidBrush(color);FillRect(dc,&r,b);DeleteObject(b);};
 auto label=[&](wstring s,int x,int y,int dx,int dy,int sz,int heavy,COLORREF color,UINT align=DT_CENTER){
  HFONT font=CreateFontW(-sz,0,0,0,heavy,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,0,L"Malgun Gothic");
  RECT r{x,y,x+dx,y+dy};auto orig=SelectObject(dc,font);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
  DrawTextW(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|align);SelectObject(dc,orig);DeleteObject(font);};
 COLORREF bg=RGB(11,20,31),mint=RGB(105,233,194),white=RGB(236,244,250),dim=RGB(151,174,194);
 box(0,0,w,h,bg);
 for(int j=0;j<7;j++){int len=30+j*14;box(0,j*8,len,5,RGB(28,79+j*10,95+j*7));box(w-len,h-j*8-5,len,5,RGB(28,79+j*10,95+j*7));}
 int y=v-166;
 for(int i=0;i<6;i++){box(c-36+i*5,y+8*i,24,5,mint);box(c+12-i*5,y+8*i,24,5,RGB(82,145,250));}
 label(L"Genesis Plus GX  KO",0,v-111,w,55,37,700,white);
 label(L"메가드라이브    ·    메가 CD    ·    게임기어    ·    마스터 시스템",0,v-55,w,26,15,400,dim);
 openBox={c-118,v+4,c+118,v+52};box(c-118,v+4,236,48,mint);
 label(L"게임 열기     Ctrl + O",c-118,v+4,236,48,17,700,bg);
 label(L"게임 파일을 이 창에 끌어다 놓아도 됩니다",0,v+65,w,26,15,400,dim);
 recentBox={};
 if(!recent.empty()){
  int dw=min(490,w-60);recentBox={c-dw/2,v+118,c+dw/2,v+166};
  box(c-dw/2,v+118,dw,48,RGB(25,41,58));
  label(L"최근 게임",c-dw/2+16,v+118,88,48,14,700,mint,DT_LEFT);
  label(fs::path(recent[0]).filename().wstring(),c-dw/2+105,v+118,dw-120,48,15,400,white,DT_LEFT);
 }
 BitBlt(target,0,0,w,h,dc,0,0,SRCCOPY);SelectObject(dc,prior);DeleteObject(page);DeleteDC(dc);
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
 switch(msg){
 case WM_CLOSE:if(!unload()){warn(lastError);return 0;}if(glStarted)Shader::close();DestroyWindow(hwnd);return 0;
 case WM_DESTROY:PostQuitMessage(0);return 0;
 case WM_QUERYENDSESSION:return flushSave()||writeBlocked;
 case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize=POINT{530,440};return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{PAINTSTRUCT p;auto dc=BeginPaint(hwnd,&p);if(frame.empty())home(hwnd,dc);else redrawPending=true;EndPaint(hwnd,&p);return 0;}
 case WM_SIZE:redrawPending=true;break;
 case WM_INITMENU:if(mainMenu)updateMenu();break;
 case WM_ENTERMENULOOP:inMenu=true;break;
 case WM_EXITMENULOOP:inMenu=false;break;
 case WM_ACTIVATEAPP:focused=w!=0;if(!focused&&loaded)flushSave();break;
 case WM_COMMAND:command(LOWORD(w));return 0;
 case WM_LBUTTONUP:if(!loaded){POINT p{LOWORD(l),HIWORD(l)};
  if(PtInRect(&openBox,p))command(OPEN);else if(PtInRect(&recentBox,p)&&!recent.empty())command(RECENT0);}return 0;
 case WM_LBUTTONDBLCLK:if(loaded)command(FULLSCREEN);return 0;
 case WM_DROPFILES:{HDROP d=(HDROP)w;wchar_t n[4096];auto len=DragQueryFileW(d,0,n,4096);DragFinish(d);
  if(len){wstring e=fs::path(n).extension().wstring();if(!_wcsicmp(e.c_str(),L".glslp")||!_wcsicmp(e.c_str(),L".slangp")||!_wcsicmp(e.c_str(),L".slang")||!_wcsicmp(e.c_str(),L".glsl"))chooseShader(n);else openGame(n);}return 0;}
 case WM_KEYDOWN:
  if(l&(1u<<30))return 0;
  if(w==VK_ESCAPE&&full){fullscreen();return 0;}
  if(down(VK_CONTROL)){if(w=='O')command(OPEN);if(w=='W')command(CLOSE_GAME);if(w=='R')command(RESET);return 0;}
  switch(w){
  case VK_SPACE:command(PAUSE);break;case VK_F2:command(SPEED);break;case VK_F3:command(SLOW);break;
  case VK_F4:command(PARAMS);break;case VK_F5:command(SAVE);break;case VK_F8:command(LOAD);break;
  case VK_F11:command(FULLSCREEN);break;case VK_F12:command(SHOTS);break;
  case 'N':command(NEXT);break;case 'M':command(MUTE);break;
  }return 0;
 }
 return DefWindowProcW(hwnd,msg,w,l);
}
static int desktop(HINSTANCE inst,int show,wstring initial){
 local=root;
 error_code ec;
 directories();
 if(!fs::exists(local/L"saves",ec)){warn(L"저장 폴더를 만들 수 없습니다. 쓰기 가능한 위치에 압축을 풀어 주세요.");return 2;}
 if(!fs::exists(ini,ec)){
  const unsigned char bom[]={255,254};
  if(!writeAtomic(ini,bom,2)){warn(L"쓰기 가능한 폴더에 압축을 풀고 실행하세요.");return 2;}
 }
 if(!core.connect()){warn(L"genesis_plus_gx_libretro.dll을 불러오지 못했습니다. ZIP 전체를 한 폴더에 풀어 주세요.");return 3;}
 for(int i=0;i<10;i++){auto v=pref(L"Recent",to_wstring(i));if(!v.empty())recent.push_back(v);}
 for(int i=0;i<12;i++)keys[i]=num(L"Keys",to_wstring(i),keys[i]);
 mute=num(L"General",L"mute",0);rewindEnabled=num(L"General",L"rewind",1);
 INITCOMMONCONTROLSEX ic={sizeof ic,ICC_STANDARD_CLASSES|ICC_BAR_CLASSES};InitCommonControlsEx(&ic);
 WNDCLASSW wc={};wc.lpszClassName=L"GenesisPlusGXKO";wc.lpfnWndProc=proc;
 wc.hInstance=inst;wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(101));if(!wc.hIcon)wc.hIcon=LoadIconW(NULL,IDI_APPLICATION);
 wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.style=CS_DBLCLKS|CS_OWNDC|CS_HREDRAW|CS_VREDRAW;
 RegisterClassW(&wc);
 windowHandle=CreateWindowExW(WS_EX_ACCEPTFILES,wc.lpszClassName,caption,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
 CW_USEDEFAULT,CW_USEDEFAULT,960,720,NULL,NULL,inst,NULL);
 if(!windowHandle)return 4;
 menus();fit(3);title();ShowWindow(windowHandle,show);UpdateWindow(windowHandle);
 if(!initial.empty())openGame(initial);
 timeBeginPeriod(1);auto due=Clock::now();
 for(;;){
  MSG m={};while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)){
   if(m.message==WM_QUIT){timeEndPeriod(1);return 0;}
   TranslateMessage(&m);DispatchMessageW(&m);
  }
  if(noteUntil&&GetTickCount64()>=noteUntil)title();
  if(redrawPending){redrawPending=false;display();}
  if(!loaded||!focused||inMenu||IsIconic(windowHandle)||(pauseGame&&!stepOnce)){
   MsgWaitForMultipleObjects(0,NULL,FALSE,50,QS_ALLINPUT);due=Clock::now();continue;
  }
  auto now=Clock::now();
  if(now<due){auto left=chrono::duration_cast<chrono::milliseconds>(due-now).count();MsgWaitForMultipleObjects(0,NULL,FALSE,DWORD(max(1LL,(long long)left)),QS_ALLINPUT);continue;}
  const bool rev=rewindEnabled&&down(VK_BACK)&&!stepOnce;
  const bool speed=(stickyFast||down(VK_TAB))&&!stepOnce&&!rev;
  quiet=speed||rev||stickySlow||stepOnce;
  pollInput();
  if(rev){if(!backFrame()&&!noteUntil)title(L"되감기 시작 지점");}
  else{for(int i=0;i<(speed?3:1);i++){nextFrame(rewindEnabled);if(ticks%300==0&&!writeBlocked&&!flushSave())title(L"저장 파일 쓰기 실패");}}
  display();stepOnce=false;
  due+=chrono::microseconds((long long)((stickySlow&&!speed?2000000.0:1000000.0)/fps));
  if(Clock::now()-due>chrono::milliseconds(85))due=Clock::now();
 }
}
