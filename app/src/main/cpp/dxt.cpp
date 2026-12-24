// The game's PVRTC textures become DXT1/DXT5 for every chip that knows S3TC (Tegra 3, Adreno and others): 4 or 8 bits per pixel instead of 32.
// A converted texture is kept in one file, so the slow part happens only once.
#include "hsa.h"
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <mutex>
#include <zlib.h>
bool pvrtcDecode(const void*data,int w,int h,bool two,uint32_t*out);
static int to565(const float*c){auto q=[](float v,int m){int i=(int)(v*m/255.f+.5f);return i<0?0:i>m?m:i;};return q(c[0],31)<<11|q(c[1],63)<<5|q(c[2],31);}
static void from565(int v,int*c){int r=v>>11,g=v>>5&63,b=v&31;c[0]=r<<3|r>>2;c[1]=g<<2|g>>4;c[2]=b<<3|b>>2;}
// px: 16 pixels RGBA. Returns the squared error of the colour.
static int indices(const uint8_t*px,int c0,int c1,uint32_t&bits){int p[4][3];from565(c0,p[0]);from565(c1,p[1]);for(int k=0;k<3;k++){p[2][k]=(2*p[0][k]+p[1][k])/3;p[3][k]=(p[0][k]+2*p[1][k])/3;}bits=0;int err=0;
 for(int i=0;i<16;i++){int best=1<<30,bi=0;for(int j=0;j<4;j++){int d0=px[i*4]-p[j][0],d1=px[i*4+1]-p[j][1],d2=px[i*4+2]-p[j][2],d=d0*d0+d1*d1+d2*d2;if(d<best){best=d;bi=j;}}err+=best;bits|=(uint32_t)bi<<(2*i);}return err;}
static int colourBlock(const uint8_t*px,uint8_t*o){float m[3]={0,0,0};for(int i=0;i<16;i++)for(int k=0;k<3;k++)m[k]+=px[i*4+k];for(float&v:m)v/=16;float c[6]={0,0,0,0,0,0};for(int i=0;i<16;i++){float r=px[i*4]-m[0],g=px[i*4+1]-m[1],b=px[i*4+2]-m[2];c[0]+=r*r;c[1]+=r*g;c[2]+=r*b;c[3]+=g*g;c[4]+=g*b;c[5]+=b*b;}
 float a[3]={c[0]+c[1]+c[2],c[1]+c[3]+c[4],c[2]+c[4]+c[5]};if(fabsf(a[0])+fabsf(a[1])+fabsf(a[2])<1)a[0]=c[0]+1,a[1]=c[3]+1,a[2]=c[5]+1;
 for(int n=0;n<4;n++){float x=c[0]*a[0]+c[1]*a[1]+c[2]*a[2],y=c[1]*a[0]+c[3]*a[1]+c[4]*a[2],z=c[2]*a[0]+c[4]*a[1]+c[5]*a[2],l=fabsf(x);if(fabsf(y)>l)l=fabsf(y);if(fabsf(z)>l)l=fabsf(z);if(l<1e-6f)break;a[0]=x/l;a[1]=y/l;a[2]=z/l;}
 float l=a[0]*a[0]+a[1]*a[1]+a[2]*a[2],lo=0,hi=0;if(l>1e-9f)for(int i=0;i<16;i++){float t=((px[i*4]-m[0])*a[0]+(px[i*4+1]-m[1])*a[1]+(px[i*4+2]-m[2])*a[2])/l;if(t<lo)lo=t;if(t>hi)hi=t;}
 float e0[3],e1[3];for(int k=0;k<3;k++){e0[k]=m[k]+a[k]*hi;e1[k]=m[k]+a[k]*lo;}int c0=to565(e0),c1=to565(e1);uint32_t bits;int err=indices(px,c0,c1,bits);
 if(err>16&&c0!=c1){static const float w0[4]={1,0,2/3.f,1/3.f};float aa=0,bb=0,ab=0,ax[3]={0,0,0},bx[3]={0,0,0};for(int i=0;i<16;i++){float u=w0[bits>>(2*i)&3],v=1-u;aa+=u*u;bb+=v*v;ab+=u*v;for(int k=0;k<3;k++){ax[k]+=u*px[i*4+k];bx[k]+=v*px[i*4+k];}}float d=aa*bb-ab*ab;
  if(fabsf(d)>1e-4f){for(int k=0;k<3;k++){e0[k]=(ax[k]*bb-bx[k]*ab)/d;e1[k]=(bx[k]*aa-ax[k]*ab)/d;}int n0=to565(e0),n1=to565(e1);uint32_t nb;int ne=indices(px,n0,n1,nb);if(ne<err){err=ne;c0=n0;c1=n1;bits=nb;}}}
 if(c0<c1){int t=c0;c0=c1;c1=t;bits^=0x55555555;}else if(c0==c1)bits=0;o[0]=c0;o[1]=c0>>8;o[2]=c1;o[3]=c1>>8;memcpy(o+4,&bits,4);return err;}
static void alphaBlock(const uint8_t*px,uint8_t*o){int lo=255,hi=0;for(int i=0;i<16;i++){int a=px[i*4+3];if(a<lo)lo=a;if(a>hi)hi=a;}o[0]=hi;o[1]=lo;uint64_t b=0;if(hi>lo)for(int i=0;i<16;i++){int s=((px[i*4+3]-lo)*7*2+(hi-lo))/(2*(hi-lo));b|=(uint64_t)(s==7?0:s==0?1:8-s)<<(3*i);}for(int i=0;i<6;i++)o[2+i]=b>>(8*i);}
static size_t dxtSize(int w,int h,bool alpha){return(size_t)((w+3)/4)*((h+3)/4)*(alpha?16:8);}
static double encode(const uint32_t*in,int w,int h,bool alpha,uint8_t*o){double err=0;for(int y=0;y<h;y+=4)for(int x=0;x<w;x+=4){uint32_t b[16];for(int j=0;j<4;j++)for(int i=0;i<4;i++)b[j*4+i]=in[(y+j<h?y+j:h-1)*(size_t)w+(x+i<w?x+i:w-1)];if(alpha){alphaBlock((uint8_t*)b,o);o+=8;}err+=colourBlock((uint8_t*)b,o);o+=8;}return err/((double)((w+3)/4)*((h+3)/4)*48);}
// file: "HSATEX3\n", then for each texture level {key,size,alpha,raw,reserved} and the data, packed with zlib when raw (the unpacked size) is not 0: that halves the file. The importer fills it, a texture it did not know is added while playing.
struct Head{uint64_t key;uint32_t size,alpha,raw,r1;};struct Where{off_t at;uint32_t size,raw;};
static std::unordered_map<uint64_t,Where>known;static int fd=-1;static off_t fend;static std::mutex mx;
void dxtClose(){std::lock_guard<std::mutex>l(mx);if(fd>=0)close(fd);fd=-1;known.clear();fend=0;}
static bool openCache(const std::string&f){if(fd>=0)return true;fd=open(f.c_str(),O_RDWR|O_CREAT,0666);if(fd<0){static bool once;if(!once)LOG("no texture file: %s",strerror(errno));once=true;return false;}char m[8];struct stat s;fstat(fd,&s);
 if(pread(fd,m,8,0)!=8||memcmp(m,"HSATEX3\n",8)){if(ftruncate(fd,0))LOG("texture file not emptied");pwrite(fd,"HSATEX3\n",8,0);fend=8;return true;}
 off_t p=8;Head h;while(pread(fd,&h,sizeof h,p)==(ssize_t)sizeof h&&p+(off_t)sizeof h+h.size<=s.st_size){known[h.key]={p+(off_t)sizeof h,h.size,h.raw};p+=sizeof h+h.size;}fend=p;LOG("texture file: %d levels, %d MB",(int)known.size(),(int)(p>>20));return true;}
static uint64_t hashOf(const void*d,size_t n,uint64_t h){const uint8_t*p=(const uint8_t*)d;for(;n>=8;n-=8,p+=8){uint64_t v;memcpy(&v,p,8);h=(h^v)*0x9E3779B97F4A7C15ull;h^=h>>29;}for(;n;n--)h=(h^*p++)*0x100000001b3ull;return h;}
static uint64_t keyOf(const void*d,size_t n,int w,int h,bool two){return hashOf(d,n,(uint64_t)w<<32|(uint32_t)h<<2|(two?2:0)|1)*3;}
static void pack(const std::vector<uint8_t>&o,std::vector<uint8_t>&z){z.clear();if(o.size()<512)return;uLongf n=compressBound(o.size());z.resize(n);if(compress2(z.data(),&n,o.data(),o.size(),1)!=Z_OK||n+n/8>=o.size())n=0;z.resize(n);}
// z: the packed form of o or empty
static bool store(uint64_t k,int a,const std::vector<uint8_t>&o,const std::vector<uint8_t>&z,Where&w){const std::vector<uint8_t>&d=z.empty()?o:z;std::vector<uint8_t>b(sizeof(Head)+d.size());Head hd={k,(uint32_t)d.size(),(uint32_t)a,z.empty()?0:(uint32_t)o.size(),0};memcpy(b.data(),&hd,sizeof hd);memcpy(b.data()+sizeof hd,d.data(),d.size());if(pwrite(fd,b.data(),b.size(),fend)!=(ssize_t)b.size())return false;w={fend+(off_t)sizeof hd,hd.size,hd.raw};known[k]=w;fend+=b.size();return true;}
static bool fetch(const Where&w,std::vector<uint8_t>&out){if(!w.raw){out.resize(w.size);return pread(fd,out.data(),w.size,w.at)==(ssize_t)w.size;}static std::vector<uint8_t>z;z.resize(w.size);out.resize(w.raw);if(pread(fd,z.data(),w.size,w.at)!=(ssize_t)w.size)return false;uLongf n=w.raw;return uncompress(out.data(),&n,z.data(),w.size)==Z_OK&&n==w.raw;}
static int hasAlpha(const std::vector<uint32_t>&px){for(uint32_t p:px)if((p>>24)<250)return 1;return 0;}
std::mutex&dxtLock(){return mx;}
// While playing: DXT data (valid until the next call, the caller holds the lock) for one level. alpha: -1 decide by content, otherwise given.
const void*pvrtcToDxt(const void*d,size_t n,int w,int h,bool two,int&alpha,size_t&size){bool f=openCache(g_docs+"/../textures.bin");static std::vector<uint8_t>out;uint64_t k=keyOf(d,n,w,h,two);int a=alpha;if(a<0)a=known.count(k+1)?1:known.count(k)?0:-1;
 if(a>=0){auto i=known.find(k+a);if(i!=known.end()&&fetch(i->second,out)){alpha=a;size=out.size();return out.data();}}
 static std::vector<uint32_t>px;px.resize((size_t)w*h);pvrtcDecode(d,w,h,two,px.data());if(a<0)a=hasAlpha(px);size=dxtSize(w,h,a);out.resize(size);encode(px.data(),w,h,a,out.data());Where x;static std::vector<uint8_t>z;if(f){pack(out,z);store(k+a,a,out,z,x);}alpha=a;return out.data();}
// ---- importer: the texture data inside the game's packages is replaced by a note where the converted level is
struct Note{char m[8];uint64_t at;uint32_t size,alpha,raw,r;}; // 32 bytes: the smallest PVRTC level
bool dxtImportOpen(const std::string&f){std::lock_guard<std::mutex>l(mx);return openCache(f);}
bool dxtNote(const void*d,size_t n){return n>=sizeof(Note)&&!memcmp(d,"HSATEXL3",8);}
const void*dxtStored(const void*d,int&alpha,size_t&size){Note t;memcpy(&t,d,sizeof t);openCache(g_docs+"/../textures.bin");static std::vector<uint8_t>out;Where w={(off_t)t.at,t.size,t.raw};if(!fetch(w,out)){LOG("texture level at %lld missing",(long long)t.at);out.assign(t.raw?t.raw:t.size,0);}alpha=t.alpha;size=out.size();return out.data();}
// One PVR texture: levels l, faces f; q points to its data. False when the file could not be written.
bool dxtImport(uint8_t*q,int w,int h,int levels,int faces,bool two){int a=-1;std::vector<uint32_t>px;std::vector<uint8_t>o,z;for(int l=0;l<levels;l++){int x=w>>l?w>>l:1,y=h>>l?h>>l:1;size_t n=(size_t)(x<(two?16:8)?(two?16:8):x)*(y<8?8:y)*(two?2:4)/8;for(int f=0;f<faces;f++,q+=n){uint64_t k=keyOf(q,n,x,y,two);bool have=false;Where at={};
  if(a<0){std::lock_guard<std::mutex>g(mx);a=known.count(k+1)?1:known.count(k)?0:-1;}if(a>=0){std::lock_guard<std::mutex>g(mx);auto i=known.find(k+a);if(i!=known.end()){have=true;at=i->second;}}
  if(!have){px.resize((size_t)x*y);pvrtcDecode(q,x,y,two,px.data());if(a<0)a=hasAlpha(px);o.resize(dxtSize(x,y,a));encode(px.data(),x,y,a,o.data());pack(o,z);std::lock_guard<std::mutex>g(mx);auto i=known.find(k+a);if(i!=known.end())at=i->second;else if(!store(k+a,a,o,z,at))return false;}
  Note t;memcpy(t.m,"HSATEXL3",8);t.at=at.at;t.size=at.size;t.alpha=a;t.raw=at.raw;t.r=0;memset(q,0,n);memcpy(q,&t,sizeof t);}}return true;}
