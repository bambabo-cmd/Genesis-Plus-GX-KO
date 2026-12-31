// GxKO - native WGL video and RetroArch-style GLSL chains.
#include "shader.h"
#include "slang.h"
#include <GL/gl.h>
#include <GL/glext.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

extern void GX_BeforeSwap(int vw, int vh);

namespace Shader {
namespace {
using namespace std;
namespace fs = std::filesystem;
using Settings = map<string, string>;

HWND window;
HDC dc;
HGLRC context;
bool shaders, srgbSupport, packedPixels;
GLint maxUnits, maxDim;
GLuint fbo;

#define FUNCTIONS(X) \
 X(ACTIVETEXTURE,ActiveTexture) X(USEPROGRAM,UseProgram) \
 X(CREATESHADER,CreateShader) X(DELETESHADER,DeleteShader) \
 X(SHADERSOURCE,ShaderSource) X(COMPILESHADER,CompileShader) \
 X(GETSHADERIV,GetShaderiv) X(GETSHADERINFOLOG,GetShaderInfoLog) \
 X(CREATEPROGRAM,CreateProgram) X(DELETEPROGRAM,DeleteProgram) \
 X(ATTACHSHADER,AttachShader) X(LINKPROGRAM,LinkProgram) \
 X(GETPROGRAMIV,GetProgramiv) X(GETPROGRAMINFOLOG,GetProgramInfoLog) \
 X(GETACTIVEUNIFORM,GetActiveUniform) X(GETUNIFORMLOCATION,GetUniformLocation) \
 X(UNIFORM1I,Uniform1i) X(UNIFORM1F,Uniform1f) X(UNIFORM2F,Uniform2f) \
 X(UNIFORM4F,Uniform4f) X(UNIFORMMATRIX4FV,UniformMatrix4fv) \
 X(BINDATTRIBLOCATION,BindAttribLocation) X(GETATTRIBLOCATION,GetAttribLocation) \
 X(GETACTIVEATTRIB,GetActiveAttrib) X(VERTEXATTRIBPOINTER,VertexAttribPointer) \
 X(ENABLEVERTEXATTRIBARRAY,EnableVertexAttribArray) X(DISABLEVERTEXATTRIBARRAY,DisableVertexAttribArray) \
 X(BINDBUFFER,BindBuffer) X(GENFRAMEBUFFERS,GenFramebuffers) \
 X(BINDFRAMEBUFFER,BindFramebuffer) X(DELETEFRAMEBUFFERS,DeleteFramebuffers) \
 X(FRAMEBUFFERTEXTURE2D,FramebufferTexture2D) X(CHECKFRAMEBUFFERSTATUS,CheckFramebufferStatus) \
 X(GENERATEMIPMAP,GenerateMipmap)

template<class T> T proc(const char* name) {
    PROC p = wglGetProcAddress(name);
    if (!p || uintptr_t(p) <= 3 || uintptr_t(p) == ~uintptr_t(0)) return nullptr;
    T fn;
    static_assert(sizeof fn == sizeof p);
    memcpy(&fn,&p,sizeof fn);
    return fn;
}
#define DECLARE(type,name) PFNGL##type##PROC name;
FUNCTIONS(DECLARE)
#undef DECLARE
PFNGLBINDVERTEXARRAYPROC BindVertexArray;
PFNGLBINDSAMPLERPROC BindSampler;

bool bindGL() {
    bool ok = true;
#define GET(type,name) name=proc<decltype(name)>("gl" #name); \
    if (!name) name=proc<decltype(name)>("gl" #name "EXT"); \
    ok = ok && name != nullptr;
    FUNCTIONS(GET)
#undef GET
    BindVertexArray = proc<decltype(BindVertexArray)>("glBindVertexArray");
    BindSampler = proc<decltype(BindSampler)>("glBindSampler");
    if (ok) {
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &maxUnits);
        GenFramebuffers(1,&fbo);
    }
    return ok && fbo;
}

string trim(string s) {
    const auto i=s.find_first_not_of(" \t\r\n");
    return i==string::npos ? string() : s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
string unquote(string s) {
    s=trim(s);
    if (!s.empty() && (s[0]=='"' || s[0]=='\'')) return s.substr(1,s.find(s[0],1)-1);
    return trim(s.substr(0,s.find('#')));
}
string lower(string s) {
    for(char &c:s) if(c>='A' && c<='Z') c+=32;
    return s;
}
bool flag(const string &s) { return s=="1" || lower(s)=="true"; }
float number(const string &s, float def) {
    istringstream in(s); in.imbue(locale::classic());
    float f;
    return (in>>f) && isfinite(f) ? f : def;
}
string readText(const fs::path& path) {
    if (path.empty()) throw runtime_error("Missing shader file name");
    ifstream f(path,ios::binary|ios::ate);
    if (!f || f.tellg()<0 || f.tellg()>8*1024*1024)
        throw runtime_error("Cannot read shader: "+path.u8string());
    string s(size_t(f.tellg()),'\0');
    f.seekg(0);
    if (!f.read(s.data(),streamsize(s.size()))) throw runtime_error("Read error: "+path.u8string());
    if (s.compare(0,3,"\xEF\xBB\xBF")==0) s.erase(0,3);
    return s;
}
fs::path relativeTo(const fs::path& file, const string& path) {
    return (file.parent_path()/fs::u8path(path)).lexically_normal();
}
struct Preset {
    Settings keys;
    map<string,fs::path> origin;
    void read(const fs::path& file,int depth=0) {
        if(depth>12) throw runtime_error("Preset #reference loop");
        istringstream in(readText(file));
        string ln;
        while(getline(in,ln)) {
            ln=trim(ln);
            if (ln.rfind("#reference",0)==0) {
                read(relativeTo(file,unquote(ln.substr(10))),depth+1);
                continue;
            }
            auto p=ln.find('=');
            if(ln.empty() || ln[0]=='#' || p==string::npos) continue;
            string k=trim(ln.substr(0,p));
            keys[k]=unquote(ln.substr(p+1));
            origin[k]=file;
        }
    }
    fs::path path(const string &key) {
        if(keys[key].empty()) throw runtime_error("Missing preset entry: "+key);
        return relativeTo(origin[key],keys[key]);
    }
};

struct Image {
    GLuint id=0;
    int w=0,h=0;
    void bind() const { glBindTexture(GL_TEXTURE_2D,id); }
    void clear() { if(id) glDeleteTextures(1,&id); *this=Image(); }
    void filter(bool linear, GLenum wrap, bool mip=false) const {
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,mip ?
            (linear?GL_LINEAR_MIPMAP_LINEAR:GL_NEAREST_MIPMAP_NEAREST) : (linear?GL_LINEAR:GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap);
    }
    bool ensure(int width,int height,GLint format) {
        if(width==w && height==h && id) { bind(); return false; }
        if(!id) glGenTextures(1,&id);
        bind(); w=width; h=height;
        filter(false,packedPixels ? GL_CLAMP_TO_EDGE : GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        return true;
    }
};
GLenum wrapping(const string &mode) {
    if(mode=="repeat") return GL_REPEAT;
    if(mode=="mirrored_repeat") return GL_MIRRORED_REPEAT;
    if(mode=="clamp_to_border") return GL_CLAMP_TO_BORDER;
    return GL_CLAMP_TO_EDGE;
}
struct Axis {
    string mode;
    float scale=1;
    int pixels(int src, int view) const {
        const int base=mode=="absolute"?1:mode=="viewport"?view:src;
        return int(clamp(float(base)*scale+0.5f,1.f,float(maxDim)));
    }
};
struct Loc { GLint slot; GLenum type; string name; int param=-1; };
struct Pass {
    GLuint program=0;
    Image target;
    string alias;
    GLint format=GL_RGBA8;
    GLenum wrap=GL_CLAMP_TO_EDGE;
    bool linear=false,mipmap=false;
    int frameMod=0;
    Axis x,y;
    vector<Loc> uniforms,attributes;
};
struct Chain {
    vector<Pass> passes;
    map<string,Image> luts;
    vector<Param> parameters;
    map<string,int> index;
    int feedback=-1,history=0;
    Image back;
    vector<Image> previous;
    uint32_t frame=0;
    unique_ptr<Slang> slang;
    ~Chain() {
        if(slang) slang->reset();
        for(auto &p:passes) { if(p.program) DeleteProgram(p.program); p.target.clear(); }
        for(auto &i:luts) i.second.clear();
        for(auto &i:previous) i.clear();
        back.clear();
    }
};
unique_ptr<Chain> chain;
Image input;
vector<unsigned char> converted;

void expand(const fs::path& file,string& src,string& version, Chain& graph, const Settings& settings, int depth=0) {
    if(depth>20) throw runtime_error("Shader #include loop: "+file.u8string());
    istringstream f(readText(file));
    string ln;
    while(getline(f,ln)) {
        auto line=trim(ln);
        if(line.rfind("#include",0)==0) {
            auto child=unquote(line.substr(8));
            if(child.size()>1 && child[0]=='<' && child.back()=='>') child=child.substr(1,child.size()-2);
            expand(relativeTo(file,child),src,version,graph,settings,depth+1);
        } else if (line.rfind("#version",0)==0) {
            version=line;
            if(line=="#version 100") version="#version 120";
            if(line.find(" es")!=string::npos) version="#version 330";
        } else if(line.rfind("#pragma parameter",0)==0) {
            istringstream stream(line.substr(17));
            stream.imbue(locale::classic());
            Param p={};
            if((stream>>p.id>>quoted(p.label)>>p.value>>p.min>>p.max) && p.max>p.min && !graph.index.count(p.id)) {
                if(!(stream>>p.step) || p.step<=0) p.step=(p.max-p.min)/100;
                auto it=settings.find(p.id);
                if(it!=settings.end()) p.value=clamp(number(it->second,p.value),p.min,p.max);
                graph.index[p.id]=int(graph.parameters.size());
                graph.parameters.push_back(p);
            }
        } else {
            src+=ln; src+='\n';
            if(src.size()>12*1024*1024) throw runtime_error("Expanded GLSL exceeds limit");
        }
    }
}

string info(GLuint obj,bool shader) {
    char msg[8192]={};
    if(shader) GetShaderInfoLog(obj,sizeof(msg)-1,nullptr,msg);
    else GetProgramInfoLog(obj,sizeof(msg)-1,nullptr,msg);
    return msg;
}
void compile(Pass& pass,const string &version,const string &source,const string &defs) {
    pass.program=CreateProgram();
    for(auto stage:{GL_VERTEX_SHADER,GL_FRAGMENT_SHADER}) {
        string code=version+"\n#define PARAMETER_UNIFORM 1\n#define "+
            (stage==GL_VERTEX_SHADER?"VERTEX":"FRAGMENT")+" 1\n"+defs+source;
        const char *text=code.c_str();
        GLuint obj=CreateShader(stage);
        ShaderSource(obj,1,&text,nullptr);
        CompileShader(obj);
        int ok=0; GetShaderiv(obj,GL_COMPILE_STATUS,&ok);
        if(!ok) {
            auto report=info(obj,true);
            DeleteShader(obj);
            throw runtime_error((stage==GL_VERTEX_SHADER?"vertex: ":"fragment: ")+report);
        }
        AttachShader(pass.program,obj); DeleteShader(obj);
    }
    BindAttribLocation(pass.program,0,"VertexCoord");
    LinkProgram(pass.program);
    int ok=0; GetProgramiv(pass.program,GL_LINK_STATUS,&ok);
    if(!ok) throw runtime_error("link: "+info(pass.program,false));
}
int prevIndex(const string &name) {
    if(name.size()<5 || name.compare(0,4,"Prev")) return -1;
    return name[4]>='1' && name[4]<='7' ? name[4]-'0' : 0;
}
void locations(Chain& graph,Pass& pass) {
    int count=0,units=0;
    for(bool attr:{true,false}) {
        GetProgramiv(pass.program,attr?GL_ACTIVE_ATTRIBUTES:GL_ACTIVE_UNIFORMS,&count);
        for(int i=0;i<count;++i) {
            char key[320]={};
            GLenum type; GLint size;
            (attr?GetActiveAttrib:GetActiveUniform)(pass.program,i,sizeof(key)-1,nullptr,&size,&type,key);
            GLint location=(attr?GetAttribLocation:GetUniformLocation)(pass.program,key);
            if(location<0) continue;
            Loc loc{location,type,key};
            if(attr) {pass.attributes.push_back(loc); continue;}
            if(type==GL_SAMPLER_2D && ++units>maxUnits) throw runtime_error("Too many texture inputs");
            graph.history=max(graph.history,prevIndex(key)+1);
            auto p=graph.index.find(key);
            if(p!=graph.index.end()) loc.param=p->second;
            pass.uniforms.push_back(loc);
        }
    }
}

template<class T> struct Interface {
    T* ptr=nullptr;
    ~Interface(){if(ptr) ptr->Release();}
    T* operator->() const {return ptr;}
};
void loadLut(Preset& preset,Image& image, const string &name) {
    auto file=preset.path(name);
    struct InitializeCOM {
        HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        ~InitializeCOM() { if(SUCCEEDED(result)) CoUninitialize(); }
    } initialized;
    Interface<IWICImagingFactory> factory;
    Interface<IWICBitmapDecoder> decoder;
    Interface<IWICBitmapFrameDecode> frame;
    Interface<IWICFormatConverter> cvt;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory,(void**)&factory.ptr)) ||
       FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,
                       WICDecodeMetadataCacheOnLoad,&decoder.ptr)) ||
       FAILED(decoder->GetFrame(0,&frame.ptr)) ||
       FAILED(frame->GetSize(&w,&h)) || !w || !h || w>8192 || h>8192 ||
       w>UINT(maxDim) || h>UINT(maxDim) ||
       FAILED(factory->CreateFormatConverter(&cvt.ptr)) ||
       FAILED(cvt->Initialize(frame.ptr,GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,
                              nullptr,0,WICBitmapPaletteTypeCustom)))
        throw runtime_error("Cannot open LUT: "+file.u8string());
    vector<BYTE> pixels(w*h*4);
    if(FAILED(cvt->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data())))
        throw runtime_error("Cannot decode LUT: "+file.u8string());
    image.ensure(w,h,GL_RGBA8);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    bool mip=flag(preset.keys[name+"_mipmap"]);
    if(mip) GenerateMipmap(GL_TEXTURE_2D);
    image.filter(flag(preset.keys[name+"_linear"]),wrapping(preset.keys[name+"_wrap_mode"]),mip);
}

void loadPasses(Chain &graph,const fs::path& file) {
    Preset preset;
    auto &s=preset.keys;
    if(lower(file.extension().u8string())==".glsl") {
        s["shaders"]="1"; s["shader0"]=file.u8string();
        preset.origin["shader0"]=file;
    } else preset.read(file);
    int n=int(number(s["shaders"],0));
    if(n<1 || n>64) throw runtime_error("GLSLP requires 1 to 64 passes");
    graph.feedback=int(number(s["feedback_pass"],-1));
    if(graph.feedback>=n) throw runtime_error("Invalid feedback_pass");
    istringstream lut(s["textures"]);
    string name;
    while(getline(lut,name,';')) if(!(name=trim(name)).empty()) loadLut(preset,graph.luts[name],name);
    string defines;
    graph.passes.resize(n);
    for(int i=0;i<n;++i) {
        auto &p=graph.passes[i];
        const auto k=to_string(i);
        p.alias=s["alias"+k];
        p.linear=flag(s["filter_linear"+k]);
        p.mipmap=flag(s["mipmap_input"+k]);
        p.wrap=wrapping(s["wrap_mode"+k]);
        if(flag(s["float_framebuffer"+k])) p.format=GL_RGBA16F;
        if(flag(s["srgb_framebuffer"+k])) {
            if(!srgbSupport) throw runtime_error("sRGB framebuffer unavailable");
            p.format=GL_SRGB8_ALPHA8;
        }
        p.frameMod=int(number(s["frame_count_mod"+k],0));
        auto axis=[&](const string &suffix) {
            string mode=s["scale_type"+suffix+k];
            if(mode.empty()) mode=s["scale_type"+k];
            if(mode.empty()) mode=(i+1==n)?"viewport":"source";
            return Axis{mode,number(s["scale"+suffix+k],number(s["scale"+k],1))};
        };
        p.x=axis("_x"); p.y=axis("_y");
        auto path=preset.path("shader"+k);
        try {
            string version="#version 120",body;
            expand(path,body,version,graph,s);
            compile(p,version,body,defines);
            locations(graph,p);
        } catch(const exception& error) {
            throw runtime_error("Pass "+k+" ("+path.filename().u8string()+"): "+error.what());
        }
        if(!p.alias.empty()) defines+="#define "+p.alias+"_ALIAS 1\n";
    }
    graph.previous.resize(graph.history);
}

void cleanGL() {
    if(shaders) {
        UseProgram(0);
        if(BindVertexArray) BindVertexArray(0);
        BindBuffer(GL_ARRAY_BUFFER,0);
        BindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        BindFramebuffer(GL_FRAMEBUFFER,0);
        ActiveTexture(GL_TEXTURE0);
        if(BindSampler) BindSampler(0,0);
        if(srgbSupport) glDisable(GL_FRAMEBUFFER_SRGB);
    }
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DITHER);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glDrawBuffer(GL_BACK);
    glClearColor(0,0,0,1);
}

void upload(const uint16_t *pixels,int w,int h) {
    // The Windows software GL 1.1 implementation only accepts power-of-two
    // textures. Keep padding out of the visible rectangle in nearest mode.
    auto extent=[](int n) {
        if(packedPixels) return n;
        int limit=1;
        while(limit<n) limit*=2;
        return limit;
    };
    input.ensure(extent(w),extent(h),GL_RGBA8);
    input.filter(false,packedPixels ? GL_CLAMP_TO_EDGE : GL_CLAMP);
    if(packedPixels) {
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,pixels);
    } else {
        converted.resize(size_t(w)*h*4);
        for(int j=0;j<w*h;++j) {
            unsigned v=pixels[j];
            converted[j*4]=(v>>11)*255/31;
            converted[j*4+1]=((v>>5)&63)*255/63;
            converted[j*4+2]=(v&31)*255/31;
            converted[j*4+3]=255;
        }
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,converted.data());
    }
}
void screen(const Image& img, int left,int bottom,int w,int h,float u=1,float v=1) {
    cleanGL();
    glViewport(left,bottom,w,h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glMatrixMode(GL_TEXTURE); glLoadIdentity();
    glEnable(GL_TEXTURE_2D);
    img.bind();
    img.filter(false,packedPixels ? GL_CLAMP_TO_EDGE : GL_CLAMP);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    // All off-screen passes retain row 0 at texture coordinate 0.
    // Invert once here when presenting to the bottom-up window.
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0,v); glVertex2f(-1,-1);
    glTexCoord2f(u,v); glVertex2f( 1,-1);
    glTexCoord2f(0,0); glVertex2f(-1, 1);
    glTexCoord2f(u,0); glVertex2f( 1, 1);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}
void attach(Image &img) {
    FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,img.id,0);
    if(CheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw runtime_error("GLSL framebuffer allocation failed");
}
void transparent(Image &img) {
    attach(img);
    glClearColor(0,0,0,0);
    glClear(GL_COLOR_BUFFER_BIT);
}
const Image& texture(Chain& graph,int i, const string &key, const Image &src) {
    auto lut=graph.luts.find(key);
    if(lut!=graph.luts.end()) return lut->second;
    if(key=="Orig" || key=="Original" || key=="KoOriginal") return input;
    if(key=="Feedback" && graph.feedback>=0) return graph.back;
    int pi=prevIndex(key);
    if(pi>=0 && pi<graph.history) return graph.previous[pi];
    for(int j=0;j<i;++j)
        if((!key.empty() && graph.passes[j].alias==key)
          || key=="Pass"+to_string(j+1) || key=="PassPrev"+to_string(i-j))
            return graph.passes[j].target;
    if(key=="PassPrev"+to_string(i+1)) return input;
    return src;
}
string baseName(string name) {
    for(const char *suffix:{"TextureSize","InputSize","Texture","Size"}) {
        size_t n=strlen(suffix);
        if(name.size()>=n && name.compare(name.size()-n,n,suffix)==0)
            return name.substr(0,name.size()-n);
    }
    return name;
}
constexpr float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
constexpr float positions[]={-1,-1, 1,-1, -1,1, 1,1};
constexpr float uv[]={0,0, 1,0, 0,1, 1,1};
constexpr float colors[]={1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1};

void draw(Chain& graph,int i, const Image& src,int vw,int vh) {
    auto &pass=graph.passes[i];
    auto &dst=pass.target;
    int w=pass.x.pixels(src.w,vw), h=pass.y.pixels(src.h,vh);
    ActiveTexture(GL_TEXTURE0);
    if(i==graph.feedback && graph.back.ensure(w,h,pass.format)) transparent(graph.back);
    dst.ensure(w,h,pass.format);
    attach(dst);
    glViewport(0,0,w,h);
    if(srgbSupport) {
        if(pass.format==GL_SRGB8_ALPHA8) glEnable(GL_FRAMEBUFFER_SRGB);
        else glDisable(GL_FRAMEBUFFER_SRGB);
    }
    src.bind();
    if(pass.mipmap) GenerateMipmap(GL_TEXTURE_2D);
    src.filter(pass.linear,pass.wrap,pass.mipmap);
    UseProgram(pass.program);
    int unit=0;
    for(auto &loc:pass.uniforms) {
        const string &name=loc.name;
        GLint pos=loc.slot;
        if(loc.type==GL_SAMPLER_2D) {
            auto lut=graph.luts.find(name);
            const auto &img=lut!=graph.luts.end()?lut->second:texture(graph,i,baseName(name),src);
            ActiveTexture(GL_TEXTURE0+unit);
            if(BindSampler) BindSampler(unit,0);
            img.bind();
            Uniform1i(pos,unit++);
        } else if(loc.type==GL_FLOAT_MAT4) {
            UniformMatrix4fv(pos,1,GL_FALSE,identity);
        } else if(loc.type==GL_FLOAT_VEC2 || loc.type==GL_FLOAT_VEC4) {
            const string key=baseName(name);
            auto &img=(key=="Output" || key=="KoOutput")?dst:texture(graph,i,key,src);
            float x=float(img.w),y=float(img.h);
            if(key=="FinalViewport" || key=="Viewport") {x=float(vw); y=float(vh);}
            if(loc.type==GL_FLOAT_VEC2) Uniform2f(pos,x,y); else Uniform4f(pos,x,y,1/x,1/y);
        } else {
            float v;
            if(loc.param>=0) {
                const Param &p=graph.parameters.at(loc.param);
                v=clamp(p.value,p.min,p.max);
            } else if(name=="FrameCount") v=float(pass.frameMod>0?graph.frame%pass.frameMod:graph.frame);
            else if(name=="FrameDirection") v=1;
            else if(name=="OriginalAspect" || name=="OriginalAspectRotated") v=float(vw)/vh;
            else continue;
            if(loc.type==GL_FLOAT) Uniform1f(pos,v);
            else if(loc.type==GL_INT || loc.type==GL_BOOL) Uniform1i(pos,int(v));
        }
    }
    bool legacy=pass.attributes.empty();
    if(legacy) {
        glEnableClientState(GL_VERTEX_ARRAY); glVertexPointer(2,GL_FLOAT,0,positions);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY); glTexCoordPointer(2,GL_FLOAT,0,uv);
    }
    for(auto &a:pass.attributes) {
        bool vertex=a.name=="VertexCoord" || a.name=="Position" || a.name=="a_position";
        bool color=a.name=="COLOR" || a.name=="Color";
        EnableVertexAttribArray(a.slot);
        VertexAttribPointer(a.slot,color?4:2,GL_FLOAT,GL_FALSE,0,vertex?positions:color?colors:uv);
    }
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    for(auto &a:pass.attributes) DisableVertexAttribArray(a.slot);
    if(legacy) { glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_VERTEX_ARRAY); }
}

void present(Chain &graph,int x,int y,int w,int h) {
    if(graph.slang) {
        input.bind();
        GenerateMipmap(GL_TEXTURE_2D);
        auto& controls=graph.slang->params();
        for(size_t n=0;n<controls.size() && n<graph.parameters.size();++n)
            controls[n].value=graph.parameters[n].value;
        wstring error;
        if(!graph.slang->render(input.id,input.w,input.h,0,x,y,w,h,error))
            throw runtime_error(fs::path(error).u8string());
        return;
    }
    if(graph.passes.empty()) {screen(input,x,y,w,h);return;}
    BindFramebuffer(GL_FRAMEBUFFER,fbo);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    for(auto &prev:graph.previous)
        if(prev.ensure(input.w,input.h,GL_RGBA8)) transparent(prev);
    const Image *src=&input;
    for(size_t i=0;i<graph.passes.size();++i) {
        draw(graph,int(i),*src,w,h);
        src=&graph.passes[i].target;
    }
    screen(*src,x,y,w,h);
    if(graph.feedback>=0) swap(graph.back,graph.passes[graph.feedback].target);
    for(auto &prev:graph.previous) swap(input,prev);
    ++graph.frame;
}

bool current() {
    return context && (wglGetCurrentContext()==context || wglMakeCurrent(dc,context));
}
} // namespace

bool init(HWND hwnd) {
    close();
    window=hwnd;
    dc=GetDC(window);
    if(!dc) return false;
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize=sizeof(pfd);
    pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
    pfd.iPixelType=PFD_TYPE_RGBA;
    pfd.cColorBits=32;
    pfd.iLayerType=PFD_MAIN_PLANE;
    if(!GetPixelFormat(dc)) {
        int pixelFormat=ChoosePixelFormat(dc,&pfd);
        if(!pixelFormat || !SetPixelFormat(dc,pixelFormat,&pfd)) {close();return false;}
    }
    // A compatibility context keeps raw nearest presentation available on GL 1.1.
    context=wglCreateContext(dc);
    if(!current()) {close();return false;}
    const auto version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
    int major=0,minor=0;
    if(version) sscanf(version,"%d.%d",&major,&minor);
    packedPixels=major>1 || (major==1 && minor>=2);
    srgbSupport=major>=3;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxDim);
    shaders=major>=2 && bindGL();
    if(auto interval=proc<BOOL (WINAPI *)(int)>("wglSwapIntervalEXT")) interval(0);
    cleanGL();
    return true;
}

bool load(const std::wstring& file, std::string& error) {
    error.clear();
    if(!current()) {error="No current WGL context";return false;}
    cleanGL();
    if(file.empty()) {chain.reset();return true;}
    if(!shaders) {error="OpenGL shader and framebuffer support is required";return false;}
    try {
        auto candidate=make_unique<Chain>();
        auto path=fs::absolute(fs::path(file));
        auto ext=lower(path.extension().u8string());
        if(ext==".slang" || ext==".slangp") {
            if(!proc<PFNGLTEXSTORAGE2DPROC>("glTexStorage2D"))
                throw runtime_error("Slang requires OpenGL texture storage (GL 4.2 or ARB_texture_storage)");
            candidate->slang=make_unique<Slang>();
            wstring text;
            if(!candidate->slang->load(file,text)) throw runtime_error(fs::path(text).u8string());
            for(auto &p:candidate->slang->params())
                candidate->parameters.push_back({p.name,p.description,p.value,p.min,p.max,p.step});
        } else {
            loadPasses(*candidate,path);
        }
        chain=std::move(candidate);
        return true;
    } catch(const std::exception& ex) {
        error=ex.what();
        cleanGL();
        return false;
    }
}

std::vector<Param>& params() {
    static vector<Param> empty;
    if(chain) return chain->parameters;
    empty.clear(); return empty;
}

void render(const uint16_t* pixels,int w,int h,int vw,int vh) {
    if(!pixels || w<=0 || h<=0 || w>maxDim || h>maxDim || vw<=0 || vh<=0 || !current()) return;
    cleanGL();
    glClear(GL_COLOR_BUFFER_BIT);
    const bool gg=w==160 && h==144;
    int a=gg?10:4,b=gg?9:3;
    int ow=min(vw,max(1,(vh*a+b/2)/b)),oh=min(vh,max(1,(vw*b+a/2)/a));
    int x=(vw-ow)/2,y=(vh-oh)/2;
    upload(pixels,w,h);
    try {
        if(chain) present(*chain,x,y,ow,oh);
        else screen(input,x,y,ow,oh,float(w)/input.w,float(h)/input.h);
    } catch(const std::exception &e) {
        OutputDebugStringA(e.what());
        screen(input,x,y,ow,oh);
    }
    if(shaders) BindFramebuffer(GL_FRAMEBUFFER,0);
    ::GX_BeforeSwap(vw,vh);
    SwapBuffers(dc);
}

void close() {
    if(context) {
        if(current()) {
            cleanGL();
            chain.reset();
            input.clear();
            if(fbo) DeleteFramebuffers(1,&fbo);
            wglMakeCurrent(nullptr,nullptr);
        }
        wglDeleteContext(context);
    }
    if(dc && window) ReleaseDC(window,dc);
    fbo=0;
    shaders=false;
    dc=nullptr; context=nullptr; window=nullptr;
}
} // namespace Shader
