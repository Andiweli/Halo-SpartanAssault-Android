#include "hsa.h"
#include <elf.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
uptr g_base,g_slide,g_end,g_text0,g_text1; static uptr lo=~(uptr)0,hi;
static uint8_t*file; static struct Seg{char n[17];uptr vm,vs,fo,fs;int prot;}seg[10]; static int ns;
static uint32_t symoff,nsyms,stroff,dyi[10]; static uptr entryoff; static std::map<std::string,std::pair<uptr,uptr>>sect;
static std::unordered_map<std::string,void*>syms; static std::unordered_map<std::string,void*>resolved; static std::unordered_map<std::string,uptr>gsyms; static std::vector<std::string>unimpl; static std::vector<int>unimplCount;
static uint32_t*code; static size_t cpos; static const size_t CODE=1<<20;
static uint32_t*allocCode(int words){if(!code){code=(uint32_t*)mmap(0,CODE,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(code==MAP_FAILED)LOG("code mmap failed %s",strerror(errno));}uint32_t*c=code+cpos;cpos+=(words+3)&~3;return c;}
static void flush(uint32_t*c,int n){__builtin___clear_cache((char*)c,(char*)(c+n));}
static void*jumpThunk(void*via,uptr val,bool cond){uint32_t*c=allocCode(8);
#ifdef __aarch64__
 c[0]=0x580000b0; // ldr x16,[pc,#20]  -> val (c+5 unaligned ok? use c+6)
 c[0]=0x580000d0; // ldr x16, c+6 (24 bytes)
 c[1]=0x58000091; // ldr x17, c+... (patched below)
 // layout: 0:ldr x16,=val 1:ldr x17,=via 2:br x17 3:nop 4..5:val 6..7:via
 c[0]=0x58000090; c[1]=0x580000b1; c[2]=0xd61f0220; c[3]=0xd503201f; memcpy(c+4,&val,8);uptr v=(uptr)via;memcpy(c+6,&v,8);flush(c,8);
#else
 int k=0; if(cond){c[k++]=0xe31d0007; /*tst sp,#7*/ c[k++]=0x059ff008; /*ldreq pc,[pc,#8] -> c+5*/ c[k++]=0xe59fc004; /*ldr r12,[pc,#4] -> c+5*/ c[k++]=0xe59ff004; /*ldr pc,[pc,#4] -> c+6*/ c[k++]=0; c[5]=val;c[6]=(uptr)via;}
 else{c[0]=0xe59fc000; /*ldr r12,[pc] -> c+2*/ c[1]=0xe59ff000; /*ldr pc,[pc] -> c+3*/ c[2]=val;c[3]=(uptr)via;}
 flush(c,8);
#endif
 return c;}
void*alignThunk(void*fn){
#ifdef __aarch64__
 return fn;
#else
 return jumpThunk(F(hsa_align_slow),(uptr)fn,true);
#endif
}
void*variadic(void*h){return jumpThunk(F(hsa_va_tramp),(uptr)h,false);}
static void*unimplThunk(const std::string&n){unimpl.push_back(n);unimplCount.push_back(0);uptr i=unimpl.size()-1;
#ifdef __aarch64__
 // hsa_unimpl wants the index in w17: ldr x17,=idx ; ldr x16,=fn ; br x16
 uint32_t*c=allocCode(8);c[0]=0x58000091;c[1]=0x580000b0;c[2]=0xd61f0200;c[3]=0xd503201f;memcpy(c+4,&i,8);uptr v=(uptr)F(hsa_unimpl);memcpy(c+6,&v,8);flush(c,8);return c;
#else
 return jumpThunk(F(hsa_unimpl),i,false);
#endif
}
extern "C" void hsa_unimpl_log(int i){if(unimplCount[i]++<2){LOG("UNIMPLEMENTED %s",unimpl[i].c_str());}}
void addSyms(const std::initializer_list<std::pair<const char*,void*>>&l){for(auto&p:l)syms[p.first]=p.second;}
// dlsym of old Android versions (seen on 4.1) refuses weak symbols, and most of libc++ is weak: search the table of the library itself.
static void*weakSymbol(void*lib,const char*n){
#ifdef __aarch64__
 typedef Elf64_Ehdr Eh;typedef Elf64_Phdr Ph;typedef Elf64_Dyn Dy;typedef Elf64_Sym Sy;
#else
 typedef Elf32_Ehdr Eh;typedef Elf32_Phdr Ph;typedef Elf32_Dyn Dy;typedef Elf32_Sym Sy;
#endif
 static std::unordered_map<std::string,void*>all;if(all.empty()){all[""]=nullptr;void*k=dlsym(lib,"_ZNSt6__ndk16localeC1Ev");Dl_info di;if(!k||!dladdr(k,&di)||!di.dli_fbase){LOG("libc++ not found in memory");return nullptr;}
  char*b=(char*)di.dli_fbase;Eh*e=(Eh*)b;Ph*ph=(Ph*)(b+e->e_phoff);Dy*d=nullptr;for(int i=0;i<e->e_phnum;i++)if(ph[i].p_type==PT_DYNAMIC)d=(Dy*)(b+ph[i].p_vaddr);
  const Sy*st=nullptr;const char*str=nullptr;const uint32_t*hash=nullptr;for(;d&&d->d_tag;d++){char*q=b+d->d_un.d_ptr;if(d->d_tag==DT_SYMTAB)st=(Sy*)q;else if(d->d_tag==DT_STRTAB)str=q;else if(d->d_tag==DT_HASH)hash=(uint32_t*)q;}
  if(st&&str&&hash)for(uint32_t i=1;i<hash[1];i++)if(st[i].st_shndx&&(st[i].st_info>>4)==STB_WEAK)all[str+st[i].st_name]=b+st[i].st_value;LOG("libc++: %d weak symbols",(int)all.size()-1);}
 auto i=all.find(n);return i==all.end()?nullptr:i->second;}
void*resolveSymbol(const char*n){auto it=resolved.find(n);if(it!=resolved.end())return it->second;void*r=nullptr;auto s=syms.find(n);
 if(s!=syms.end())r=s->second;
 else if(!strncmp(n,"_OBJC_CLASS_$_",14))r=hostClass(n+14);
 else if(!strncmp(n,"_OBJC_METACLASS_$_",18))r=(void*)hostClass(n+18)->isa;
 else if(strstr(n,"St3__1")){std::string m=n+1;size_t p=m.find("St3__1");m.replace(p,6,"St6__ndk1");p=m.find("11__mbstate_t");if(p!=std::string::npos)m.replace(p,13,"9mbstate_t");static void*lib=dlopen("libc++_shared.so",RTLD_NOW);r=dlsym(lib,m.c_str());if(!r)r=weakSymbol(lib,m.c_str());if(!r)r=dlsym(RTLD_DEFAULT,m.c_str());if(!r)LOG("no libc++ symbol %s",m.c_str());else if(m.rfind("2idE")!=m.size()-4&&m.compare(0,4,"_ZTV")&&m.compare(0,4,"_ZTI")&&m.compare(0,4,"_ZTT"))r=alignThunk(r);}
 else if(strstr(n,"Notification")||strstr(n,"_kCF")||strstr(n,"_kSec")||strstr(n,"_kEAGL")||strstr(n,"_kCV")||strstr(n,"_NS")||strstr(n,"_AVMediaType")||strstr(n,"_SKStore")||strstr(n,"_kCM")){void**v=(void**)calloc(1,64);v[0]=str(n+1);r=v;} // string constants
 if(!r)r=unimplThunk(n);
 resolved[n]=r;return r;}
static uint64_t uleb(const uint8_t*&p){uint64_t r=0;int s=0;uint8_t b;do{b=*p++;r|=(uint64_t)(b&127)<<s;s+=7;}while(b&128);return r;}
static int64_t sleb(const uint8_t*&p){int64_t r=0;int s=0;uint8_t b;do{b=*p++;r|=(int64_t)(b&127)<<s;s+=7;}while(b&128);if(s<64&&(b&64))r|=-((int64_t)1<<s);return r;}
static void rebase(){const uint8_t*p=file+dyi[0],*e=p+dyi[1];int s=0;uptr o=0;const uptr W=sizeof(uptr);auto one=[&]{*(uptr*)(seg[s].vm+g_slide+o)+=g_slide;o+=W;};
 while(p<e){uint8_t b=*p++;int im=b&15;uint64_t n,k;switch(b&0xf0){case 0:return;case 0x10:break;case 0x20:s=im;o=uleb(p);break;case 0x30:o+=uleb(p);break;case 0x40:o+=im*W;break;case 0x50:n=im;while(n--)one();break;case 0x60:n=uleb(p);while(n--)one();break;case 0x70:one();o+=uleb(p);break;case 0x80:n=uleb(p);k=uleb(p);while(n--){one();o+=k;}break;}}}
static void bindAll(uint32_t off,uint32_t sz,int kind){const uint8_t*p=file+off,*e=p+sz;int s=0;uptr o=0;const char*nm="";int64_t add=0;const uptr W=sizeof(uptr);
 auto one=[&]{uptr*d=(uptr*)(seg[s].vm+g_slide+o);if(kind==2){auto g=gsyms.find(nm);if(g!=gsyms.end()){*d=g->second+add;o+=W;return;}}*d=(uptr)resolveSymbol(nm)+add;o+=W;};
 while(p<e){uint8_t b=*p++;int im=b&15;uint64_t n,k;switch(b&0xf0){case 0:if(kind!=1)return;break;case 0x20:uleb(p);break;case 0x40:nm=(const char*)p;p+=strlen(nm)+1;break;case 0x60:add=sleb(p);break;case 0x70:s=im;o=uleb(p);break;case 0x80:o+=uleb(p);break;case 0x90:one();break;case 0xa0:one();o+=uleb(p);break;case 0xb0:one();o+=im*W;break;case 0xc0:n=uleb(p);k=uleb(p);while(n--){one();o+=k;}break;default:break;}}}
bool isGuest(uptr a){return a>=g_text0&&a<g_text1;}
void*guestSymbol(const char*n){auto g=gsyms.find(n);return g==gsyms.end()?nullptr:(void*)g->second;}
bool loadImage(const char*path){int fd=open(path,O_RDONLY);if(fd<0){LOG("cannot open %s: %s",path,strerror(errno));return false;}struct stat sb;fstat(fd,&sb);uint8_t*m=(uint8_t*)mmap(0,sb.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);if(m==MAP_FAILED)return false;
 auto be=[&](size_t o){return __builtin_bswap32(*(uint32_t*)(m+o));};file=m;
#ifdef __aarch64__
 const uint32_t want=0x0100000c,magic=0xfeedfacf;
#else
 const uint32_t want=12,magic=0xfeedface;
#endif
 if(be(0)==0xcafebabe){int n=be(4);bool ok=false;for(int i=0;i<n;i++)if(be(8+i*20)==want){file=m+be(8+i*20+8);ok=true;}if(!ok){LOG("no code for this processor in the file");return false;}}
 uint32_t*h=(uint32_t*)file;if(h[0]!=magic){LOG("bad magic %x",h[0]);return false;}
#ifdef __aarch64__
 uint8_t*p=file+32;
#else
 uint8_t*p=file+28;
#endif
 for(uint32_t i=0;i<h[4];i++){uint32_t*q=(uint32_t*)p;
  if(q[0]==0x2c||q[0]==0x21){if(q[4]){LOG("file is encrypted");return false;}}
#ifdef __aarch64__
  if(q[0]==0x19){uint64_t*l=(uint64_t*)(p+24);Seg&s=seg[ns++];memcpy(s.n,p+8,16);s.vm=l[0];s.vs=l[1];s.fo=l[2];s.fs=l[3];s.prot=q[15];uint32_t k=q[16];uint8_t*z=p+72;for(uint32_t j=0;j<k;j++,z+=80)sect[std::string((char*)z,strnlen((char*)z,16))]={*(uint64_t*)(z+32),*(uint64_t*)(z+40)};
#else
  if(q[0]==1){Seg&s=seg[ns++];memcpy(s.n,p+8,16);s.vm=q[6];s.vs=q[7];s.fo=q[8];s.fs=q[9];s.prot=q[11];uint32_t k=q[12];uint8_t*z=p+56;for(uint32_t j=0;j<k;j++,z+=68)sect[std::string((char*)z,strnlen((char*)z,16))+(memcmp(z+16,"__DATA",6)?"":"/D")]={*(uint32_t*)(z+32),*(uint32_t*)(z+36)};
#endif
   if(strcmp(s.n,"__PAGEZERO")){if(s.vm<lo)lo=s.vm;if(s.vm+s.vs>hi)hi=s.vm+s.vs;}}
  else if(q[0]==0x80000022||q[0]==0x22)memcpy(dyi,q+2,40);else if(q[0]==2){symoff=q[2];nsyms=q[3];stroff=q[4];}else if(q[0]==0x80000028)entryoff=*(uint64_t*)(q+2);p+=q[1];}
 uint8_t*a=(uint8_t*)mmap(0,hi-lo+0x8000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(a==MAP_FAILED)return false;g_base=((uptr)a+0x3fff)&~(uptr)0x3fff;g_slide=g_base-lo;g_end=g_base+(hi-lo);
 for(int i=0;i<ns;i++){if(seg[i].fs&&strcmp(seg[i].n,"__PAGEZERO"))memcpy((void*)(seg[i].vm+g_slide),file+seg[i].fo,seg[i].fs);if(!strcmp(seg[i].n,"__TEXT")){g_text0=seg[i].vm+g_slide;g_text1=g_text0+seg[i].vs;}}
 const uptr W=sizeof(uptr);for(uint32_t i=0;i<nsyms;i++){uint8_t*q=file+symoff+i*(8+W);uint8_t ty=q[4];if((ty&0x0e)!=0x0e||(ty&0xe0))continue;uptr v=*(uptr*)(q+8);
#ifndef __aarch64__
  if(*(uint16_t*)(q+6)&8)v|=1;
#endif
  gsyms[(char*)file+stroff+*(uint32_t*)q]=v+g_slide;}
 rebase();bindAll(dyi[2],dyi[3],0);bindAll(dyi[6],dyi[7],1);bindAll(dyi[4],dyi[5],2);
 LOG("image at %p, %u bytes, %d functions without replacement",(void*)g_base,(unsigned)(hi-lo),(int)unimpl.size());
 std::string l;for(auto&u:unimpl){l+=u+" ";if(l.size()>800){LOG("missing: %s",l.c_str());l.clear();}}if(l.size())LOG("missing: %s",l.c_str());
 patchCode((char*)g_text0,g_text1-g_text0);if(mprotect((void*)g_text0,g_text1-g_text0,PROT_READ|PROT_EXEC)){LOG("mprotect: %s",strerror(errno));return false;}__builtin___clear_cache((char*)g_text0,(char*)g_text1);
 auto S=[&](const char*n){auto i=sect.find(n);
#ifndef __aarch64__
  if(i==sect.end())i=sect.find(std::string(n)+"/D");
#endif
  return i==sect.end()?std::pair<uptr,uptr>(0,0):std::pair<uptr,uptr>(i->second.first+g_slide,i->second.second/W);};
 auto c=S("__objc_classlist");registerGuestClasses(c.first,c.second);return true;}
static std::pair<uptr,uptr>secp(const char*n){auto i=sect.find(n);if(i==sect.end())i=sect.find(std::string(n)+"/D");if(i==sect.end())return{0,0};return{i->second.first+g_slide,i->second.second/sizeof(uptr)};}
void runInitialisers(){auto l=secp("__objc_nlclslist");callLoads(l.first,l.second);auto m=secp("__mod_init_func");static const char*av[]={"Game",nullptr};for(uptr i=0;i<m.second;i++)((void(*)(int,const char**,const char**,const char**))((uptr*)m.first)[i])(1,av,av+1,av+1);LOG("%d initialisers done",(int)m.second);}
uptr guestEntry(){uptr v=g_text0+entryoff;
#ifndef __aarch64__
 v|=1;
#endif
 return v;}
void backtraceLog(uptr pc,uptr lr,uptr sp){auto w=[&](uptr a){char b[96];if(a>=g_base&&a<g_end)snprintf(b,96,"img %lx",(unsigned long)(a-g_slide));else{Dl_info i;if(dladdr((void*)a,&i)&&i.dli_fname)snprintf(b,96,"%s+%lx %s",strrchr(i.dli_fname,'/')?strrchr(i.dli_fname,'/')+1:i.dli_fname,(unsigned long)(a-(uptr)i.dli_fbase),i.dli_sname?i.dli_sname:"");else snprintf(b,96,"%lx",(unsigned long)a);}return std::string(b);};
 LOG("CRASH pc %s | lr %s",w(pc).c_str(),w(lr).c_str());std::string l;int n=0;for(uptr*s=(uptr*)(sp&~(uptr)(sizeof(uptr)-1));n<24&&s<(uptr*)sp+1500;s++){uptr a=*s;bool hit=false;if(a>g_text0+0x4000&&a<g_text1){
#ifdef __aarch64__
  uint32_t i=*(uint32_t*)((a&~3)-4);hit=!(a&3)&&((i>>26)==0x25||(i&0xfffffc1f)==0xd63f0000);
#else
  if(a&1){uint16_t*t=(uint16_t*)(a-1);hit=((t[-2]&0xf800)==0xf000&&(t[-1]&0xc000)==0xc000)||(t[-1]&0xff87)==0x4780;}
#endif
 }if(hit){char b[24];snprintf(b,24,"%lx ",(unsigned long)((a&~(uptr)1)-g_slide));l+=b;n++;}}LOG("stack: %s",l.c_str());}
