// Measuring aid, off by default: adb shell setprop debug.hsa.prof 1 (time per render target) or 2 (time per shader program, sources to files/prof).
// 3 = where the render thread waits (no glFinish). debug.hsa.x: 1 = tiny picture (shows the cost without pixels), read at start: 16 = no trilinear filter, 32 = ground without reflection.
// glFinish after every step makes the frame slower, only the shares count.
#pragma once
#include <sys/system_properties.h>
#include <sys/stat.h>
#include <algorithm>
#include <set>
struct ProfE{double t;int draws;long verts;int w,h;};
static int profOn,profFrames;static long profThread;static GLuint profFB,profProg;static int profW,profH;static double profT0;static std::map<unsigned,ProfE>profAcc;
long g_waitThread;double g_waitMs;int g_waits;
static double profMs(){timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static int profX;static double profC[10];static int profN[10];
static bool profMine(){return profOn&&profThread==(long)pthread_self();}
struct ProfT{double t;int k;ProfT(int k):t(profOn==3&&profMine()?profMs():0),k(k){}~ProfT(){if(t){profC[k]+=profMs()-t;profN[k]++;}}};
static int profProp(const char*n){char b[PROP_VALUE_MAX]="";__system_property_get(n,b);return atoi(b);}
static double profCpu(){timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static void profPass(GLuint next){if(!profMine())return;if(profOn==1){glFinish();double t=profMs();auto&e=profAcc[profFB];e.t+=t-profT0;if(profW>e.w){e.w=profW;e.h=profH;}profT0=t;}profFB=next;}
static void profBefore(){if(profOn==2&&profMine()){glFinish();profT0=profMs();}}
static void profDraw(int n){if(!profMine())return;auto&e=profAcc[profOn==1?profFB:profProg];e.draws++;e.verts+=n;if(profOn==2){glFinish();e.t+=profMs()-profT0;e.w=profW;e.h=profH;}}
static void profDump(GLuint p){std::string d=g_docs+"/../prof";mkdir(d.c_str(),0777);GLuint sh[4];GLsizei n=0;glGetAttachedShaders(p,4,&n,sh);for(int i=0;i<n;i++){GLint ty=0,l=0;glGetShaderiv(sh[i],GL_SHADER_TYPE,&ty);glGetShaderiv(sh[i],GL_SHADER_SOURCE_LENGTH,&l);std::string b(l+1,0);glGetShaderSource(sh[i],l+1,nullptr,&b[0]);char f[32];snprintf(f,32,"/%u.%s",p,ty==GL_VERTEX_SHADER?"vs":"fs");if(FILE*o=fopen((d+f).c_str(),"wb")){fwrite(b.data(),1,strlen(b.c_str()),o);fclose(o);}}}
// 4 = samples: where in the game code the render thread stands (call site, also while it waits inside the driver)
#include <signal.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <unistd.h>
extern uptr g_text0,g_text1,g_slide;
static volatile int profTid,profSn;static uptr profS[1024][3];
static void profSig(int,siginfo_t*,void*u){int n=profSn;if(n>=1024)return;auto&c=((ucontext_t*)u)->uc_mcontext;
#ifdef __aarch64__
 uptr pc=c.pc,lr=c.regs[30],sp=c.sp;
#else
 uptr pc=c.arm_pc,lr=c.arm_lr,sp=c.arm_sp;
#endif
 auto in=[](uptr a){return a>=g_text0&&a<g_text1;};uptr*o=profS[n];o[0]=pc;o[1]=o[2]=0;int k=1;if(in(pc)){o[k++]=pc;}else if(in(lr))o[k++]=lr;for(uptr*q=(uptr*)sp;k<3&&q<(uptr*)sp+500&&((uptr)q>>12)<((sp+0x3000)>>12);q++)if(in(*q))o[k++]=*q;profSn=n+1;}
static void*profSampler(void*){for(;;){usleep(3000);if(profOn==4&&profTid)syscall(__NR_tgkill,getpid(),profTid,SIGPROF);}return nullptr;}
static void profSamples(){std::map<std::pair<uptr,uptr>,int>h;std::map<uptr,int>m;int n=profSn;for(int i=0;i<n;i++){h[{profS[i][1],profS[i][2]}]++;Dl_info d;if(profS[i][0]<g_text0||profS[i][0]>=g_text1)m[dladdr((void*)profS[i][0],&d)?(uptr)d.dli_fbase:0]++;else m[1]++;}
 std::vector<std::pair<int,std::pair<uptr,uptr>>>v;for(auto&x:h)v.push_back({x.second,x.first});std::sort(v.rbegin(),v.rend());LOG("prof4 %d samples",n);for(auto&x:m){Dl_info d;LOG("prof4 %3d%% in %s",x.second*100/(n?n:1),x.first==1?"game code":x.first&&dladdr((void*)x.first,&d)&&d.dli_fname?d.dli_fname:"kernel or unknown");}
 for(size_t i=0;i<v.size()&&i<14;i++)LOG("prof4 %3d%% img %lx < %lx",v[i].first*100/(n?n:1),(long)(v[i].second.first?v[i].second.first-g_slide:0),(long)(v[i].second.second?v[i].second.second-g_slide:0));}
static void profPresent(){static bool st;if(profOn==4&&!st){st=true;profTid=syscall(__NR_gettid);struct sigaction a;memset(&a,0,sizeof a);a.sa_sigaction=profSig;a.sa_flags=SA_SIGINFO|SA_RESTART;sigaction(SIGPROF,&a,nullptr);pthread_t t;pthread_create(&t,nullptr,profSampler,nullptr);}static double last;static std::set<unsigned>seen;profThread=(long)pthread_self();if(profOn){profPass(profFB);profFrames++;}double t=profMs();if(t-last<3000)return;last=t;if(profOn==4&&profSn){int k=profOn;profOn=0;profSamples();profOn=k;}profSn=0;
 if(profOn&&profOn<3&&profFrames){std::vector<std::pair<unsigned,ProfE>>v(profAcc.begin(),profAcc.end());std::sort(v.begin(),v.end(),[](const std::pair<unsigned,ProfE>&a,const std::pair<unsigned,ProfE>&b){return a.second.t>b.second.t;});double f=profFrames;
  for(size_t i=0;i<v.size()&&i<12;i++){auto&e=v[i].second;LOG("prof%d %s %u: %.1f ms, %.1f draws, %.0f vertices, %dx%d",profOn,profOn==1?"target":"program",v[i].first,e.t/f,e.draws/f,e.verts/f,e.w,e.h);if(profOn==2&&i<8&&seen.insert(v[i].first).second)profDump(v[i].first);}}
 static double cpu;double c=profCpu();if(profOn==3&&profFrames){double f=profFrames;static const char*nm[10]={"swap","upload","fence","draw","clear","get","finish","flush","error","status"};std::string o;char q[60];for(int i=0;i<10;i++)if(profN[i]){snprintf(q,60," %s %.1f ms/%.1fx",nm[i],profC[i]/f,profN[i]/f);o+=q;}LOG("prof3 cpu %.1f ms%s wait %.1f ms/%.1fx",(c-cpu)/f,o.c_str(),g_waitMs/f,g_waits/f);}g_waitMs=0;g_waits=0;g_waitThread=profThread;cpu=c;memset(profC,0,sizeof profC);memset(profN,0,sizeof profN);
 profX=profProp("debug.hsa.x");profOn=profProp("debug.hsa.prof");profAcc.clear();profFrames=0;profT0=profMs();}
