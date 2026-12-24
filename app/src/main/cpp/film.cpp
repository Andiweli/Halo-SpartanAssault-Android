// The game's films (AVPlayer on iOS): Android's MediaPlayer decodes them in hardware into an external texture.
// The game asks for each picture as a pixel buffer and uploads it with glTexImage2D. The buffer here is only a marker: the upload draws the external texture into the game's own texture, no pixel is copied by the CPU.
#include "hsa.h"
#include <jni.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
static JavaVM*vm;static jclass film;static jmethodID mOpen,mFrames,mUpdate,mTime,mPlay,mClose;
static char marker[16];
extern bool g_quiet;
// The game's thread has no Java environment of its own: attached once, detached when it ends.
static JNIEnv*env(){JNIEnv*e=nullptr;if(!vm)return nullptr;if(vm->GetEnv((void**)&e,JNI_VERSION_1_6)==JNI_OK)return e;static pthread_key_t k;static pthread_once_t once=PTHREAD_ONCE_INIT;pthread_once(&once,[]{pthread_key_create(&k,[](void*){vm->DetachCurrentThread();});});if(vm->AttachCurrentThread(&e,nullptr)!=JNI_OK)return nullptr;pthread_setspecific(k,(void*)1);return e;}
static bool failed(JNIEnv*e,const char*w){if(!e->ExceptionCheck())return false;e->ExceptionDescribe();e->ExceptionClear();LOG("film: error in %s",w);return true;}
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*v,void*){vm=v;JNIEnv*e;if(v->GetEnv((void**)&e,JNI_VERSION_1_6)!=JNI_OK)return JNI_ERR;jclass c=e->FindClass("com/ast/halospartan/Film");if(!c)return JNI_ERR;film=(jclass)e->NewGlobalRef(c);
 auto m=[&](const char*n,const char*s){return e->GetStaticMethodID(film,n,s);};mOpen=m("open","(Ljava/lang/String;IZ)V");mFrames=m("frames","()I");mUpdate=m("update","([F)V");mTime=m("time","()I");mPlay=m("play","(Z)V");mClose=m("close","()V");return e->ExceptionCheck()?JNI_ERR:JNI_VERSION_1_6;}
static std::string path;static bool opened;static GLuint tex,prog,fbo;static GLint aPos,uM,uT;static int seen;
static std::function<void()>onEnd;static int number;
void filmStart(const std::string&p,std::function<void()>end){path=p;opened=false;seen=0;onEnd=end;number++;LOG("film %s",p.c_str());}
void filmPlay(bool on){JNIEnv*e=env();if(e&&opened){e->CallStaticVoidMethod(film,mPlay,(jboolean)on);failed(e,"play");}}
void filmClose(){if(path.empty())return;path.clear();onEnd=nullptr;JNIEnv*e=env();if(e&&opened){e->CallStaticVoidMethod(film,mClose);failed(e,"close");LOG("film closed");}opened=false;}
static void ended(){if(onEnd){auto f=onEnd;onEnd=nullptr;f();}}
// Java, main thread: the film is over or cannot be played
extern "C" JNIEXPORT void JNICALL Java_com_ast_halospartan_Film_nEnd(JNIEnv*,jclass,jboolean ok){int n=number;mainPost([=]{if(n!=number)return;LOG("film %s",ok?"finished":"not playable, skipped");ended();});}
int filmTime(){JNIEnv*e=env();if(!e||!opened)return 0;int t=e->CallStaticIntMethod(film,mTime);return failed(e,"time")?0:t;}
// The game asks this once per picture, in the thread that owns the textures: here the film really starts.
bool filmNew(){if(path.empty())return false;JNIEnv*e=env();if(!e)return false;if(!opened){if(!tex)glGenTextures(1,&tex);GLint u=0,b=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&u);glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES,&b);glBindTexture(GL_TEXTURE_EXTERNAL_OES,tex);for(GLenum f:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER})glTexParameteri(GL_TEXTURE_EXTERNAL_OES,f,GL_LINEAR);for(GLenum f:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})glTexParameteri(GL_TEXTURE_EXTERNAL_OES,f,GL_CLAMP_TO_EDGE);glBindTexture(GL_TEXTURE_EXTERNAL_OES,b);
  opened=true;jstring s=e->NewStringUTF(path.c_str());e->CallStaticVoidMethod(film,mOpen,s,(jint)tex,(jboolean)g_quiet);e->DeleteLocalRef(s);if(failed(e,"open"))ended();return false;}
 int n=e->CallStaticIntMethod(film,mFrames);if(failed(e,"frames")||n==seen)return false;seen=n;return true;}
void*filmBuffer(){return marker;}
static GLuint shader(GLenum t,const char*s){GLuint x=glCreateShader(t);glShaderSource(x,1,&s,nullptr);glCompileShader(x);GLint ok=0;glGetShaderiv(x,GL_COMPILE_STATUS,&ok);if(!ok){char b[500]="";glGetShaderInfoLog(x,500,nullptr,b);LOG("film shader: %s",b);}return x;}
static void setup(){prog=glCreateProgram();glAttachShader(prog,shader(GL_VERTEX_SHADER,"attribute vec2 p;uniform mat4 m;varying vec2 v;void main(){gl_Position=vec4(p,0.0,1.0);v=(m*vec4(p.x*0.5+0.5,0.5-p.y*0.5,0.0,1.0)).xy;}"));
 glAttachShader(prog,shader(GL_FRAGMENT_SHADER,"#extension GL_OES_EGL_image_external : require\nprecision mediump float;varying highp vec2 v;uniform samplerExternalOES t;void main(){gl_FragColor=vec4(texture2D(t,v).rgb,1.0);}"));glLinkProgram(prog);aPos=glGetAttribLocation(prog,"p");uM=glGetUniformLocation(prog,"m");uT=glGetUniformLocation(prog,"t");glGenFramebuffers(1,&fbo);}
// The upload of the game. True: d is a film picture, the bound texture has it now.
bool filmUpload(GLenum target,int w,int h,const void*d){if(d!=marker)return false;JNIEnv*e=env();if(!e||!opened){glTexImage2D(target,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);return true;}
 // everything changed here is put back, the game remembers its own state
 GLint out=0,unit=0,ext=0,pr=0,fb=0,ab=0,vp[4],en=0,sz=4,st=0,ty=GL_FLOAT,no=0,vb=0;void*ptr=nullptr;GLboolean cm[4];glGetIntegerv(GL_TEXTURE_BINDING_2D,&out);glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);glGetIntegerv(GL_CURRENT_PROGRAM,&pr);glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fb);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&ab);glGetIntegerv(GL_VIEWPORT,vp);glGetBooleanv(GL_COLOR_WRITEMASK,cm);
 static const GLenum caps[]={GL_BLEND,GL_DEPTH_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_STENCIL_TEST};bool on[5];for(int i=0;i<5;i++)if((on[i]=glIsEnabled(caps[i])))glDisable(caps[i]);if(!prog)setup();
 static GLuint sized;static int sw,sh;if(sized!=(GLuint)out||sw!=w||sh!=h||!glIsTexture(out)){glTexImage2D(target,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);sized=out;sw=w;sh=h;}
 glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES,&ext);static jfloatArray arr;if(!arr)arr=(jfloatArray)e->NewGlobalRef(e->NewFloatArray(16));e->CallStaticVoidMethod(film,mUpdate,arr);float m[16];e->GetFloatArrayRegion(arr,0,16,m);failed(e,"update");
 glBindTexture(GL_TEXTURE_EXTERNAL_OES,tex);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,out,0);
 glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&en);glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_SIZE,&sz);glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&st);glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_TYPE,&ty);glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&no);glGetVertexAttribiv(aPos,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&vb);glGetVertexAttribPointerv(aPos,GL_VERTEX_ATTRIB_ARRAY_POINTER,&ptr);
 static bool told;GLenum fs=glCheckFramebufferStatus(GL_FRAMEBUFFER);if(!told){told=true;LOG("film picture %dx%d, target %x, matrix %.3f %.3f %.3f %.3f",w,h,fs,m[0],m[5],m[12],m[13]);}
 if(fs==GL_FRAMEBUFFER_COMPLETE){static const float q[]={-1,-1,1,-1,-1,1,1,1};glViewport(0,0,w,h);glColorMask(1,1,1,1);glUseProgram(prog);glUniformMatrix4fv(uM,1,GL_FALSE,m);glUniform1i(uT,0);glBindBuffer(GL_ARRAY_BUFFER,0);glEnableVertexAttribArray(aPos);glVertexAttribPointer(aPos,2,GL_FLOAT,GL_FALSE,0,q);glDrawArrays(GL_TRIANGLE_STRIP,0,4);}
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);glBindFramebuffer(GL_FRAMEBUFFER,fb);glBindBuffer(GL_ARRAY_BUFFER,vb);glVertexAttribPointer(aPos,sz,ty,no,st,ptr);if(!en)glDisableVertexAttribArray(aPos);glBindBuffer(GL_ARRAY_BUFFER,ab);glUseProgram(pr);glViewport(vp[0],vp[1],vp[2],vp[3]);glColorMask(cm[0],cm[1],cm[2],cm[3]);for(int i=0;i<5;i++)if(on[i])glEnable(caps[i]);
 glBindTexture(GL_TEXTURE_EXTERNAL_OES,ext);glActiveTexture(unit);return true;}
