// First start: reads the IPA (iOS 1.1.1), checks it and stores the game files, textures already converted for this device.
#include "hsa.h"
#include <jni.h>
#include <zlib.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <atomic>
#include <mutex>
#include <set>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
bool dxtImportOpen(const std::string&f);bool dxtImport(uint8_t*q,int w,int h,int levels,int faces,bool two);void dxtClose();
typedef std::vector<uint8_t> Bytes;
// results, the texts are in strings.xml (import_error_<n>)
enum{OK=0,RUNNING=1,NOT_IPA=2,OTHER_GAME=3,OTHER_VERSION=4,ENCRYPTED=5,DAMAGED=6,NO_SPACE=7,WRITE_FAILED=8,NOT_LOCAL=9};
static std::atomic<int>result{OK};static std::atomic<long long>doneB,totalB;static std::atomic<bool>cancel;
struct Entry{std::string name;uint32_t crc,csize,size,off;int method;};
static bool rd(int fd,void*p,size_t n,off64_t at){uint8_t*b=(uint8_t*)p;while(n){ssize_t r=pread64(fd,b,n,at);if(r<=0){if(r<0&&errno==EINTR)continue;return false;}b+=r;n-=r;at+=r;}return true;}
static uint32_t u16(const uint8_t*p){return p[0]|p[1]<<8;}static uint32_t u32(const uint8_t*p){return u16(p)|u16(p+2)<<16;}static uint32_t be(const uint8_t*p){return(uint32_t)p[0]<<24|p[1]<<16|p[2]<<8|p[3];}
static int listZip(int fd,std::vector<Entry>&v){off64_t n=lseek64(fd,0,SEEK_END);if(n<0)return NOT_LOCAL;if(n<100)return NOT_IPA;size_t t=n<66000?(size_t)n:66000;Bytes b(t);if(!rd(fd,b.data(),t,n-t))return NOT_LOCAL;long e=-1;for(long i=(long)t-22;i>=0;i--)if(u32(&b[i])==0x06054b50){e=i;break;}if(e<0)return NOT_IPA;
 uint32_t cnt=u16(&b[e+10]),sz=u32(&b[e+12]),at=u32(&b[e+16]);if(at==0xffffffff||(off64_t)at+sz>n)return NOT_IPA;Bytes c(sz);if(!rd(fd,c.data(),sz,at))return DAMAGED;size_t p=0;for(uint32_t i=0;i<cnt;i++){if(p+46>sz||u32(&c[p])!=0x02014b50)return DAMAGED;uint32_t l=u16(&c[p+28]);if(p+46+l>sz)return DAMAGED;v.push_back({std::string((char*)&c[p+46],l),u32(&c[p+16]),u32(&c[p+20]),u32(&c[p+24]),u32(&c[p+42]),(int)u16(&c[p+10])});p+=46+l+u16(&c[p+30])+u16(&c[p+32]);}return OK;}
static bool inflateAll(const uint8_t*in,size_t n,Bytes&out,size_t size,int bits){out.resize(size);z_stream z;memset(&z,0,sizeof z);if(inflateInit2(&z,bits)!=Z_OK)return false;uint8_t dummy;z.next_in=(Bytef*)in;z.avail_in=n;z.next_out=size?out.data():&dummy;z.avail_out=size;int r=inflate(&z,Z_FINISH);bool ok=r==Z_STREAM_END&&z.total_out==size;inflateEnd(&z);return ok;}
static bool readEntry(int fd,const Entry&e,Bytes&out){uint8_t h[30];if(!rd(fd,h,30,e.off)||u32(h)!=0x04034b50)return false;off64_t at=(off64_t)e.off+30+u16(h+26)+u16(h+28);if(e.method==0){out.resize(e.size);if(e.size&&!rd(fd,out.data(),e.size,at))return false;}else if(e.method==8){Bytes c(e.csize);if(!rd(fd,c.data(),e.csize,at)||!inflateAll(c.data(),c.size(),out,e.size,-15))return false;}else return false;return crc32(crc32(0,nullptr,0),out.data(),out.size())==e.crc;}
// Written straight to its place: import.ok comes last, without it everything is imported again. (A rename for each of the 1600 files took longer than all of the writing.)
static int writeFile(const std::string&f,const Bytes&b){int o=open(f.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0666);if(o<0)return errno==ENOSPC?NO_SPACE:WRITE_FAILED;size_t p=0;while(p<b.size()){ssize_t r=write(o,b.data()+p,b.size()-p);if(r<=0){int e=errno;if(r<0&&e==EINTR)continue;close(o);return e==ENOSPC?NO_SPACE:WRITE_FAILED;}p+=r;}return close(o)?WRITE_FAILED:OK;}
// The program itself: right version, not encrypted, code unchanged (the patches and addresses belong to exactly this code).
static int checkBinary(const Bytes&b){
#ifdef __aarch64__
 const uint32_t cpu=0x100000c,seg=0x19,text=0x8710670f;const int hd=32,sh=72,ss=80,so=48;
#else
 const uint32_t cpu=12,seg=1,text=0x794381fd;const int hd=28,sh=56,ss=68,so=40;
#endif
 size_t o=0;if(b.size()<4096)return DAMAGED;if(be(&b[0])==0xcafebabe){bool ok=false;for(uint32_t i=0;i<be(&b[4])&&i<8;i++)if(be(&b[8+i*20])==cpu){o=be(&b[16+i*20]);ok=true;}if(!ok)return OTHER_VERSION;}else if(u32(&b[4])!=cpu)return OTHER_VERSION;
 if(o+hd+20>b.size())return DAMAGED;size_t p=o+hd;uint32_t n=u32(&b[o+16]);int r=OTHER_VERSION;for(uint32_t i=0;i<n&&p+sh<b.size();i++){uint32_t c=u32(&b[p]),l=u32(&b[p+4]);if((c==0x2c||c==0x21)&&u32(&b[p+16]))return ENCRYPTED;
  if(c==seg)for(size_t z=p+sh;z+ss<=p+l&&z+ss<=b.size();z+=ss)if(!memcmp(&b[z],"__text\0",7)){size_t f=o+u32(&b[z+so]),s=u32(&b[z+(hd==32?40:36)]);if(f+s>b.size())return DAMAGED;if((uint32_t)crc32(crc32(0,nullptr,0),&b[f],s)==text)r=OK;}
  p+=l;}return r;}
static bool knowsDxt(){EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);if(!eglInitialize(d,nullptr,nullptr))return false;EGLint a[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_NONE},n=0,c[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE},p[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};EGLConfig g;if(!eglChooseConfig(d,a,&g,1,&n)||!n)return false;EGLContext x=eglCreateContext(d,g,EGL_NO_CONTEXT,c);EGLSurface s=eglCreatePbufferSurface(d,g,p);bool r=false;if(eglMakeCurrent(d,s,s,x)){const char*e=(const char*)glGetString(GL_EXTENSIONS);bool pvr=e&&strstr(e,"GL_IMG_texture_compression_pvrtc");r=e&&!pvr&&(strstr(e,"texture_compression_s3tc")||strstr(e,"GL_EXT_texture_compression_dxt5"));LOG("import on %s, DXT %d",glGetString(GL_RENDERER),r);}eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroySurface(d,s);eglDestroyContext(d,x);return r;}
// Converts every PVRTC texture in d; found: how many. False: could not write the textures.
static bool convert(Bytes&d,size_t n,int threads,size_t&found){
 struct T{size_t at;int w,h,l,f;bool two;};std::vector<T>v;for(size_t p=0;p+52<d.size();){uint8_t*q=(uint8_t*)memmem(&d[p],d.size()-p,"PVR\3",4);if(!q)break;size_t o=q-d.data();p=o+4;if(o+52>d.size())break;uint32_t pf=u32(q+8),pf2=u32(q+12),h=u32(q+24),w=u32(q+28),s=u32(q+36),f=u32(q+40),l=u32(q+44),m=u32(q+48);if(pf2||pf>3||!w||!h||w>4096||h>4096||!l||l>13||f<1||f>6||s>1||m>65536)continue;
  size_t z=0;bool two=pf<2;for(uint32_t i=0;i<l;i++){size_t x=w>>i?w>>i:1,y=h>>i?h>>i:1;z+=(x<(two?16u:8u)?(two?16:8):x)*(y<8?8:y)*(two?2:4)/8*f;}if(o+52+m+z>d.size())continue;v.push_back({o+52+m,(int)w,(int)h,(int)l,(int)f,two});p=o+52+m+z;}
 found=v.size();if(v.empty())return true;std::atomic<size_t>next{0};std::atomic<bool>ok{true};long long part=n;std::vector<std::thread>t;for(int i=0;i<threads;i++)t.emplace_back([&]{size_t k;while(ok&&!cancel&&(k=next++)<v.size()){const T&x=v[k];if(!dxtImport(&d[x.at],x.w,x.h,x.l,x.f,x.two))ok=false;doneB+=part/(long long)v.size();}});for(auto&x:t)x.join();doneB-=part/(long long)v.size()*(long long)v.size();return ok;}
// A package (.gz): unpack, convert, pack again.
static bool package(Bytes&gz,int threads){size_t n=gz.size(),found=0;if(n<18||gz[0]!=31||gz[1]!=139)return true;Bytes d;if(!inflateAll(gz.data(),n,d,u32(&gz[n-4]),31)){LOG("package not unpacked, kept as it is");return true;}
 if(!convert(d,n,threads,found))return false;if(!found||cancel)return true;
 z_stream z;memset(&z,0,sizeof z);if(deflateInit2(&z,1,Z_DEFLATED,31,8,Z_DEFAULT_STRATEGY)!=Z_OK)return true;gz.clear();z.next_in=d.data();z.avail_in=d.size();int r;do{size_t o=gz.size();gz.resize(o+(1<<20));z.next_out=&gz[o];z.avail_out=1<<20;r=deflate(&z,Z_FINISH);gz.resize(o+(1<<20)-z.avail_out);}while(r==Z_OK||r==Z_BUF_ERROR);deflateEnd(&z);return r==Z_STREAM_END;}
static int run(int fd,const std::string&dir){std::vector<Entry>all,v;int r=listZip(fd,all);if(r)return r;std::string app;for(auto&e:all)if(e.name.compare(0,8,"Payload/")==0&&e.name.size()>15&&e.name.compare(e.name.size()-15,15,".app/Info.plist")==0&&e.name.find('/',8)==e.name.size()-11)app=e.name.substr(0,e.name.size()-10);if(app.empty())return NOT_IPA;
 long long total=0;const Entry*bin=nullptr;for(auto&e:all){if(e.name.compare(0,app.size(),app)||e.name.back()=='/')continue;std::string n=e.name.substr(app.size());if(n.find("..")!=n.npos||n[0]=='/')return NOT_IPA;if(n.compare(0,14,"_CodeSignature")==0||n.compare(0,7,"SC_Info")==0||n.compare(0,7,"Default")==0||(n.compare(0,4,"Icon")==0&&n.find(".png")!=n.npos))continue;if(n=="Info.plist"){Bytes b;if(!readEntry(fd,e,b))return DAMAGED;std::string s((char*)b.data(),b.size());if(s.find("com.microsoft.spartanassault")==s.npos)return OTHER_GAME;if(s.find("1.1.1")==s.npos)return OTHER_VERSION;}
  Entry x=e;x.name=n;v.push_back(x);total+=e.csize;}
 for(auto&e:v)if(e.name=="Game")bin=&e;if(!bin)return OTHER_GAME;Bytes b;if(!readEntry(fd,*bin,b))return DAMAGED;if((r=checkBinary(b)))return r;
 std::string out=dir+"/Game.app",tex=dir+"/textures.bin";unlink((dir+"/import.ok").c_str());mkdir(out.c_str(),0777);bool dxt=knowsDxt();
 // what is there already is replaced and counts as free
 long long have=0,need=dxt?640ll<<20:700ll<<20;struct stat s;for(auto&e:v)if(!stat((out+"/"+e.name).c_str(),&s))have+=s.st_size;if(!stat(tex.c_str(),&s))have+=s.st_size;struct statvfs f;if(!statvfs(dir.c_str(),&f)){long long fr=(long long)f.f_bavail*f.f_frsize;LOG("import: %lld MB free, %lld MB there",fr>>20,have>>20);if(fr+have<need)return NO_SPACE;}
 // start over: a half finished import leaves notes that belong to the old texture file
 dxtClose();unlink(tex.c_str());if(dxt&&!dxtImportOpen(tex))return WRITE_FAILED;totalB=total;int th=(int)std::thread::hardware_concurrency();if(FILE*c=fopen("/sys/devices/system/cpu/present","r")){int x=0,y=0;if(fscanf(c,"%d-%d",&x,&y)==2&&y+1>th)th=y+1;fclose(c);} // cores that sleep right now count too (Tegra 3)
 if(th<1)th=1;if(th>6)th=6;std::set<std::string>dirs;
 for(auto&e:v){if(cancel)return DAMAGED;long long before=doneB;for(size_t p=0;(p=e.name.find('/',p))!=e.name.npos;p++){std::string d=out+"/"+e.name.substr(0,p);if(dirs.insert(d).second)mkdir(d.c_str(),0777);}std::string to=out+"/"+e.name;if(!readEntry(fd,e,b)){LOG("damaged: %s",e.name.c_str());return DAMAGED;}
  if(dxt&&e.name.size()>3&&e.name.compare(e.name.size()-3,3,".gz")==0&&!package(b,th))return NO_SPACE;size_t found;if(dxt&&b.size()>52&&!memcmp(b.data(),"PVR\3",4)&&!convert(b,e.csize,th,found))return NO_SPACE; // a picture of the menus
  if((r=writeFile(to,b)))return r;doneB=before+e.csize;}
 dxtClose();Bytes ok;std::string t=std::string("1.1.1 ")+(dxt?"dxt":"original")+" 2\n";ok.assign(t.begin(),t.end());sync();return writeFile(dir+"/import.ok",ok);}
#define J(r,n) extern "C" JNIEXPORT r JNICALL Java_com_ast_halospartan_ImportActivity_##n
J(void,nStart)(JNIEnv*e,jclass,jint fd,jstring dir){if(result==RUNNING){close(fd);return;}const char*c=e->GetStringUTFChars(dir,nullptr);std::string d=c;e->ReleaseStringUTFChars(dir,c);result=RUNNING;doneB=0;totalB=0;cancel=false;std::thread([fd,d]{timespec a,b;clock_gettime(CLOCK_MONOTONIC,&a);int r=run(fd,d);close(fd);clock_gettime(CLOCK_MONOTONIC,&b);LOG("import result %d after %ld s",r,(long)(b.tv_sec-a.tv_sec));result=r;}).detach();}
J(jint,nResult)(JNIEnv*,jclass){return result;}
J(jint,nPermille)(JNIEnv*,jclass){long long t=totalB;return t?(jint)(doneB*1000/t):0;}
