#pragma once
#include "player.h"
#include <GL/gl.h>
static fs::path pendingShot;
static bool bmpWrite(fs::path path,int w,int h,const uint8_t* data){
 BITMAPFILEHEADER head={};BITMAPINFOHEADER info={};
 head.bfType=0x4d42;head.bfOffBits=sizeof head+sizeof info;
 info.biSize=sizeof info;info.biWidth=w;info.biHeight=h;info.biPlanes=1;info.biBitCount=24;
 info.biSizeImage=((w*3+3)&~3)*h;head.bfSize=head.bfOffBits+info.biSizeImage;
 ofstream f(path,ios::binary);f.write((char*)&head,sizeof head);f.write((char*)&info,sizeof info);
 f.write((char*)data,info.biSizeImage);return !!f;
}
void GX_BeforeSwap(int vw,int vh){
 if(pendingShot.empty()||vw<=0||vh<=0)return;
 vector<uint8_t>b(((vw*3+3)&~3)*vh);
 glReadBuffer(GL_BACK);glPixelStorei(GL_PACK_ALIGNMENT,4);glReadPixels(0,0,vw,vh,0x80E0,GL_UNSIGNED_BYTE,b.data());
 bmpWrite(pendingShot,vw,vh,b.data());pendingShot.clear();
}
static bool savePixels(fs::path path,const uint16_t* pixels,int w,int h){
 if(!pixels||w<=0||h<=0)return false;
 int pitch=(w*3+3)&~3;Bytes v(pitch*h);
 for(int j=0;j<h;++j)for(int i=0;i<w;++i){
  auto k=pixels[j*w+i];auto dst=v.data()+(h-j-1)*pitch+i*3;
  dst[0]=(k&31)*255/31;dst[1]=((k>>5)&63)*255/63;dst[2]=(k>>11)*255/31;
 }
 return bmpWrite(path,w,h,v.data());
}
static bool saveFrame(fs::path path){return !frame.empty()&&savePixels(path,frame.data(),fw,fh);}
static void directories(){
 error_code ec;
 for(auto n:{L"saves",L"states",L"cache",L"screenshots",L"bios"})fs::create_directories(local/n,ec);
 ini=local/L"GXKO.ini";
 saveDir=utf((local/L"saves").wstring());sysDir=utf((local/L"bios").wstring());
}
static bool testCore(fs::path file,wstring scenario){
 test=mute=quiet=true;
 if(!startGame(file)){logMsg("ERROR %s\n",utf(lastError).c_str());return false;}
 bool good=true;
 for(int i=1;i<=480;i++){
  pad[0]=(i<=41&&scenario==L"third")?256:0;
  if(scenario==L"press"&&i>=36&&i%36<4)pad[0]|=256;
  nextFrame(true);
  if(i==70||i==100||i==180||i==260||i==360||i==440||i==480){
   logMsg("frame %d %dx%d\n",i,fw,fh);
   good&=saveFrame(local/(to_wstring(i)+L".bmp"));
  }
 }
 bool rew=backFrame();logMsg("rewind %d\n",rew);
 good&=rew;
 if(good){
  auto before=frame;auto sav=saveSlot();nextFrame(false);auto ref=frame;
  bool restored=loadSlot();
  if(restored)nextFrame(false);
  logMsg("save %d load %d frame_equal %d\n",sav,restored,ref==frame);
  good&=sav&&restored;
 }
 bool ram=flushSave();
 logMsg("sram write %d\n",ram);
 if(saveSize&&!lastSave.empty()&&fs::exists(sramPath)){
  auto expected=lastSave;
  bool reopen=startGame(file)&&lastSave==expected;
  logMsg("sram reopen %d\n",reopen);good&=reopen;
  if(reopen){for(int i=0;i<180;i++)nextFrame(false);saveFrame(local/L"reopened.bmp");}
 }
 return good&&ram;
}
