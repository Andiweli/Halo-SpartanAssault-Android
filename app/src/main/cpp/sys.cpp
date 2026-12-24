// C library, threads, Mach and dispatch replacements (Darwin struct layouts and constants).
#include "hsa.h"
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <time.h>
#include <math.h>
#include <ctype.h>
#include <wchar.h>
#include <malloc.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/mman.h>
#define A(...) alignThunk(F(+__VA_ARGS__))
#define V(...) variadic(F(+__VA_ARGS__))
// --- printf
std::string gformat(const char*f,VA va){std::string o;char b[512];while(*f){if(*f!='%'){o+=*f++;continue;}f++;if(*f=='%'){o+='%';f++;continue;}std::string s="%";int lng=0;bool z=false;while(*f&&strchr("-+ #0'",*f))s+=*f++;if(*f=='*'){s+=std::to_string(va.i32());f++;}else while(isdigit(*f))s+=*f++;int prec=-1;if(*f=='.'){f++;if(*f=='*'){prec=va.i32();f++;}else{prec=0;while(isdigit(*f))prec=prec*10+*f++-'0';}s+="."+std::to_string(prec);}
 while(*f&&strchr("hlLqjzt",*f)){if(*f=='l')lng++;if(*f=='q'||*f=='j')lng=2;if(*f=='z'||*f=='t')z=true;f++;}char c=*f?*f++:0;switch(c){case'd':case'i':{long long v=lng>=2?va.i64():(lng==1||z)&&sizeof(long)==8?va.i64():va.i32();snprintf(b,512,(s+"lld").c_str(),v);o+=b;break;}case'u':case'x':case'X':case'o':{unsigned long long v=lng>=2?va.i64():(lng==1||z)&&sizeof(long)==8?va.i64():(uint32_t)va.i32();snprintf(b,512,(s+"ll"+c).c_str(),v);o+=b;break;}
 case'c':snprintf(b,512,(s+"c").c_str(),va.i32());o+=b;break;case'e':case'E':case'f':case'F':case'g':case'G':case'a':snprintf(b,512,(s+c).c_str(),va.d());o+=b;break;case'p':snprintf(b,512,"0x%lx",(unsigned long)va.ptr());o+=b;break;
 case's':{const char*p=(const char*)va.ptr();if(!p)p="(null)";if(lng){std::string t;for(const wchar_t*w=(const wchar_t*)p;*w;w++)t+=(char)*w;o+=t;break;}size_t n=prec>=0?strnlen(p,prec):strlen(p);std::string t(p,n);size_t w=0;bool left=false;const char*q=s.c_str()+1;while(*q&&strchr("-+ #0'",*q)){if(*q=='-')left=true;q++;}w=atoi(q);if(t.size()<w){if(left)t.append(w-t.size(),' ');else t.insert(0,w-t.size(),' ');}o+=t;break;}
 case'@':{id p=va.ptr();o+=p?describe(p):"(null)";break;}case'S':{for(const wchar_t*w=(const wchar_t*)va.ptr();w&&*w;w++)o+=(char)*w;break;}default:o+=c;}}return o;}
static int put(char*d,size_t n,const std::string&s){if(n){size_t k=s.size()<n-1?s.size():n-1;memcpy(d,s.data(),k);d[k]=0;}return s.size();}
// --- errno
static int mapErr(int e){switch(e){case EAGAIN:return 35;case ETIMEDOUT:return 60;case EDEADLK:return 11;case ENAMETOOLONG:return 63;case ENOSYS:return 78;case EINPROGRESS:return 36;default:return e;}}
static pthread_key_t ek; static int*gErr(){int*p=(int*)pthread_getspecific(ek);if(!p){p=(int*)calloc(1,8);pthread_setspecific(ek,p);}*p=mapErr(errno);return p;}
// --- mutexes: static initialisers carry a Darwin signature
static void fixm(int*m){int s=*(volatile int*)m;if((s&~0xf)==0x32AAABA0){int v=s==0x32AAABA2?0x4000:0;
#ifdef __aarch64__
 static pthread_mutex_t g=PTHREAD_MUTEX_INITIALIZER;pthread_mutex_lock(&g);if(*m==s){int w[10]={};w[0]=v;memcpy(m+1,w+1,36);__sync_synchronize();*(volatile int*)m=v;}pthread_mutex_unlock(&g);
#else
 __sync_bool_compare_and_swap(m,s,v);
#endif
 }}
// how long the render thread waits for others (only read by prof.h)
extern long g_waitThread;extern double g_waitMs;extern int g_waits;
struct WaitT{timespec a;bool on;WaitT():on(g_waitThread==(long)pthread_self()){if(on)clock_gettime(CLOCK_MONOTONIC,&a);}~WaitT(){if(on){timespec b;clock_gettime(CLOCK_MONOTONIC,&b);g_waitMs+=(b.tv_sec-a.tv_sec)*1e3+(b.tv_nsec-a.tv_nsec)/1e6;g_waits++;}}};
static void fixc(int*c){int s=*(volatile int*)c;if((s&~0xf)==0x3CB0B1B0){
#ifdef __aarch64__
 static pthread_mutex_t g=PTHREAD_MUTEX_INITIALIZER;pthread_mutex_lock(&g);if(*c==s){memset(c+1,0,44);__sync_synchronize();*(volatile int*)c=0;}pthread_mutex_unlock(&g);
#else
 __sync_bool_compare_and_swap(c,s,0);
#endif
 }}
// --- threads
struct TS{void*f;void*a;}; static void*tstart(void*p){TS t=*(TS*)p;delete(TS*)p;return(void*)hsa_callsafe(t.f,(uptr)t.a,0,0,0);}
static int tcreate(pthread_t*t,const pthread_attr_t*,void*f,void*a){pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,1<<20);pthread_t h;int r=pthread_create(&h,&at,tstart,new TS{f,a});if(t)*t=h;LOG("thread img %lx -> %d",(unsigned long)((uptr)f-g_slide),r);return r;}
// --- mach semaphores
struct Sem{std::mutex m;std::condition_variable c;int v;}; static std::vector<Sem*>sems; static std::mutex sm;
static int semNew(uint32_t,uint32_t*o,int,int v){std::lock_guard<std::mutex>l(sm);auto*s=new Sem;s->v=v;sems.push_back(s);*o=0x1000+sems.size()-1;return 0;} static Sem*sg(uint32_t i){std::lock_guard<std::mutex>l(sm);return sems[i-0x1000];}
static int semSig(uint32_t i){Sem*s=sg(i);{std::lock_guard<std::mutex>l(s->m);s->v++;}s->c.notify_one();return 0;} static int semWait(uint32_t i){WaitT w;Sem*s=sg(i);std::unique_lock<std::mutex>l(s->m);while(s->v<=0)s->c.wait(l);s->v--;return 0;}
// --- files
static std::string fixPath(const char*p){return p;}
static int oflags(int f){int r=f&3;if(f&4)r|=O_NONBLOCK;if(f&8)r|=O_APPEND;if(f&0x200)r|=O_CREAT;if(f&0x400)r|=O_TRUNC;if(f&0x800)r|=O_EXCL;return r;}
// Files that replace a game file of the same name (folder "ouya", made by OuyaButtons.java). The game's own files stay unchanged.
static std::unordered_map<std::string,std::string>altPath;
void altFiles(const std::string&dir){if(access((dir+"/ok").c_str(),R_OK))return;DIR*d=opendir(dir.c_str());if(!d)return;while(dirent*e=readdir(d))if(e->d_name[0]!='.'&&strcmp(e->d_name,"ok"))altPath[e->d_name]=dir+"/"+e->d_name;closedir(d);LOG("%d files replaced from %s",(int)altPath.size(),dir.c_str());}
static const char*alt(const char*p){if(altPath.empty()||!p)return p;const char*n=strrchr(p,'/');auto i=altPath.find(n?n+1:p);if(i==altPath.end())return p;LOG("instead of the original: %s",i->first.c_str());return i->second.c_str();}
static int gopen(const char*p,int f,int mode){p=alt(p);int r=open(p,oflags(f),mode);if(r<0)LOG("open failed: %s",p);return r;}
static void putStat(char*d,const struct stat&s){auto w32=[&](int o,uint32_t v){memcpy(d+o,&v,4);};auto w64=[&](int o,uint64_t v){memcpy(d+o,&v,8);};auto w16=[&](int o,uint16_t v){memcpy(d+o,&v,2);};
#ifdef __aarch64__
 memset(d,0,144);w64(96,s.st_size);w64(104,s.st_blocks);w32(112,4096);w64(32,s.st_atime);w64(48,s.st_mtime);w64(64,s.st_ctime);w64(80,s.st_ctime);
#else
 memset(d,0,108);w64(60,s.st_size);w64(68,s.st_blocks);w32(76,4096);w32(28,s.st_atime);w32(36,s.st_mtime);w32(44,s.st_ctime);w32(52,s.st_ctime);
#endif
 w32(0,s.st_dev);w16(4,s.st_mode);w16(6,s.st_nlink);w64(8,s.st_ino);w32(16,s.st_uid);w32(20,s.st_gid);}
static void*greaddir(DIR*d){static __thread char b[1200];dirent*e=readdir(d);if(!e)return nullptr;memset(b,0,24);uint64_t i=e->d_ino;memcpy(b,&i,8);uint16_t n=strlen(e->d_name);uint16_t rl=1048;memcpy(b+16,&rl,2);memcpy(b+18,&n,2);b[20]=e->d_type;memcpy(b+21,e->d_name,n+1);return b;}
// aiocb: fildes, offset(8), buf, nbytes
struct Aio{int fd;int64_t off;void*buf;size_t n;};static Aio rdAio(char*c){Aio a;memcpy(&a.fd,c,4);
#ifdef __aarch64__
 memcpy(&a.off,c+8,8);memcpy(&a.buf,c+16,8);memcpy(&a.n,c+24,8);
#else
 memcpy(&a.off,c+4,8);memcpy(&a.buf,c+12,4);memcpy(&a.n,c+16,4);
#endif
 return a;}
static std::mutex am; static std::map<void*,ssize_t>ares;
static int aioRead(char*c){Aio a=rdAio(c);size_t got=0;while(got<a.n){
#ifdef __aarch64__
 ssize_t r=pread(a.fd,(char*)a.buf+got,a.n-got,a.off+got);
#else
 ssize_t r=pread64(a.fd,(char*)a.buf+got,a.n-got,a.off+got);
#endif
 if(r<=0)break;got+=r;}std::lock_guard<std::mutex>l(am);ares[c]=got;return 0;}
// --- ctype table
struct Rune{char magic[8];char enc[32];void*f[2];int32_t inv;uint32_t type[256];int32_t lower[256],upper[256];char rest[256];}; static Rune rl;
static void initRune(){memcpy(rl.magic,"RuneMagA",8);for(int c=0;c<256;c++){uint32_t t=0;rl.lower[c]=rl.upper[c]=c;if(c<128){if(isalpha(c))t|=0x100;if(iscntrl(c))t|=0x200;if(isdigit(c))t|=0x400|(c-'0');if(isgraph(c))t|=0x800;if(islower(c))t|=0x1000;if(ispunct(c))t|=0x2000;if(isspace(c))t|=0x4000;if(isupper(c))t|=0x8000;if(isxdigit(c))t|=0x10000|(isdigit(c)?c-'0':(tolower(c)-'a'+10));if(c==' '||c=='\t')t|=0x20000;if(isprint(c))t|=0x40000;rl.lower[c]=tolower(c);rl.upper[c]=toupper(c);}rl.type[c]=t;}}
static uint64_t machNow(){timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000ull+t.tv_nsec;}
static size_t msize(void*p){static size_t(*f)(const void*);static bool looked;if(!looked){f=(size_t(*)(const void*))dlsym(RTLD_DEFAULT,"malloc_usable_size");if(!f)f=(size_t(*)(const void*))dlsym(RTLD_DEFAULT,"dlmalloc_usable_size");looked=true;if(!f)LOG("malloc_usable_size missing, reading the block header");}
 if(!p)return 0;if(f)return f(p);uint32_t h=((uint32_t*)p)[-1];return(h&~7u)-(h&3?4:8);} // Android before 4.2: dlmalloc block header
// iOS memory is always aligned to 16 bytes and the game's vector code relies on it, old Android gives only 8.
static void*gmalloc(size_t n){void*p=malloc(n?n:1);if(!((uptr)p&15)||!p)return p;free(p);return memalign(16,n?n:1);}
static void*gcalloc(size_t a,size_t b){void*p=calloc(a,b);if(!((uptr)p&15)||!p)return p;free(p);p=memalign(16,a*b);if(p)memset(p,0,a*b);return p;}
static void*grealloc(void*o,size_t n){void*p=realloc(o,n);if(!((uptr)p&15)||!p)return p;void*q=memalign(16,n);if(q)memcpy(q,p,n);free(p);return q;}
static void gqsort(char*b,size_t n,size_t s,int(*c)(const void*,const void*)){if(n<2)return;std::vector<char>t(n*s);for(size_t w=1;w<n;w*=2){for(size_t i=0;i<n;i+=2*w){size_t a=i,ae=i+w<n?i+w:n,q=ae,qe=i+2*w<n?i+2*w:n,k=i;while(a<ae||q<qe){if(q>=qe||(a<ae&&c(b+a*s,b+q*s)<=0))memcpy(&t[k++*s],b+a++*s,s);else memcpy(&t[k++*s],b+q++*s,s);}}memcpy(b,t.data(),n*s);}}
static int sysctlByName(const char*n,void*o,size_t*l,void*,size_t){LOG("sysctl %s",n);auto s=[&](const char*v){size_t k=strlen(v)+1;if(o&&l)memcpy(o,v,k<*l?k:*l);if(l)*l=k;return 0;};if(!strcmp(n,"hw.machine"))return s(g_tablet?"iPad4,1":"iPhone5,2");if(!strcmp(n,"hw.model"))return s("N42AP");if(o&&l){int v=!strncmp(n,"hw.ncpu",7)||strstr(n,"cpu")?2:0;memset(o,0,*l);memcpy(o,&v,*l<4?*l:4);}return 0;}
static int gsysctl(int*m,unsigned n,void*o,size_t*l,void*,size_t){LOG("sysctl %d.%d",m[0],n>1?m[1]:-1);if(m[0]==6&&(m[1]==3||m[1]==25)){if(o)*(int*)o=2;return 0;}if(m[0]==6&&m[1]==1)return sysctlByName("hw.machine",o,l,0,0);if(m[0]==6&&(m[1]==5||m[1]==24)){if(o){memset(o,0,*l);*(uint32_t*)o=1024u<<20;}return 0;}if(o&&l)memset(o,0,*l);return 0;}
#ifdef __aarch64__
static va_list*mkva(char*p,va_list*v){struct R{void*s,*g,*vr;int go,vo;};R r={p,0,0,0,0};memcpy(v,&r,sizeof r);return v;}
#else
static va_list*mkva(char*p,va_list*v){memcpy(v,&p,4);return v;}
#endif
struct SC2{double s,c;};struct SC2f{float s,c;};
#ifndef __aarch64__
template<class T>static uint64_t bits(T v){uint64_t r;memcpy(&r,&v,8);return r;}
#endif
static void dispAsync(id q,id b){b=blockCopy(b);auto run=[b]{((void(*)(id))((void**)b)[sizeof(void*)==8?2:3])(b);};if(q==(id)resolveSymbol("__dispatch_main_q"))mainPost(run);else{auto*f=new std::function<void()>(run);pthread_t t;pthread_create(&t,nullptr,[](void*p)->void*{auto*f=(std::function<void()>*)p;hsa_callsafe(F(+[](void*x){(*(std::function<void()>*)x)();}),(uptr)f,0,0,0);delete f;return nullptr;},f);pthread_detach(t);}}
// SjLj frames (32 bit)
struct SJ{SJ*prev;}; static pthread_key_t sk;
// The game draws objects for up to one frame after deleting them. iOS leaves freed memory alone long enough, Android reuses it at once,
// so small blocks are really freed only after QN further frees.
static const unsigned QN=8192;static void*qring[QN];static std::atomic<unsigned>qpos;
static void lateFree(void*p){if(!p)return;if(msize(p)<=1024)p=__atomic_exchange_n(&qring[qpos++%QN],p,__ATOMIC_ACQ_REL);free(p);}
void setupSys(){pthread_key_create(&ek,free);pthread_key_create(&sk,nullptr);initRune();static uptr guard=0x5a0f00a5;static void*mainq[8];static uint32_t task=1;static FILE*fe=stderr,*fi=stdin,*fo=stdout;
 #define P(n) {"_" #n,alignThunk(dlsym(RTLD_DEFAULT,#n)?dlsym(RTLD_DEFAULT,#n):F(hsa_ret0))}
 #define M1(n) {"_" #n,A([](double a)->double{return n(a);})}
 #define M1f(n) {"_" #n,A([](float a)->float{return n(a);})}
 addSyms({{"___stack_chk_guard",&guard},{"___stack_chk_fail",A([]{LOG("stack smashed");abort();})},{"__dispatch_main_q",mainq},{"_mach_task_self_",&task},{"___stderrp",&fe},{"___stdinp",&fi},{"___stdoutp",&fo},{"__DefaultRuneLocale",&rl},
 {"_malloc",A(gmalloc)},{"_calloc",A(gcalloc)},{"_realloc",A(grealloc)},{"_free",A([](void*p){lateFree(p);})},P(memcpy),P(memmove),P(memset),P(memcmp),P(memchr),P(strlen),P(strcmp),P(strncmp),P(strcpy),P(strncpy),P(strcat),P(strncat),P(strchr),P(strrchr),P(strstr),P(strcasecmp),P(strncasecmp),P(strtol),P(strtoul),P(strtoll),P(strtoull),P(strtod),P(strtok),P(strerror),P(atoi),P(time),P(gettimeofday),P(gmtime),P(ctime),P(usleep),P(sleep),P(getenv),P(exit),P(_exit),P(abs),P(wcscpy),P(lrintf),P(ldexp),P(frexp),P(modf),
 {"_atof",A([](const char*s)->double{return strtod(s,nullptr);})},{"_rand",A([]()->int{return lrand48()&0x7fffffff;})},{"_srand",A([](unsigned s){srand48(s);})},{"_bzero",A([](void*p,size_t n){memset(p,0,n);})},
 M1(sin),M1(cos),M1(tan),M1(asin),M1(acos),M1(atan),M1(exp),M1(log),M1(log10),M1(floor),M1(ceil),M1(exp2),M1f(sinf),M1f(cosf),M1f(tanf),M1f(asinf),M1f(acosf),M1f(atanf),M1f(expf),M1f(logf),M1f(log10f),M1f(floorf),M1f(ceilf),M1f(roundf),M1f(rintf),M1f(sinhf),M1f(coshf),M1f(tanhf),
 {"_atan2",A([](double a,double b)->double{return atan2(a,b);})},{"_pow",A([](double a,double b)->double{return pow(a,b);})},{"_fmod",A([](double a,double b)->double{return fmod(a,b);})},{"_atan2f",A([](float a,float b)->float{return atan2f(a,b);})},{"_powf",A([](float a,float b)->float{return powf(a,b);})},{"_fmodf",A([](float a,float b)->float{return fmodf(a,b);})}});
 addSyms({
 {"_fopen",A([](const char*p,const char*m)->FILE*{return fopen(alt(p),m);})},P(fclose),P(fread),P(fwrite),P(fseek),P(ftell),P(fputc),P(fputs),P(feof),P(ferror),P(fflush),P(fileno),P(clearerr),P(rewind),P(puts),P(putchar),P(perror),P(unlink),P(mkdir),P(chdir),P(close),P(read),P(write),P(fsync),P(opendir),P(closedir),
 {"_open",V([](uptr*f,char*s)->uptr{VA v=VA::make(f,2,s);int fl=(int)f[1];return gopen((char*)f[0],fl,fl&0x200?v.i32():0);})},{"_fcntl",V([](uptr*f,char*)->uptr{return 0;})},
 {"_stat",A([](const char*p,char*d)->int{struct stat s;int r=stat(alt(p),&s);if(!r)putStat(d,s);return r;})},{"_fstat",A([](int p,char*d)->int{struct stat s;int r=fstat(p,&s);if(!r)putStat(d,s);return r;})},{"_readdir",A([](DIR*d)->void*{return greaddir(d);})},
#ifdef __aarch64__
 {"_lseek",A([](int f,int64_t o,int w)->int64_t{return lseek(f,o,w);})},{"_fseeko",A([](FILE*f,int64_t o,int w)->int{return fseeko(f,o,w);})},{"_ftello",A([](FILE*f)->int64_t{return ftello(f);})},
 {"___sincos_stret",A([](double a)->SC2{return{sin(a),cos(a)};})},{"___sincosf_stret",A([](float a)->SC2f{return{sinf(a),cosf(a)};})},
#else
 {"_lseek",A([](int f,uint32_t lo,uint32_t hi,int w)->int64_t{return lseek64(f,((int64_t)hi<<32)|lo,w);})},{"_fseeko",A([](FILE*f,uint32_t lo,uint32_t,int w)->int{return fseek(f,(long)lo,w);})},{"_ftello",A([](FILE*f)->int64_t{return ftell(f);})},
 {"___sincos_stret",A([](double*o,uint32_t lo,uint32_t hi){uint64_t b=((uint64_t)hi<<32)|lo;double a;memcpy(&a,&b,8);o[0]=sin(a);o[1]=cos(a);})},{"___sincosf_stret",A([](float*o,float a){o[0]=sinf(a);o[1]=cosf(a);})},
 {"___divsi3",A([](int a,int b)->int{return b?a/b:0;})},{"___udivsi3",A([](unsigned a,unsigned b)->unsigned{return b?a/b:0;})},{"___modsi3",A([](int a,int b)->int{return b?a%b:0;})},{"___umodsi3",A([](unsigned a,unsigned b)->unsigned{return b?a%b:0;})},{"___divmodsi4",A([](int a,int b,int*r)->int{int q=b?a/b:0;*r=a-q*b;return q;})},{"___udivmodsi4",A([](unsigned a,unsigned b,unsigned*r)->unsigned{unsigned q=b?a/b:0;*r=a-q*b;return q;})},
 {"___divdi3",A([](int64_t a,int64_t b)->int64_t{return b?a/b:0;})},{"___udivdi3",A([](uint64_t a,uint64_t b)->uint64_t{return b?a/b:0;})},{"___moddi3",A([](int64_t a,int64_t b)->int64_t{return b?a%b:0;})},{"___umoddi3",A([](uint64_t a,uint64_t b)->uint64_t{return b?a%b:0;})},
 {"___floatdidf",A([](int64_t a)->double{return a;})},{"___floatundidf",A([](uint64_t a)->double{return a;})},{"___floatdisf",A([](int64_t a)->float{return a;})},{"___floatundisf",A([](uint64_t a)->float{return a;})},{"___fixdfdi",A([](double a)->int64_t{return a;})},{"___fixunsdfdi",A([](double a)->uint64_t{return a;})},{"___fixsfdi",A([](float a)->int64_t{return a;})},{"___fixunssfdi",A([](float a)->uint64_t{return a;})},
 {"__Unwind_SjLj_Register",A([](SJ*c){c->prev=(SJ*)pthread_getspecific(sk);pthread_setspecific(sk,c);})},{"__Unwind_SjLj_Unregister",A([](SJ*c){pthread_setspecific(sk,c->prev);})},{"__Unwind_SjLj_Resume",A([](void*){LOG("unwind resume");abort();})},
#endif
#ifdef __aarch64__
 // iOS arm64 keeps the pointer first and the size flag in the last byte
 {"__ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6__initEmc",A([](char*s,size_t n,char c){char*p=s;if(n<23)s[23]=(char)n;else{size_t cap=(n+16)&~(size_t)15;p=(char*)gmalloc(cap);*(char**)s=p;((size_t*)s)[1]=n;((size_t*)s)[2]=cap|(size_t)1<<63;}memset(p,c,n);p[n]=0;})},
 {"__ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEED1Ev",A([](char*s){if(s[23]&0x80)free(*(char**)s);})},
#else
 {"__ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6__initEmc",A([](char*s,size_t n,char c){char*p=s+1;if(n<11)s[0]=(char)(n<<1);else{size_t cap=(n+16)&~(size_t)15;p=(char*)gmalloc(cap);((size_t*)s)[0]=cap|1;((size_t*)s)[1]=n;((char**)s)[2]=p;}memset(p,c,n);p[n]=0;})},
#endif
 {"__Unwind_Resume",A([](void*){LOG("unwind resume");abort();})},{"___gxx_personality_sj0",F(hsa_ret0)},{"___gxx_personality_v0",F(hsa_ret0)},
 {"_aio_read",A([](char*c)->int{return aioRead(c);})},{"_aio_error",A([](char*)->int{return 0;})},{"_aio_return",A([](char*c)->ssize_t{std::lock_guard<std::mutex>l(am);auto i=ares.find(c);ssize_t r=i==ares.end()?-1:i->second;if(i!=ares.end())ares.erase(i);return r;})},
 {"_malloc_size",A([](void*p)->size_t{return msize(p);})},{"_posix_memalign",A([](void**o,size_t a,size_t n)->int{*o=memalign(a,n);return*o?0:12;})},{"_memset_pattern16",A([](char*d,const char*p,size_t n){for(size_t i=0;i<n;i++)d[i]=p[i&15];})},
 {"___memcpy_chk",A([](void*a,const void*b,size_t n,size_t)->void*{return memcpy(a,b,n);})},{"___memset_chk",A([](void*a,int b,size_t n,size_t)->void*{return memset(a,b,n);})},{"___strcpy_chk",A([](char*a,const char*b,size_t)->char*{return strcpy(a,b);})},{"___strcat_chk",A([](char*a,const char*b,size_t)->char*{return strcat(a,b);})},
 {"_qsort",A([](char*b,size_t n,size_t s,int(*c)(const void*,const void*)){gqsort(b,n,s,c);})},{"_setjmp",F(hsa_setjmp)},{"_longjmp",F(hsa_longjmp)},
 {"_printf",V([](uptr*f,char*s)->uptr{std::string t=gformat((char*)f[0],VA::make(f,1,s));LOG("printf: %s",t.c_str());return t.size();})},
 {"_fprintf",V([](uptr*f,char*s)->uptr{std::string t=gformat((char*)f[1],VA::make(f,2,s));if((FILE*)f[0]==stderr||(FILE*)f[0]==stdout){LOG("stderr: %s",t.c_str());return t.size();}return fwrite(t.data(),1,t.size(),(FILE*)f[0]);})},
 {"_sprintf",V([](uptr*f,char*s)->uptr{return put((char*)f[0],1u<<30,gformat((char*)f[1],VA::make(f,2,s)));})},{"___sprintf_chk",V([](uptr*f,char*s)->uptr{return put((char*)f[0],1u<<30,gformat((char*)f[3],VA::make(f,4,s)));})},
 {"_vsprintf",A([](char*d,const char*f,char*v)->int{return put(d,1u<<30,gformat(f,VA{v}));})},{"_vsnprintf",A([](char*d,size_t n,const char*f,char*v)->int{return put(d,n,gformat(f,VA{v}));})},{"___vsnprintf_chk",A([](char*d,size_t n,int,size_t,const char*f,char*v)->int{return put(d,n,gformat(f,VA{v}));})},
 {"_vswprintf",A([](wchar_t*d,size_t n,const wchar_t*f,char*v)->int{std::string q;for(;*f;f++)q+=(char)*f;std::string t=gformat(q.c_str(),VA{v});if(t.size()>=n)return-1;for(size_t i=0;i<=t.size();i++)d[i]=(unsigned char)t.c_str()[i];return t.size();})},
 {"_sscanf",V([](uptr*f,char*s)->uptr{va_list v;mkva(VA::make(f,2,s).p,&v);return vsscanf((char*)f[0],(char*)f[1],v);})},{"_swscanf",V([](uptr*f,char*s)->uptr{std::string x,y;for(const wchar_t*w=(wchar_t*)f[0];*w;w++)x+=(char)*w;for(const wchar_t*w=(wchar_t*)f[1];*w;w++)y+=(char)*w;va_list v;mkva(VA::make(f,2,s).p,&v);return vsscanf(x.c_str(),y.c_str(),v);})},{"_vsscanf",A([](const char*a,const char*f,char*p)->int{va_list v;mkva(p,&v);return vsscanf(a,f,v);})},
 {"_localeconv",A([]()->void*{static const char*c[20];for(auto&x:c)x="";c[0]=".";return c;})},{"___maskrune",A([](int c,unsigned long f)->int{return c>=0&&c<256?rl.type[c]&f:0;})},{"___tolower",A([](int c)->int{return towlower(c);})},{"___toupper",A([](int c)->int{return towupper(c);})},
 {"___error",A([]()->int*{return gErr();})},{"_abort",A([]{LOG("guest abort from %lx",(unsigned long)((uptr)__builtin_return_address(0)-g_slide));__builtin_trap();})},{"___assert_rtn",A([](const char*a,const char*b,int l,const char*e){LOG("ASSERT %s %s:%d %s",a,b,l,e);__builtin_trap();})},{"___cxa_pure_virtual",A([]{LOG("pure virtual");__builtin_trap();})},{"__ZSt9terminatev",A([]{LOG("terminate");__builtin_trap();})},{"___cxa_begin_catch",A([](void*p)->void*{return p;})},
 {"___cxa_atexit",A([](void*,void*,void*)->int{return 0;})},{"___cxa_guard_acquire",A([](uint8_t*g)->int{static pthread_mutex_t m=PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;if(__atomic_load_n(g,__ATOMIC_ACQUIRE))return 0;pthread_mutex_lock(&m);if(*g){pthread_mutex_unlock(&m);return 0;}*(void**)&g[0]=nullptr;extern pthread_mutex_t*gGuard;gGuard=&m;return 1;})},{"___cxa_guard_release",A([](uint8_t*g){__atomic_store_n(g,1,__ATOMIC_RELEASE);extern pthread_mutex_t*gGuard;pthread_mutex_unlock(gGuard);})},
 {"__Znwm",A(gmalloc)},{"__Znam",A(gmalloc)},{"__ZnwmRKSt9nothrow_t",A(gmalloc)},{"__ZdlPv",A([](void*p){lateFree(p);})},{"__ZdaPv",A([](void*p){lateFree(p);})},{"__ZSt7nothrow",calloc(1,16)},{"__ZTVN10__cxxabiv117__class_type_infoE",calloc(1,128)}});
 addSyms({
 {"_pthread_mutex_init",A([](void*m,const pthread_mutexattr_t*a)->int{memset(m,0,sizeof(pthread_mutex_t));return pthread_mutex_init((pthread_mutex_t*)m,a);})},{"_pthread_mutex_destroy",A([](void*)->int{return 0;})},{"_pthread_mutex_lock",A([](int*m)->int{fixm(m);return mapErr(pthread_mutex_lock((pthread_mutex_t*)m));})},{"_pthread_mutex_trylock",A([](int*m)->int{fixm(m);return pthread_mutex_trylock((pthread_mutex_t*)m);})},{"_pthread_mutex_unlock",A([](int*m)->int{fixm(m);return pthread_mutex_unlock((pthread_mutex_t*)m);})},
 {"_pthread_mutexattr_init",A([](pthread_mutexattr_t*a)->int{return pthread_mutexattr_init(a);})},{"_pthread_mutexattr_destroy",F(hsa_ret0)},{"_pthread_mutexattr_setprotocol",F(hsa_ret0)},{"_pthread_mutexattr_settype",A([](pthread_mutexattr_t*a,int t)->int{return pthread_mutexattr_settype(a,t==2?PTHREAD_MUTEX_RECURSIVE:t==1?PTHREAD_MUTEX_ERRORCHECK:PTHREAD_MUTEX_NORMAL);})},
 {"_pthread_cond_init",A([](void*c,void*)->int{memset(c,0,sizeof(pthread_cond_t));return pthread_cond_init((pthread_cond_t*)c,nullptr);})},{"_pthread_cond_destroy",F(hsa_ret0)},{"_pthread_condattr_init",F(hsa_ret0)},{"_pthread_cond_signal",A([](int*c)->int{fixc(c);return pthread_cond_signal((pthread_cond_t*)c);})},{"_pthread_cond_broadcast",A([](int*c)->int{fixc(c);return pthread_cond_broadcast((pthread_cond_t*)c);})},{"_pthread_cond_wait",A([](int*c,int*m)->int{WaitT w;fixc(c);return pthread_cond_wait((pthread_cond_t*)c,(pthread_mutex_t*)m);})},{"_pthread_cond_timedwait",A([](int*c,int*m,const timespec*t)->int{WaitT w;fixc(c);return mapErr(pthread_cond_timedwait((pthread_cond_t*)c,(pthread_mutex_t*)m,t));})},
 {"_pthread_attr_init",F(hsa_ret0)},{"_pthread_attr_destroy",F(hsa_ret0)},{"_pthread_attr_setdetachstate",F(hsa_ret0)},{"_pthread_attr_setschedparam",F(hsa_ret0)},{"_pthread_attr_setschedpolicy",F(hsa_ret0)},{"_pthread_attr_setstacksize",F(hsa_ret0)},
 {"_pthread_create",A([](pthread_t*t,const pthread_attr_t*a,void*f,void*x)->int{return tcreate(t,a,f,x);})},{"_pthread_exit",A([](void*r){pthread_exit(r);})},{"_pthread_join",A([](pthread_t t,void**r)->int{return pthread_join(t,r);})},{"_pthread_self",A([]()->pthread_t{return pthread_self();})},{"_pthread_setname_np",A([](const char*n)->int{char b[16];snprintf(b,16,"%s",n);return pthread_setname_np(pthread_self(),b);})},
 {"_pthread_key_create",A([](unsigned long*k,void*)->int{pthread_key_t q;int r=pthread_key_create(&q,nullptr);*k=q+1;return r;})},{"_pthread_key_delete",A([](unsigned long k)->int{return pthread_key_delete(k-1);})},{"_pthread_getspecific",A([](unsigned long k)->void*{return k?pthread_getspecific(k-1):nullptr;})},{"_pthread_setspecific",A([](unsigned long k,void*v)->int{return pthread_setspecific(k-1,v);})},
 {"_semaphore_create",A([](uint32_t t,uint32_t*o,int p,int v)->int{return semNew(t,o,p,v);})},{"_semaphore_destroy",F(hsa_ret0)},{"_semaphore_signal",A([](uint32_t s)->int{return semSig(s);})},{"_semaphore_wait",A([](uint32_t s)->int{return semWait(s);})},
 {"_mach_absolute_time",A([]()->uint64_t{return machNow();})},{"_mach_timebase_info",A([](uint32_t*i)->int{i[0]=i[1]=1;return 0;})},{"_sysctl",A([](int*m,unsigned n,void*o,size_t*l,void*a,size_t b)->int{return gsysctl(m,n,o,l,a,b);})},{"_sysctlbyname",A([](const char*n,void*o,size_t*l,void*a,size_t b)->int{return sysctlByName(n,o,l,a,b);})},
 {"_dispatch_async",A([](id q,id b){dispAsync(q,b);})},{"_dispatch_sync",A([](id,id b){((void(*)(id))((void**)b)[sizeof(void*)==8?2:3])(b);})},{"_dispatch_get_global_queue",A([](long,unsigned long)->id{static void*q[8];return q;})},
 {"_socket",A([](int,int,int)->int{return-1;})},{"_connect",A([]()->int{return-1;})},{"_bind",A([]()->int{return-1;})},{"_listen",A([]()->int{return-1;})},{"_accept",A([]()->int{return-1;})},{"_send",A([]()->int{return-1;})},{"_sendto",A([]()->int{return-1;})},{"_recv",A([]()->int{return-1;})},{"_recvfrom",A([]()->int{return-1;})},{"_select",A([]()->int{return 0;})},{"_setsockopt",A([]()->int{return-1;})},{"_shutdown",A([]()->int{return-1;})},{"_gethostbyname",F(hsa_ret0)},{"_gethostname",A([](char*n,size_t l)->int{snprintf(n,l,"android");return 0;})},{"_inet_addr",A([]()->int{return-1;})},{"_inet_ntoa",A([]()->const char*{return"0.0.0.0";})}});}
pthread_mutex_t*gGuard;
