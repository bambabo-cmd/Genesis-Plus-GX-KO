#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>
#include "shader.h"

extern std::vector<float> paramDefaults;
extern int keys[12];

namespace CtrlUI {
namespace Detail {
inline std::wstring utf8(const std::string& s) {
    int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
    if(n<=1) return {};
    std::wstring r(n,L'\0');
    MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,r.data(),n);
    r.pop_back();
    return r;
}
inline std::wstring label(const Shader::Param& p) {
    static const struct {const char* id; const wchar_t* title;} names[]={
        {"AFTERGLOW",L"잔광 강도"},{"AG_RED",L"빨간색 잔광"},{"AG_TIME",L"잔광 시간 (ms)"},
        {"BEAM_BRIGHT",L"밝은 부분 빔 폭"},{"BEAM_DARK",L"어두운 부분 빔 폭"},
        {"BRIGHT",L"밝기"},{"CHROMA_BLUR",L"색 번짐"},{"CHROMA_TAIL",L"색 잔상"},
        {"CONTENT_SCALE",L"원본 배율"},{"CONVERGE",L"색 정렬"},{"CORNER",L"모서리 곡률"},
        {"CURVATURE",L"화면 곡률"},{"DITHER",L"디더링 혼합"},{"FINAL_BLUR",L"최종 흐림"},
        {"GAMMA_IN",L"입력 감마"},{"GLOW",L"빛 번짐 강도"},{"GLOW_R",L"빛 번짐 반경"},
        {"HUE",L"색조"},{"KNEE",L"밝은 부분 압축"},{"LUMA_BLUR",L"밝기 번짐"},
        {"LUMA_TAIL",L"밝기 잔상"},{"LV_BLACK",L"검정 레벨"},{"LV_WHITE",L"흰색 레벨"},
        {"MASK_CURVE",L"마스크 곡률"},{"MASK_PITCH",L"마스크 간격"},{"MASK_SIZE",L"마스크 크기"},
        {"MASK_TYPE",L"마스크 종류"},{"MELT_BLOB",L"슬롯 융합 범위"},{"MELT_BRIGHT",L"밝은 부분 융합"},
        {"MELT_DARK",L"어두운 부분 융합"},{"MELT_END",L"융합 끝점"},{"MELT_START",L"융합 시작점"},
        {"PEAKING",L"윤곽 강조"},{"PRESCALE",L"사전 축소 배율"},{"RASTER_LINES",L"주사선 수"},
        {"RGB_BLUR_X",L"RGB 가로 흐림"},{"RGB_BLUR_Y",L"RGB 세로 흐림"},{"SATURATION",L"채도"},
        {"SLOT_DEPTH",L"슬롯 깊이"},{"SLOT_EDGE",L"슬롯 가장자리"},{"SLOT_GAP",L"슬롯 간격"},
        {"SLOT_HEIGHT",L"슬롯 높이"},{"SLOT_LINES",L"슬롯 줄 수"},{"SLOT_LOCK",L"슬롯 고정"},
        {"SLOT_MELT",L"슬롯 융합"},{"SLOT_SHAPE",L"슬롯 모양"},{"SLOT_VADJ",L"슬롯 세로 조정"},
        {"SOFT_ALL",L"화면 부드럽게"},{"ST_BRIGHT",L"밝은 부분 강도"},{"ST_DARK",L"어두운 부분 강도"},
        {"ST_EDGE",L"가장자리 강도"},{"S_HIGH",L"밝은 부분 곡선"},{"S_LOW",L"어두운 부분 곡선"},
        {"VERT_BLUR",L"세로 흐림"},{"VIGNETTE",L"주변부 어둡게"},{"WP_B",L"흰색 보정 · 파랑"},
        {"WP_G",L"흰색 보정 · 초록"},{"WP_R",L"흰색 보정 · 빨강"}
    };
    for(auto &n:names) if(p.id==n.id) return n.title;
    auto s=utf8(p.label);
    auto pos=s.find_first_not_of(L" \t");
    return pos==std::wstring::npos?utf8(p.id):s.substr(pos);
}
inline std::wstring num(float x) {
    wchar_t out[48];
    std::swprintf(out,48,L"%.6g",double(x));
    return out;
}
inline std::wstring keyName(int key) {
    if((key>='A' && key<='Z') || (key>='0' && key<='9')) return std::wstring(1,wchar_t(key));
    LONG scan=LONG(MapVirtualKeyW(key,MAPVK_VK_TO_VSC))<<16;
    if((key>=VK_PRIOR && key<=VK_DOWN) || key==VK_INSERT || key==VK_DELETE || key==VK_DIVIDE)
        scan|=1<<24;
    wchar_t out[100]={};
    if(GetKeyNameTextW(scan,out,100)>0) return out;
    return L"VK "+std::to_wstring(key);
}

struct Editor {
    enum { List=101, Slider, ResetOne, ResetAll, Assign };
    HWND owner=nullptr,wnd=nullptr,list=nullptr,slider=nullptr,hint=nullptr,value=nullptr;
    HFONT font=nullptr;
    int dpi=96,sel=0,steps=1;
    bool keyboard=false,waiting=false,accepted=false,done=false;
    int mapped[12]={};
    std::vector<float> original,defaults;
    void (*redraw)()=nullptr;

    int dp(int v) const {return MulDiv(v,dpi,96);}
    HWND control(const wchar_t* cls,const wchar_t* text,int id,DWORD style,
                 int x,int y,int w,int h,DWORD ex=0) {
        HWND c=CreateWindowExW(ex,cls,text,WS_CHILD|WS_VISIBLE|style,dp(x),dp(y),dp(w),dp(h),
                               wnd,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);
        return c;
    }
    void button(const wchar_t* text,int id,int x,int y,int w) {
        control(L"BUTTON",text,id,WS_TABSTOP|(id==IDOK?BS_DEFPUSHBUTTON:BS_PUSHBUTTON),x,y,w,30);
    }
    void fill() {
        static const wchar_t *buttons[]={L"위",L"아래",L"왼쪽",L"오른쪽",L"A",L"B",L"C",L"START",L"X",L"Y",L"Z",L"MODE"};
        int top=int(SendMessageW(list,LB_GETTOPINDEX,0,0));
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        int n=keyboard?12:int(Shader::params().size());
        for(int i=0;i<n;++i) {
            std::wstring row;
            if(keyboard) row=std::wstring(buttons[i])+L"\t"+keyName(mapped[i]);
            else row=label(Shader::params()[i]);
            SendMessageW(list,LB_ADDSTRING,0,(LPARAM)row.c_str());
        }
        SendMessageW(list,LB_SETCURSEL,sel,0);
        if(top>0) SendMessageW(list,LB_SETTOPINDEX,top,0);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        InvalidateRect(list,nullptr,TRUE);
    }
    void refresh() {
        if(keyboard) {
            SetWindowTextW(hint,waiting?L"지정할 키를 누르세요. Esc로 키 입력을 취소합니다.":
                L"항목을 두 번 클릭하거나 Enter를 누르세요.\n이미 지정된 키를 고르면 두 버튼의 키가 바뀝니다.");
            SetWindowTextW(GetDlgItem(wnd,Assign),waiting?L"입력 취소":L"키 지정");
            return;
        }
        auto &p=Shader::params()[sel];
        float step=p.step>0?p.step:0.01f;
        steps=std::clamp(int(std::lround((p.max-p.min)/step)),1,1000000);
        SendMessageW(slider,TBM_SETRANGEMIN,FALSE,0);
        SendMessageW(slider,TBM_SETRANGEMAX,FALSE,steps);
        SendMessageW(slider,TBM_SETPAGESIZE,0,std::max(1,steps/10));
        int pos=int(std::lround((p.value-p.min)/step));
        SendMessageW(slider,TBM_SETPOS,TRUE,std::clamp(pos,0,steps));
        std::wstring text=L"현재 "+num(p.value)+L"     기본 "+num(defaults[sel])+
                           L"     범위 "+num(p.min)+L" ~ "+num(p.max);
        SetWindowTextW(value,text.c_str());
        SetWindowTextW(hint,utf8(p.id).c_str());
    }
    void update() {
        refresh();
        if(redraw) redraw();
    }
    void moveTo(int pos) {
        auto &p=Shader::params()[sel];
        float step=p.step>0?p.step:0.01f;
        p.value=pos>=steps?p.max:std::clamp(p.min+step*std::max(0,pos),p.min,p.max);
        update();
    }
    void createControls() {
        font=CreateFontW(-dp(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"맑은 고딕");
        control(L"STATIC",keyboard?L"메가드라이브 패드와 키보드":L"항목 선택 ↑ ↓     값 변경 ← →     미리 보기 자동 반영",
                0,SS_LEFT,16,12,466,25);
        list=control(L"LISTBOX",L"",List,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_USETABSTOPS|WS_VSCROLL|WS_TABSTOP,
                     16,40,464,keyboard?264:212,WS_EX_CLIENTEDGE);
        int tab=88; SendMessageW(list,LB_SETTABSTOPS,1,(LPARAM)&tab);
        if(keyboard) {
            hint=control(L"STATIC",L"",0,SS_LEFT,16,314,466,55);
            button(L"키 지정",Assign,16,382,98);
        } else {
            hint=control(L"STATIC",L"",0,SS_LEFT|SS_NOPREFIX|SS_ENDELLIPSIS,16,261,464,24);
            slider=control(TRACKBAR_CLASSW,L"",Slider,WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,14,290,468,31);
            value=control(L"STATIC",L"",0,SS_LEFT|SS_NOPREFIX,16,329,464,34);
            button(L"항목 초기화",ResetOne,16,382,98);
        }
        button(L"전체 초기화",ResetAll,120,382,102);
        button(L"확인",IDOK,292,382,90);
        button(L"취소",IDCANCEL,390,382,90);
        fill(); refresh();
    }
    void command(int id,int action) {
        if(id==List) {
            if(action==LBN_SELCHANGE) {
                int item=int(SendMessageW(list,LB_GETCURSEL,0,0));
                if(item>=0) sel=item;
                waiting=false;
                refresh();
            } else if(action==LBN_DBLCLK && keyboard) {
                waiting=true; refresh();
            }
        } else if(id==IDOK || id==IDCANCEL) {
            accepted=id==IDOK;
            done=true;
        } else if(id==Assign) {
            waiting=!waiting; SetFocus(list); refresh();
        } else if(id==ResetOne && !keyboard) {
            Shader::params()[sel].value=defaults[sel]; update();
        } else if(id==ResetAll) {
            if(keyboard) {
                const int base[]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,'C','X','Z','V','D','S','A','F'};
                std::copy(base,base+12,mapped);
                waiting=false; fill(); refresh();
            } else {
                for(size_t i=0;i<defaults.size();++i) Shader::params()[i].value=defaults[i];
                update();
            }
        }
    }
    bool key(MSG &msg) {
        if(msg.message!=WM_KEYDOWN && msg.message!=WM_SYSKEYDOWN) return false;
        int vk=int(msg.wParam);
        if(vk==VK_F4 && msg.message==WM_SYSKEYDOWN) return false;
        if(keyboard && waiting) {
            if(msg.lParam&(1L<<30)) return true;
            if(vk==VK_BACK||vk==VK_SPACE||vk==VK_PAUSE||vk==VK_TAB||vk==VK_CONTROL||vk==VK_MENU||vk=='M'||vk=='N'||(vk>=VK_F1 && vk<=VK_F12)) {
                MessageBeep(MB_ICONWARNING); return true;
            }
            if(vk!=VK_ESCAPE) {
                for(int i=0;i<12;i++) if(i!=sel && mapped[i]==vk) {
                    mapped[i]=mapped[sel]; break;
                }
                mapped[sel]=vk;
                fill();
            }
            waiting=false; refresh(); SetFocus(list);
            return true;
        }
        if(vk==VK_ESCAPE) { done=true; return true; }
        if(GetFocus()==list) {
            if(keyboard && (vk==VK_RETURN || vk==VK_SPACE)) {
                waiting=true; refresh(); return true;
            }
            if(!keyboard && (vk==VK_LEFT || vk==VK_RIGHT)) {
                int pos=int(SendMessageW(slider,TBM_GETPOS,0,0));
                moveTo(pos+(vk==VK_RIGHT?1:-1)); return true;
            }
        }
        if(vk==VK_RETURN) {
            HWND focused=GetFocus();
            int id=focused?GetDlgCtrlID(focused):0;
            command((id==ResetOne||id==ResetAll||id==Assign||id==IDCANCEL)?id:IDOK,0);
            return true;
        }
        return false;
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto *self=reinterpret_cast<Editor*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            self=static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->wnd=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)self);
        }
        if(self) switch(msg) {
            case WM_COMMAND: self->command(LOWORD(wp),HIWORD(wp)); return 0;
            case WM_CLOSE: self->done=true; return 0;
            case WM_DESTROY: self->done=true; return 0;
            case WM_HSCROLL:
                if(self->slider && (HWND)lp==self->slider)
                    self->moveTo(int(SendMessageW(self->slider,TBM_GETPOS,0,0)));
                return 0;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    void run() {
        INITCOMMONCONTROLSEX ic={sizeof(ic),ICC_BAR_CLASSES};
        InitCommonControlsEx(&ic);
        if(keyboard) std::copy(::keys,::keys+12,mapped);
        else {
            if(Shader::params().empty()) {
                MessageBoxW(owner,L"현재 셰이더에는 조절할 항목이 없습니다.",L"셰이더 조절",MB_OK|MB_ICONINFORMATION);
                return;
            }
            for(auto &p:Shader::params()) original.push_back(p.value);
            defaults=::paramDefaults.size()==original.size()?::paramDefaults:original;
        }
        WNDCLASSW cls={};
        cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpfnWndProc=proc;
        cls.lpszClassName=L"GxKO.ControlEditor.1";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        cls.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return;
        HDC dc=GetDC(owner);
        if(dc){dpi=GetDeviceCaps(dc,LOGPIXELSY); ReleaseDC(owner,dc);}
        RECT parent={},box={0,0,dp(496),dp(428)};
        GetWindowRect(owner,&parent);
        MONITORINFO monitor={}; monitor.cbSize=sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);
        auto area=monitor.rcWork;
        DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;
        DWORD ext=WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT;
        AdjustWindowRectEx(&box,style,FALSE,ext);
        int w=box.right-box.left,h=box.bottom-box.top;
        int x=std::max<int>(area.left,std::min<int>((parent.left+parent.right-w)/2,area.right-w));
        int y=std::max<int>(area.top,std::min<int>((parent.top+parent.bottom-h)/2,area.bottom-h));
        if(!CreateWindowExW(ext,cls.lpszClassName,keyboard?L"키보드 설정":L"셰이더 조절",
                            style,x,y,w,h,owner,nullptr,cls.hInstance,this)) return;
        createControls();
        bool wasEnabled=IsWindowEnabled(owner)!=FALSE;
        if(wasEnabled) EnableWindow(owner,FALSE);
        ShowWindow(wnd,SW_SHOW);
        SetFocus(list);
        MSG msg={};
        while(!done && IsWindow(wnd)) {
            int result=GetMessageW(&msg,nullptr,0,0);
            if(result<=0) {if(!result) PostQuitMessage(int(msg.wParam)); break;}
            if((msg.hwnd==wnd || IsChild(wnd,msg.hwnd)) && key(msg)) continue;
            if(!IsDialogMessageW(wnd,&msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        }
        if(keyboard && accepted) std::copy(mapped,mapped+12,::keys);
        if(!keyboard && !accepted && Shader::params().size()==original.size()) {
            for(size_t i=0;i<original.size();++i) Shader::params()[i].value=original[i];
        }
        if(wasEnabled && IsWindow(owner)) EnableWindow(owner,TRUE);
        if(IsWindow(wnd)) DestroyWindow(wnd);
        if(font) DeleteObject(font);
        if(IsWindow(owner)) {
            SetActiveWindow(owner);
            if(redraw) redraw();
        }
    }
};
} // namespace Detail
inline void showParams(HWND owner, void(*redraw)()) {
    Detail::Editor editor;
    editor.owner=owner; editor.redraw=redraw; editor.run();
}
inline void showKeys(HWND owner) {
    Detail::Editor editor;
    editor.owner=owner; editor.keyboard=true; editor.run();
}
} // namespace CtrlUI
