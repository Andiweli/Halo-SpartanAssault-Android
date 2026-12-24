// Small Objective-C runtime: host classes in C++, guest classes from the image.
#include "hsa.h"
#include <mutex>
#include <pthread.h>
#include <stdio.h>
struct ClassInfo{std::string name;GClass*super=nullptr;bool guest=false;bool meta=false;size_t inst=0;std::unordered_map<std::string,IMP>m;};
static std::recursive_mutex mx; static std::unordered_map<void*,ClassInfo*>infos; static std::unordered_map<std::string,GClass*>byName; static std::unordered_map<std::string,SEL>sels;
static const int MAGIC=0x4841534f;
struct CacheE{void*c;SEL s;IMP i;}; static CacheE cache[4096];
static ClassInfo*info(void*c){auto i=infos.find(c);return i==infos.end()?nullptr:i->second;}
SEL sel(const char*n){std::lock_guard<std::recursive_mutex>l(mx);auto i=sels.find(n);if(i!=sels.end())return i->second;SEL s=strdup(n);sels[n]=s;return s;}
GClass*hostClass(const char*n,const char*super){std::lock_guard<std::recursive_mutex>l(mx);auto i=byName.find(n);if(i!=byName.end()&&(!super||infos[i->second]->super))return i->second;
 GClass*c,*m;if(i!=byName.end()){c=i->second;m=(GClass*)c->isa;}else{c=(GClass*)calloc(1,sizeof(GClass)*2+64);m=(GClass*)calloc(1,sizeof(GClass)*2+64);c->isa=(uptr)m;auto a=new ClassInfo,b=new ClassInfo;a->name=n;b->name=n;b->meta=true;infos[c]=a;infos[m]=b;byName[n]=c;}
 bool root=!strcmp(n,"NSObject");GClass*s=root?nullptr:hostClass(super?super:"NSObject");c->superclass=(uptr)s;infos[c]->super=s;GClass*ms=root?c:(GClass*)s->isa;m->superclass=(uptr)ms;infos[m]->super=ms;m->isa=(uptr)(root?m:(GClass*)hostClass("NSObject")->isa);return c;}
GClass*classNamed(const char*n){auto i=byName.find(n);return i==byName.end()?nullptr:i->second;}
void def(const char*cls,const char*s,void*fn,bool raw){GClass*c=hostClass(cls);if(*s=='+'){c=(GClass*)c->isa;s++;}infos[c]->m[s]=raw?fn:alignThunk(fn);}
struct RO{uint32_t flags,start,size;
#ifdef __aarch64__
 uint32_t res;
#endif
 uptr ivl;const char*name;uptr methods,protos,ivars,wivl,props;};
static void addMethods(ClassInfo*ci,uptr ml){if(!ml)return;uint32_t es=((uint32_t*)ml)[0]&~3u,n=((uint32_t*)ml)[1];for(uint32_t i=0;i<n;i++){uptr*q=(uptr*)(ml+8+es*i);ci->m[(const char*)q[0]]=(IMP)q[2];}}
void registerGuestClasses(uptr list,size_t n){std::lock_guard<std::recursive_mutex>l(mx);GClass**cl=(GClass**)list;for(size_t i=0;i<n;i++){GClass*c=cl[i],*m=(GClass*)c->isa;RO*r=(RO*)(c->data&~(uptr)3),*rm=(RO*)(m->data&~(uptr)3);auto a=new ClassInfo,b=new ClassInfo;a->name=b->name=r->name;a->guest=b->guest=true;b->meta=true;a->inst=r->size;a->super=(GClass*)c->superclass;b->super=(GClass*)m->superclass;addMethods(a,r->methods);addMethods(b,rm->methods);infos[c]=a;infos[m]=b;byName[r->name]=c;LOG("class %s : %s, %d methods",r->name,info(a->super)?info(a->super)->name.c_str():"?",(int)a->m.size());}}
void callLoads(uptr nl,size_t n){for(size_t i=0;i<n;i++){GClass*c=((GClass**)nl)[i];auto*ci=info((void*)c->isa);auto f=ci->m.find("load");if(f!=ci->m.end())((void(*)(id,SEL))f->second)(c,sel("load"));}}
static IMP find(void*c,const char*s){while(c){auto*ci=info(c);if(!ci)return nullptr;auto f=ci->m.find(s);if(f!=ci->m.end())return f->second;c=ci->super;}return nullptr;}
static IMP lookup(void*c,SEL s){size_t h=(((uptr)c>>4)*31+((uptr)s>>1)*7+((uptr)s>>9))&4095;CacheE e=cache[h];if(e.c==c&&e.s==s&&e.i)return e.i;
 std::lock_guard<std::recursive_mutex>l(mx);IMP r=find(c,s);if(!r){auto*ci=info(c);LOG("NO METHOD %s[%s %s]",ci&&ci->meta?"+":"-",ci?ci->name.c_str():"???",s);if(ci)ci->m[s]=F(hsa_ret0);r=F(hsa_ret0);}
 cache[h].i=nullptr;__sync_synchronize();cache[h].c=c;cache[h].s=s;__sync_synchronize();cache[h].i=r;return r;}
extern "C" IMP hsa_lookup(id self,SEL s){return lookup(*(void**)self,s);}
extern "C" IMP hsa_lookup_super(void**sup,SEL s){GClass*c=(GClass*)sup[1];return lookup((void*)c->superclass,s);}
bool responds(GClass*c,SEL s){std::lock_guard<std::recursive_mutex>l(mx);IMP i=find(c,s);return i&&i!=F(hsa_ret0);}
GClass*classOf(id o){return o?*(GClass**)o:nullptr;} std::string className(id o){auto*c=info(classOf(o));return c?c->name:"?";}
bool isKind(id o,const char*n){if(!o)return false;void*c=classOf(o);while(c){auto*i=info(c);if(!i)return false;if(i->name==n)return true;c=i->super;}return false;}
static Hdr*hdr(id o){Hdr*h=(Hdr*)((char*)o-sizeof(Hdr));return h;}
static GClass*constCls; bool isConst(id o){return classOf(o)==constCls;}
static bool isBlock(id o){auto*c=info(classOf(o));return c&&(c->name=="__NSStackBlock"||c->name=="__NSGlobalBlock"||c->name=="__NSMallocBlock");}
static bool isClass(id o){return info(o)!=nullptr;}
id newObj(GClass*c){auto*ci=info(c);size_t n=ci&&ci->inst?ci->inst:16;Hdr*h=(Hdr*)calloc(1,sizeof(Hdr)+n+16);h->rc=1;h->magic=MAGIC;id o=h+1;*(void**)o=c;return o;}
static void cxxAll(id o,const char*what){for(void*c=classOf(o);c;){auto*i=info(c);if(!i)break;if(i->guest){auto f=i->m.find(what);if(f!=i->m.end())((id(*)(id,SEL))f->second)(o,sel(what));}c=i->super;}}
id newObj(const char*c){return newObj(hostClass(c));}
HState*st(id o){static HState dummy;if(!o||isConst(o)||isClass(o)||isBlock(o))return &dummy;Hdr*h=hdr(o);if(h->magic!=MAGIC){LOG("st: bad object %p",o);return &dummy;}if(!h->st){auto*n=new HState;if(!__sync_bool_compare_and_swap(&h->st,nullptr,n))delete n;}return h->st;}
id retain(id o){if(!o||isConst(o)||isClass(o)||isBlock(o))return isBlock(o)?blockCopy(o):o;__sync_add_and_fetch(&hdr(o)->rc,1);return o;}
static void destroy(id o){SEL d=sel("dealloc");((void(*)(id,SEL))hsa_lookup(o,d))(o,d);}
void release(id o){if(!o||isConst(o)||isClass(o))return;if(isBlock(o))return;Hdr*h=hdr(o);if(h->magic!=MAGIC){LOG("release: bad object %p",o);return;}if(__sync_sub_and_fetch(&h->rc,1)==0)destroy(o);}
// autorelease pools: one stack per thread
struct Pool{std::vector<id>v;}; static pthread_key_t pk; static pthread_once_t po=PTHREAD_ONCE_INIT; static void pinit(){pthread_key_create(&pk,[](void*p){delete(Pool*)p;});}
static Pool*pool(){pthread_once(&po,pinit);Pool*p=(Pool*)pthread_getspecific(pk);if(!p){p=new Pool;pthread_setspecific(pk,p);}return p;}
id autorelease(id o){if(o)pool()->v.push_back(o);return o;}
static void*poolPush(){return(void*)(pool()->v.size()+1);} static void poolPop(void*t){auto*p=pool();size_t n=(size_t)t-1;while(p->v.size()>n){id o=p->v.back();p->v.pop_back();release(o);}}
// blocks
struct Block{void*isa;int flags,res;void*invoke;struct D{uptr res,size;void*copy;void*dispose;}*d;};
id blockCopy(id b){if(!b)return b;Block*k=(Block*)b;auto*c=info(k->isa);if(!c||c->name!="__NSStackBlock")return b;Block*n=(Block*)malloc(k->d->size+16);memcpy((void*)n,k,k->d->size);n->isa=hostClass("__NSMallocBlock");if(k->flags&(1<<25))((void(*)(void*,void*))k->d->copy)(n,k);return n;}
struct Byref{void*isa;Byref*fwd;int flags;uint32_t size;void*copy;void*dispose;};
static void blockAssign(void**dst,void*obj,int f){f&=0x1f;if(f==7)*dst=blockCopy(obj);else if(f==3)*dst=retain(obj);else if(f&8){Byref*s=((Byref*)obj)->fwd;if(!(s->flags&(1<<24))){Byref*n=(Byref*)malloc(s->size+16);memcpy((void*)n,s,s->size);n->flags|=1<<24;n->fwd=n;s->fwd=n;if(s->flags&(1<<25))((void(*)(void*,void*))s->copy)(n,s);s=n;}*dst=s;}else*dst=obj;}
static void blockDispose(void*,int){}
static id setProp(id self,SEL,ptrdiff_t off,id v,bool copy){id*p=(id*)((char*)self+off);v=copy&&isBlock(v)?blockCopy(v):retain(v);id o=*p;*p=v;release(o);return nullptr;}
static id toCopy(id v){return isBlock(v)?blockCopy(v):retain(v);}
void setupObjC(){
 hostClass("NSObject");constCls=hostClass("__NSCFConstantString","NSString");for(auto b:{"__NSStackBlock","__NSGlobalBlock","__NSMallocBlock"})hostClass(b);
 #define D(c,s,...) def(c,s,F(+__VA_ARGS__))
 D("NSObject","+alloc",[](id c,SEL)->id{id o=newObj((GClass*)c);cxxAll(o,".cxx_construct");return o;});D("NSObject","+new",[](id c,SEL)->id{return msg(msg(c,"alloc"),"init");});D("NSObject","+class",[](id c,SEL)->id{return c;});D("NSObject","+initialize",[](id,SEL){});D("NSObject","+load",[](id,SEL){});
 D("NSObject","init",[](id o,SEL)->id{return o;});D("NSObject","class",[](id o,SEL)->id{return classOf(o);});D("NSObject","retain",[](id o,SEL)->id{return retain(o);});D("NSObject","release",[](id o,SEL){release(o);});D("NSObject","autorelease",[](id o,SEL)->id{return autorelease(o);});D("NSObject","copy",[](id o,SEL)->id{return retain(o);});D("NSObject","self",[](id o,SEL)->id{return o;});D("NSObject","retainCount",[](id o,SEL)->uptr{return isClass(o)||isConst(o)?1:hdr(o)->rc;});
 D("NSObject","dealloc",[](id o,SEL){Hdr*h=hdr(o);cxxAll(o,".cxx_destruct");if(h->st){if(isKind(o,"NSDictionary")){for(auto&k:h->st->kv){release(k.first);release(k.second);}}else if(isKind(o,"NSArray")||isKind(o,"NSSet"))for(id x:h->st->arr)release(x);delete h->st;}h->magic=0xdead;free(h);});D("NSObject",".cxx_destruct",[](id,SEL){});D("NSObject",".cxx_construct",[](id o,SEL)->id{return o;});
 D("NSObject","respondsToSelector:",[](id o,SEL,SEL s)->uptr{return responds(classOf(o),s);});D("NSObject","isKindOfClass:",[](id o,SEL,id c)->uptr{auto*i=info(c);return i&&isKind(o,i->name.c_str());});D("NSObject","isEqual:",[](id a,SEL,id b)->uptr{return a==b;});D("NSObject","hash",[](id a,SEL)->uptr{return(uptr)a>>4;});
 D("NSObject","performSelector:withObject:",[](id o,SEL,SEL s,id a)->id{return((id(*)(id,SEL,id))hsa_lookup(o,s))(o,s,a);});D("NSObject","performSelector:",[](id o,SEL,SEL s)->id{return((id(*)(id,SEL))hsa_lookup(o,s))(o,s);});
 D("NSObject","performSelectorOnMainThread:withObject:waitUntilDone:",[](id o,SEL,SEL s,id a,int)->id{retain(o);retain(a);mainPost([=]{((id(*)(id,SEL,id))hsa_lookup(o,s))(o,s,a);release(a);release(o);});return nullptr;});D("NSObject","performSelectorInBackground:withObject:",[](id,SEL,SEL s,id)->id{LOG("background selector %s ignored",s);return nullptr;});D("NSObject","description",[](id o,SEL)->id{return autorelease(str("<"+className(o)+">"));});
 for(auto b:{"__NSStackBlock","__NSGlobalBlock","__NSMallocBlock"}){D(b,"copy",[](id o,SEL)->id{return blockCopy(o);});D(b,"retain",[](id o,SEL)->id{return blockCopy(o);});D(b,"release",[](id,SEL){});}
 hostClass("NSAutoreleasePool");D("NSAutoreleasePool","init",[](id o,SEL)->id{st(o)->p=poolPush();return o;});D("NSAutoreleasePool","release",[](id o,SEL){poolPop(st(o)->p);});D("NSAutoreleasePool","drain",[](id o,SEL){poolPop(st(o)->p);});
 #define A(...) alignThunk(F(+__VA_ARGS__))
 addSyms({{"_objc_msgSend",F(hsa_msgSend)},{"_objc_msgSend_stret",F(hsa_msgSend_stret)},{"_objc_msgSendSuper2",F(hsa_msgSendSuper2)},
 {"_objc_retain",A([](id o)->id{return retain(o);})},{"_objc_release",A([](id o){release(o);})},{"_objc_autorelease",A([](id o)->id{return autorelease(o);})},{"_objc_autoreleaseReturnValue",A([](id o)->id{return autorelease(o);})},{"_objc_retainAutoreleasedReturnValue",A([](id o)->id{return retain(o);})},{"_objc_retainAutoreleaseReturnValue",A([](id o)->id{return autorelease(retain(o));})},
 {"_objc_storeStrong",A([](id*p,id v){retain(v);id o=*p;*p=v;release(o);})},{"_objc_storeWeak",A([](id*p,id v)->id{*p=v;return v;})},{"_objc_loadWeakRetained",A([](id*p)->id{return retain(*p);})},{"_objc_destroyWeak",A([](id*p){*p=nullptr;})},
 {"_objc_autoreleasePoolPush",A([]()->void*{return poolPush();})},{"_objc_autoreleasePoolPop",A([](void*p){poolPop(p);})},{"_objc_enumerationMutation",A([](id){LOG("enumeration mutation");})},{"_objc_sync_enter",A([](id)->int{mx.lock();return 0;})},{"_objc_sync_exit",A([](id)->int{mx.unlock();return 0;})},
 {"_objc_getProperty",A([](id s,SEL,ptrdiff_t o,int)->id{return*(id*)((char*)s+o);})},
 {"_objc_setProperty_atomic",A([](id s,SEL c,id v,ptrdiff_t o){setProp(s,c,o,v,false);})},{"_objc_setProperty_nonatomic",A([](id s,SEL c,id v,ptrdiff_t o){setProp(s,c,o,v,false);})},{"_objc_setProperty_atomic_copy",A([](id s,SEL c,id v,ptrdiff_t o){setProp(s,c,o,toCopy(v),false);})},{"_objc_setProperty_nonatomic_copy",A([](id s,SEL c,id v,ptrdiff_t o){setProp(s,c,o,toCopy(v),false);})},
 {"__Block_object_assign",A([](void**d,void*o,int f){blockAssign(d,o,f);})},{"__Block_object_dispose",A([](void*o,int f){blockDispose(o,f);})},{"__NSConcreteStackBlock",hostClass("__NSStackBlock")},{"__NSConcreteGlobalBlock",hostClass("__NSGlobalBlock")},{"___objc_personality_v0",F(hsa_ret0)},{"___CFConstantStringClassReference",constCls}});
 static uptr emptyCache[4];addSyms({{"__objc_empty_cache",emptyCache}});}
