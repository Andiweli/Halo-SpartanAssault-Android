// Which screen is open: the game keeps its screens in a list, the last one is on top. Used to end the app with B in the main menu.
#include "hsa.h"
double nowSec();
// The game object is not reachable by name. One of its virtual functions runs in every frame: the table entry is replaced by "note", which keeps the object and goes on to the original.
#ifdef __aarch64__
static const uptr SLOT=0x100abb3b0,ORIGINAL=0x10000b93c;static const int LIST=0x190,TYPE=0x48,ITEM=16;
#else
static const uptr SLOT=0x996c00,ORIGINAL=0xb17d;static const int LIST=0xfc,TYPE=0x24,ITEM=8;
#endif
static const int HOME=12;
bool g_uiReady; // the first screen after the loading screens (15, 16, 18) has been there
static char*game;static volatile double homeSince;static void(*orig)(void*,void*);
template<class T>static T at(const void*p,int o){T v;memcpy(&v,(const char*)p+o,sizeof v);return v;}
static void note(void*self,void*event){game=(char*)self;orig(self,event);}
void statesHook(){uptr*s=(uptr*)(SLOT+g_slide);if(*s!=ORIGINAL+g_slide){LOG("screen list: NOT FOUND");return;}orig=(void(*)(void*,void*))*s;*s=(uptr)alignThunk(F(note));}
// once per frame in the game's thread
void statesTick(){if(!game)return;char*l=at<char*>(game,LIST);if(!l)return;const int P=sizeof(void*);char*b=at<char*>(l,P),*e=at<char*>(l,2*P);std::string t;int top=0;for(;b&&b<e;b+=ITEM){void*s=at<void*>(b,0);if(!s)continue;top=((int(*)(void*))at<uptr>(at<void*>(s,0),TYPE))(s);t+=" "+std::to_string(top);}
 static std::string last;if(t!=last){last=t;LOG("screens:%s",t.c_str());}if(top&&top!=15&&top!=16&&top!=18)g_uiReady=true;if(top!=HOME)homeSince=0;else if(!homeSince)homeSince=nowSec();}
// True when the main menu has been on top for a moment (the key press that led there does not count).
bool homeOpen(){double h=homeSince;return h&&nowSec()-h>0.4;}
