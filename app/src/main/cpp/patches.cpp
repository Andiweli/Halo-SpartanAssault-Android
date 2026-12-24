// Changes to the original game: no Microsoft account, no sign-in screen and no mention of it in the main menu.
// Code is changed in memory only. The menu file is changed in the app's own copy of the game data, once.
#include "hsa.h"
#include <sys/system_properties.h>
// For tests: "setprop debug.hsa.test 1" opens all missions and uses a save folder of its own (Documents-test), the player's save stays untouched.
bool testMode(){char b[PROP_VALUE_MAX]="";__system_property_get("debug.hsa.test",b);return b[0]=='1';}
struct Patch{const char*what;std::string from,to;};
static std::string hex(const char*h){std::string r;for(;h[0]&&h[1];h+=2){char b[3]={h[0],h[1],0};r+=(char)strtol(b,nullptr,16);}return r;}
static bool apply(char*d,size_t n,const Patch&p){void*a=memmem(d,n,p.from.data(),p.from.size());
 if(!a){LOG("patch %s: %s",p.what,memmem(d,n,p.to.data(),p.to.size())?"already there":"NOT FOUND");return false;}
 if(memmem((char*)a+1,d+n-(char*)a-1,p.from.data(),p.from.size())){LOG("patch %s: not unique, left out",p.what);return false;}
 memcpy(a,p.to.data(),p.to.size());LOG("patch %s: done",p.what);return true;}
void patchCode(char*text,size_t n){
 // The callback that receives the setting "IsRememberDontSignInEnabled" (the game's own "never sign in" button) always stores "on".
#ifdef __aarch64__
 // ldr w8,[x1]; cbnz w8 -> mov w8,#1; b (to the store)
 apply(text,n,{"never sign in",hex("280040b9e8000035280440f9080140f9080140391f010071e8079f1a081005391f0c0539c0035fd6"),hex("2800805206000014280440f9080140f9080140391f010071e8079f1a081005391f0c0539c0035fd6")});
#else
 if(testMode())for(size_t o:{0x195acu,0x23cf2u}){unsigned short*c=(unsigned short*)(text+(o+g_slide-(uptr)text));if(c[0]==0x2d01&&c[1]==0xbf08){c[0]=0x42ad;LOG("test: all missions open");}} // the game's own setting "UnlockAllMissions"
 // movs r1,#1; strb.w r1,[r0,#0xac]; movs r1,#0; strb.w r1,[r0,#0xab]; bx lr
 apply(text,n,{"never sign in",hex("0a683ab9896809680978002918bf012180f8ac10002180f8ab107047"),hex("012180f8ac10002180f8ab10704700bf00bf00bf00bf00bf00bf00bf")});
#endif
}
void patchData(){std::string f=g_bundle+"/Scaleform/GFx/home.gfx";FILE*h=fopen(f.c_str(),"rb");if(!h){LOG("patch: no %s",f.c_str());return;}
 std::string d;char b[16384];size_t k;while((k=fread(b,1,sizeof b,h))>0)d.append(b,k);fclose(h);bool c=false;
 // setHeaderPanelTitle("not signed in to Xbox Live"): hide the panel instead (m_HeaderPanel.visible=false)
 c|=apply(&d[0],d.size(),{"menu headline",hex("d0305d1fd06630d1461f0229d0462e002947"),hex("d030d0665a27618501020202020202020247")});
 // setupAccountButtons(add,noSignOut,noXbox): both always true, and with touch no account panel at all
 c|=apply(&d[0],d.size(),{"account buttons",hex("d030d0d26831d0d36832d0d16833d112230000d06634120e0000d046350029d046360029100a0000d046370029d046380029"),hex("d030d0266831d0266832d0d16833d112230000d06634120e0000d046350029d046360029100a0000d046370029d046350029")});
 if(!c)return;std::string t=f+".new";h=fopen(t.c_str(),"wb");if(!h)return;bool ok=fwrite(d.data(),1,d.size(),h)==d.size();ok=!fclose(h)&&ok;if(ok&&!rename(t.c_str(),f.c_str()))LOG("menu file changed");else{remove(t.c_str());LOG("menu file could not be written");}}
