// Entry points from Java, game thread, crash log.
#include "hsa.h"
#include <jni.h>
#include <pthread.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/stat.h>
#include <android/native_window_jni.h>
volatile bool g_quit,g_paused;extern int g_memMB;extern std::string g_lang,g_country;
void later(double s,std::function<void()>f);double nowSec();void touchEvent(int id,int phase,float x,float y);void padConnected(bool on);void padPause();void appEvent(int e);void glWindowChanged(ANativeWindow*w);void audioPause(bool p);
static struct sigaction old[32];
static void onSig(int s,siginfo_t*i,void*c){ucontext_t*u=(ucontext_t*)c;LOG("SIGNAL %d addr %p thread %d",s,i->si_addr,gettid());
#ifdef __aarch64__
 auto&m=u->uc_mcontext;for(int k=0;k<28;k+=4)LOG("x%-2d %016llx %016llx %016llx %016llx",k,m.regs[k],m.regs[k+1],m.regs[k+2],m.regs[k+3]);backtraceLog(m.pc,m.regs[30],m.sp);
#else
 auto&m=u->uc_mcontext;LOG("r0 %08lx r1 %08lx r2 %08lx r3 %08lx r4 %08lx r5 %08lx r6 %08lx",m.arm_r0,m.arm_r1,m.arm_r2,m.arm_r3,m.arm_r4,m.arm_r5,m.arm_r6);LOG("r7 %08lx r8 %08lx r9 %08lx r10 %08lx r11 %08lx r12 %08lx sp %08lx",m.arm_r7,m.arm_r8,m.arm_r9,m.arm_r10,m.arm_fp,m.arm_ip,m.arm_sp);backtraceLog(m.arm_pc,m.arm_lr,m.arm_sp);
#endif
 {uptr*r=(uptr*)&u->uc_mcontext;extern std::string memAt(uptr);
#ifdef __aarch64__
 LOG("x19 -> %s",memAt(u->uc_mcontext.regs[19]).c_str());
#else
 LOG("r4 -> %s",memAt(u->uc_mcontext.arm_r4).c_str());
#endif
 }sigaction(s,&old[s],nullptr);}
std::string memAt(uptr a){int fd[2];if(pipe(fd))return"";uptr b[12]={};std::string r;if(write(fd[1],(void*)a,sizeof b)==(ssize_t)sizeof b&&read(fd[0],b,sizeof b)>0)for(uptr v:b){char t[40];if(v>=g_base&&v<g_end)snprintf(t,40,"img:%lx ",(unsigned long)(v-g_slide));else snprintf(t,40,"%lx ",(unsigned long)v);r+=t;}close(fd[0]);close(fd[1]);return r;}
static std::string binary;
static void inputMode(int type);void statesHook();bool homeOpen();bool testMode();void altFiles(const std::string&dir);
static void*gameThread(void*){pthread_setname_np(pthread_self(),"HSAMain");static char alt[65536];stack_t ss={};ss.ss_sp=alt;ss.ss_size=sizeof alt;sigaltstack(&ss,nullptr);struct sigaction a;memset(&a,0,sizeof a);a.sa_sigaction=onSig;a.sa_flags=SA_SIGINFO|SA_ONSTACK;for(int s:{SIGSEGV,SIGBUS,SIGILL,SIGABRT,SIGFPE,SIGTRAP})sigaction(s,&a,&old[s]);
 setupObjC();setupSys();setupApple();setupGL();setupAudio();patchData();altFiles(g_bundle.substr(0,g_bundle.rfind('/'))+"/ouya");if(!loadImage(binary.c_str()))return nullptr;statesHook();runInitialisers();initAppleLate();chdir(g_bundle.c_str());LOG("starting the game");static const char*av[]={"Game",nullptr};int r=((int(*)(int,const char**))guestEntry())(1,av);LOG("game ended %d",r);return nullptr;}
#define J(r,n) extern "C" JNIEXPORT r JNICALL Java_com_ast_halospartan_MainActivity_##n
J(void,nInit)(JNIEnv*e,jclass,jstring dir,jstring lang,jstring country,jboolean tablet,jint memMB){auto s=[&](jstring j){const char*c=e->GetStringUTFChars(j,nullptr);std::string r=c;e->ReleaseStringUTFChars(j,c);return r;};std::string d=s(dir);g_bundle=d+"/Game.app";
#ifdef __aarch64__
 const char*sv=testMode()?"/Documents64-test":"/Documents64"; // the 64-bit game cannot read a save of the 32-bit one and would replace it
#else
 const char*sv=testMode()?"/Documents-test":"/Documents";
#endif
 g_docs=d+sv;binary=g_bundle+"/Game";mkdir(g_docs.c_str(),0777);g_lang=s(lang);g_country=s(country);g_tablet=tablet;g_memMB=memMB;}
J(void,nSurface)(JNIEnv*e,jclass,jobject sf,jint w,jint h){static bool started;ANativeWindow*n=sf?ANativeWindow_fromSurface(e,sf):nullptr;if(!started){if(!n)return;started=true;g_win=n;g_w=w;g_h=h;LOG("surface %dx%d",w,h);pthread_t t;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,8<<20);pthread_create(&t,&at,gameThread,nullptr);return;}glWindowChanged(n);}
J(void,nTouch)(JNIEnv*,jclass,jint id,jint ph,jfloat x,jfloat y){inputMode(1);touchEvent(id,ph,x,y);}
// The game has complete controller support (menus, button pictures, bindings), chosen by its input type: 1 touch, 2 controller.
// On iOS it changes only when a controller is connected or removed. Here it follows the input used last.
#ifdef __aarch64__
static const uptr SET_TYPE=0x100441014,TYPE_NOW=0x100b52ef0;
#else
static const uptr SET_TYPE=0x348db1,TYPE_NOW=0x9e9088;
#endif
// The game itself goes back to touch while it starts, so its own value is compared, not the last one set here.
extern bool g_uiReady; // switching before the first screen is there would crash the game
static void inputMode(int type){static volatile bool busy;if(!g_slide||!g_uiReady||busy||*(volatile int*)(TYPE_NOW+g_slide)==type)return;busy=true;mainPost([type]{busy=false;LOG("input type %d",type);((void(*)(int))(SET_TYPE+g_slide))(type);});}
J(void,nAxes)(JNIEnv*,jclass,jfloat lx,jfloat ly,jfloat rx,jfloat ry,jfloat lt,jfloat rt){g_pad.lx=lx;g_pad.ly=ly;g_pad.rx=rx;g_pad.ry=ry;g_pad.lt=lt;g_pad.rt=rt;if(lx*lx+ly*ly>.25f||rx*rx+ry*ry>.25f||lt>.5f||rt>.5f)inputMode(2);}
J(void,nButton)(JNIEnv*,jclass,jint b,jboolean d){bool*p[]={&g_pad.a,&g_pad.b,&g_pad.x,&g_pad.y,&g_pad.l1,&g_pad.r1,&g_pad.up,&g_pad.down,&g_pad.left,&g_pad.right};if(d)inputMode(2);static double t0[14];if(b<0||b>13)return;if(b==12&&d)padPause();bool*q=b<10?p[b]:b==12?&g_pad.start:b==13?&g_pad.back:nullptr;float*f=b==10?&g_pad.lt:&g_pad.rt;
 // the game samples once per frame: a very short press stays visible for a moment
 double wait=0;if(d)t0[b]=nowSec();else wait=0.07-(nowSec()-t0[b]);auto set=[=]{if(q)*q=d;else*f=d;};if(wait>0)later(wait,set);else mainPost(set);}
J(jboolean,nHome)(JNIEnv*,jclass){return homeOpen();}
J(void,nQuiet)(JNIEnv*,jclass,jboolean on){extern bool g_quiet;g_quiet=on;}
J(void,nPad)(JNIEnv*,jclass,jboolean on){padConnected(on);}
J(void,nActive)(JNIEnv*,jclass,jboolean on){if(on)g_paused=false;appEvent(on);audioPause(!on);if(!on)usleep(100000),g_paused=true;}
