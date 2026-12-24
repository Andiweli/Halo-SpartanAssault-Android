// Runtime that lets the original iOS code run inside an Android process.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <functional>
#include <android/log.h>
#include <android/native_window.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"HSA",__VA_ARGS__)
typedef void*id; typedef const char*SEL; typedef void*IMP; typedef uintptr_t uptr;
#define F(...) ((void*)(__VA_ARGS__))
// ---- loader
extern uptr g_base,g_slide,g_end; extern uptr g_text0,g_text1;
bool loadImage(const char*path); void patchCode(char*text,size_t n); void patchData(); void runInitialisers(); void*guestSymbol(const char*name); uptr guestEntry();
void*resolveSymbol(const char*name); // host address for an imported symbol
void*alignThunk(void*fn); void*variadic(void*handler);
void addSyms(const std::initializer_list<std::pair<const char*,void*>>&l);
bool isGuest(uptr a);
void backtraceLog(uptr pc,uptr lr,uptr sp);
// ---- variadic guest calls: h(fixed register args, start of stack args)
struct VA{char*p; int32_t i32(){int32_t v;memcpy(&v,p,4);p+=sizeof(void*);return v;} int64_t i64(){int64_t v;memcpy(&v,p,8);p+=8;return v;} double d(){double v;memcpy(&v,p,8);p+=8;return v;} void*ptr(){void*v;memcpy(&v,p,sizeof v);p+=sizeof v;return v;}
 static VA make(uptr*fixed,int n,char*stack){
#ifdef __aarch64__
 return VA{stack};
#else
 return VA{(char*)(fixed+n)};
#endif
 }};
std::string gformat(const char*f,VA va);
// ---- arch.S
extern "C"{ void hsa_msgSend();void hsa_msgSend_stret();void hsa_msgSendSuper2();void hsa_va_tramp();void hsa_align_slow();void hsa_unimpl();void hsa_ret0();
 int hsa_setjmp(void*);void hsa_longjmp(void*,int);uptr hsa_callsafe(void*fn,uptr a,uptr b,uptr c,uptr d);
 IMP hsa_lookup(id self,SEL s);IMP hsa_lookup_super(void**sup,SEL s);void hsa_unimpl_log(int idx); }
// ---- objc
struct ClassInfo; struct HState{std::string s;std::vector<id>arr;std::vector<std::pair<id,id>>kv;std::map<std::string,id>prop;double num=0;int64_t inum=0;bool isInt=false;void*p=nullptr;};
struct Hdr{int rc;int magic;HState*st;
#ifndef __aarch64__
 int pad;
#endif
};
struct GClass{uptr isa,superclass,cache,vtable,data;};
GClass*hostClass(const char*name,const char*super=nullptr); GClass*classNamed(const char*n);
void registerGuestClasses(uptr list,size_t n); void callLoads(uptr nl,size_t n);
void def(const char*cls,const char*sel,void*fn,bool raw=false); // class methods start with '+'
id newObj(GClass*c); id newObj(const char*c); HState*st(id o); id retain(id o); void release(id o); id autorelease(id o); id blockCopy(id b);
bool isConst(id o); GClass*classOf(id o); std::string className(id o); bool responds(GClass*c,SEL s); bool isKind(id o,const char*n);
id str(const std::string&s); std::string cstr(id s); id num(double v,bool isInt=false,int64_t i=0); id arrayOf(const std::vector<id>&v); std::string describe(id o);
SEL sel(const char*n);
template<class R=id,class...A>R msg(id o,const char*s,A...a){if(!o)return R();SEL q=sel(s);return ((R(*)(id,SEL,A...))hsa_lookup(o,q))(o,q,a...);}
void postNotification(const std::string&name,id obj);
// ---- app
struct Pad{bool connected=false;float lx=0,ly=0,rx=0,ry=0,lt=0,rt=0;bool a=0,b=0,x=0,y=0,up=0,down=0,left=0,right=0,l1=0,r1=0,start=0,back=0;}; extern Pad g_pad;
extern std::string g_bundle,g_docs; extern int g_w,g_h; extern ANativeWindow*g_win; extern bool g_tablet;
void mainPost(std::function<void()>f); void runMainQueue(); void setupApple(); void setupSys(); void setupGL(); void setupAudio(); void setupObjC();
void initAppleLate();
bool pvrtcDecode(const void*data,int w,int h,bool two,uint32_t*out);
