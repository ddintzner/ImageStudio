// Filter Gallery effects (IsGalleryEffects.cpp): contact sheet of all 47 on a sample (/tmp/art.ppm),
// tile check (right half alone with border() must match), slowest effect time.
// Build: clang++ -std=c++17 -O2 -fPIC -Istub <Qt6Core includes> -I../../plugins/filters/imagestudioadjustments art_check.cpp ../../plugins/filters/imagestudioadjustments/IsGalleryEffects.cpp -lQt6Core
#include "IsGalleryEffects.h"
#include <cstdio>
#include <cmath>
#include <chrono>
using namespace IsArt;
static Img sample(int W,int H,int ox=0,int oy=0){ Img im; im.resize(W,H); im.ox=ox; im.oy=oy;
 for(int y=0;y<H;++y)for(int x=0;x<W;++x){ size_t i=size_t(y)*W+x; double X=x+ox,Y=y+oy; double sky=Y/300.0;
  double r=0.4+0.4*sky, g=0.6+0.2*sky, b=0.95-0.3*sky; double d=std::hypot(X-150,Y-110); if(d<60){r=0.95;g=0.8;b=0.3;}
  if(Y>200+20*std::sin(X/30)){r=0.2+0.1*std::sin(X/7);g=0.5;b=0.2;} if(std::fabs(X-300)<20&&Y>120){r=0.5;g=0.3;b=0.2;}
  im.c[0][i]=r;im.c[1][i]=g;im.c[2][i]=b;im.c[3][i]=1;} return im;}
int main(){ const auto &E=effects(); Ctx c; int W=400,H=300; Img in=sample(W,H);
 int cols=8, rows=(E.size()+1+cols-1)/cols; int TW=W/2,TH=H/2; FILE*f=fopen("/tmp/art.ppm","wb"); std::vector<unsigned char> sheet(size_t(cols*TW)*rows*TH*3,40);
 auto blit=[&](const Img&o,int k){ int cx=(k%cols)*TW, cy=(k/cols)*TH; for(int y=0;y<TH;++y)for(int x=0;x<TW;++x){ size_t i=size_t(y*2)*W+x*2; for(int ch=0;ch<3;++ch) sheet[(size_t(cy+y)*cols*TW+cx+x)*3+ch]=(unsigned char)(255*o.c[ch][i]);}};
 blit(in,0); double worst=0; int worstk=-1;
 for(int k=0;k<E.size();++k){ Img o; auto v=defaults(E[k]); auto t=std::chrono::steady_clock::now(); apply(k,v,c,in,o); double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count(); blit(o,k+1);
  // tile check: right half alone with border
  int b=border(k,v); int x0=200-b; Img part=sample(W-x0,H,x0,0); Img po; apply(k,v,c,part,po); double md=0;
  for(int y=b;y<H-b;++y)for(int x=200;x<W-b;++x){ for(int ch=0;ch<3;++ch){ double d=std::fabs(o.c[ch][size_t(y)*W+x]-po.c[ch][size_t(y)*(W-x0)+x-x0]); md=std::max(md,d);} }
  if(md>0.02) printf("TILE MISMATCH %-18s max %.3f (border %d)\n", E[k].id.toUtf8().constData(), md, b);
  if(ms>worst){worst=ms;worstk=k;}
 }
 printf("slowest %s %.1f ms for 120k px\n", E[worstk].id.toUtf8().constData(), worst);
 fprintf(f,"P6\n%d %d\n255\n",cols*TW,rows*TH); fwrite(sheet.data(),1,sheet.size(),f); fclose(f);
 for(int k=0;k<E.size();++k) printf("%d:%s ", k+1, E[k].name.toUtf8().constData()); printf("\n");}
