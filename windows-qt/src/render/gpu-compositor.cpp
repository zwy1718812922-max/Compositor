#include "gpu-compositor.h"
#include "domain/affine.h"
#include <QCryptographicHash>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QJsonArray>
#include <QMatrix3x3>
#include <QVector2D>
#include <QVector4D>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
static std::atomic<qint64> gpuBytes{0};
static constexpr qint64 GlobalLimit=128LL*1024*1024,SourceLimit=64LL*1024*1024;
static const char *vertex=R"GLSL(#version 330 core
layout(location=0) in vec2 vertex;
uniform vec4 target;
uniform vec2 viewport;
out vec2 uv;
void main(){uv=vertex;vec2 p=target.xy+vertex*target.zw;gl_Position=vec4(p.x/viewport.x*2.0-1.0,1.0-p.y/viewport.y*2.0,0.0,1.0);}
)GLSL";
static const char *fragment=R"GLSL(#version 330 core
in vec2 uv;out vec4 result;
uniform sampler2D backdrop;uniform sampler2D source;
uniform vec2 frameSize;uniform vec4 documentRect;uniform float scale;
uniform mat3 inverseLayer;uniform vec4 sourceRect;uniform int coverage;uniform int blend;
vec4 byteDivide(vec4 n){return floor((n+floor(n/256.0)+128.0)/256.0);}
float softByte(float backdrop,float source,float backdropAlpha,float sourceAlpha){
 int d=int(backdrop),s=int(source),da=int(backdropAlpha),sa=int(sourceAlpha);
 int u=da==0?0:d*255/da;
 int outside=s*(255-da)+d*(255-sa);
 int n=outside*255+d*sa*255;
 if(2*s<sa)n+=d*(2*s-sa)*(255-u);
 else{
   int delta;
   if(4*d<=da)delta=(((16*u-3060)*u+195075)*u)/65025;
   else delta=int(sqrt(float(u*255)))-u;
   n+=da*(2*s-sa)*delta;
 }
 return float(n/65025);
}
vec3 blendColor(vec3 b,vec3 t){
 if(blend==1)return b*t;if(blend==2)return b+t-b*t;
 if(blend==3)return mix(2.0*b*t,1.0-2.0*(1.0-b)*(1.0-t),step(vec3(.5),b));
 if(blend==4)return min(b,t);if(blend==5)return max(b,t);if(blend==6)return abs(b-t);
 if(blend==7){vec3 d=mix(((16.0*b-12.0)*b+4.0)*b,sqrt(b),step(vec3(.25),b));return mix(b-(1.0-2.0*t)*b*(1.0-b),b+(2.0*t-1.0)*(d-b),step(vec3(.5),t));}
 if(blend==8)return mix(2.0*b*t,1.0-2.0*(1.0-b)*(1.0-t),step(vec3(.5),t));return t;
}
void main(){
 vec2 pixel=vec2(gl_FragCoord.x,frameSize.y-gl_FragCoord.y);
 vec2 document=documentRect.xy+pixel/scale;
 vec2 local=(inverseLayer*vec3(document,1.0)).xy;
 vec2 coordinate=(local-sourceRect.xy)/sourceRect.zw;
 vec4 b=texture(backdrop,gl_FragCoord.xy/frameSize);
 vec4 t=(coordinate.x>=0.0&&coordinate.y>=0.0&&coordinate.x<=1.0&&coordinate.y<=1.0)?texture(source,coordinate):vec4(0.0);
 // Match the CPU's byte boundaries: source-over scales source bytes first;
 // artistic modes quantize a full blend before interpolating coverage.
 b=floor(b*255.0+.5);t=floor(t*255.0+.5);
 if(blend==0){
   t=byteDivide(t*float(coverage));
   result=(t+byteDivide(b*(255.0-t.a)))/255.0;
 }else{
   vec3 bc=b.a>0.0?b.rgb/b.a:vec3(0.0),tc=t.a>0.0?t.rgb/t.a:vec3(0.0);
   vec3 color=byteDivide(vec4(round(t.rgb*(255.0-b.a)+t.a*b.a*blendColor(bc,tc)+(255.0-t.a)*b.rgb),0.0)).rgb;
   if(blend==2)color=t.rgb+b.rgb-byteDivide(vec4(t.rgb*b.rgb,0.0)).rgb;
   if(blend==6)color=t.rgb+b.rgb-byteDivide(vec4(2.0*min(t.rgb*b.a,b.rgb*t.a),0.0)).rgb;
   if(blend==7){
     // Soft light's unassociated backdrop and nonlinear delta are 8-bit
     // quantities in the raster contract, including truncation toward zero.
     color=vec3(softByte(b.r,t.r,b.a,t.a),softByte(b.g,t.g,b.a,t.a),softByte(b.b,t.b,b.a,t.a));
   }
   float alpha=255.0-byteDivide(vec4((255.0-t.a)*(255.0-b.a))).r;
   result=byteDivide(vec4(color,alpha)*float(coverage)+b*float(255-coverage))/255.0;
 }
}
)GLSL";
static const char *displayFragment=R"GLSL(#version 330 core
in vec2 uv;out vec4 result;uniform sampler2D image;
void main(){result=texture(image,vec2(uv.x,1.0-uv.y));}
)GLSL";
struct GpuCompositor::Impl {
    QOpenGLContext *context=QOpenGLContext::currentContext();
    QOpenGLFunctions_3_3_Core *gl=nullptr;
    QOpenGLShaderProgram program,display;
    QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject array;
    std::unique_ptr<QOpenGLFramebufferObject> frames[2];int output=0;
    struct Texture{GLuint id=0;qint64 bytes=0;quint64 touched=0;};
    QHash<QByteArray,Texture> sources;
    qint64 sourceBytes=0,frameBytes=0;quint64 clock=0,uploads=0;
    void current()const{require(QOpenGLContext::currentContext()==context,"GPU renderer used from another context");}
    Impl(){require(context&&!context->isOpenGLES(),"Desktop OpenGL 3.3 is unavailable");gl=QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context);require(gl&&gl->initializeOpenGLFunctions(),"OpenGL 3.3 functions are unavailable");const auto compile=[&](QOpenGLShaderProgram &p,const char *code){if(!p.addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||!p.addShaderFromSourceCode(QOpenGLShader::Fragment,code)||!p.link())throw std::runtime_error(p.log().toStdString());};compile(program,fragment);compile(display,displayFragment);require(array.create()&&vertices.create(),"GPU vertex allocation failed");array.bind();vertices.bind();constexpr GLfloat data[]{0,0,1,0,0,1,1,1};vertices.allocate(data,sizeof(data));gl->glEnableVertexAttribArray(0);gl->glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(GLfloat),nullptr);array.release();vertices.release();}
    void evict(){if(sources.isEmpty())return;auto oldest=sources.begin();for(auto it=sources.begin();it!=sources.end();++it)if(it->touched<oldest->touched)oldest=it;gl->glDeleteTextures(1,&oldest->id);sourceBytes-=oldest->bytes;gpuBytes-=oldest->bytes;sources.erase(oldest);}
    void releaseFrames(){for(auto &frame:frames)frame.reset();gpuBytes-=frameBytes;frameBytes=0;}
    void frame(QSize size){if(frames[0]&&frames[0]->size()==size)return;releaseFrames();const qint64 needed=qint64(size.width())*size.height()*8;while(!sources.isEmpty()&&gpuBytes.load()+needed>GlobalLimit)evict();require(needed>0&&gpuBytes.load()+needed<=GlobalLimit,"GPU frame budget exceeded");QOpenGLFramebufferObjectFormat format;format.setAttachment(QOpenGLFramebufferObject::NoAttachment);format.setInternalTextureFormat(GL_RGBA8);frames[0]=std::make_unique<QOpenGLFramebufferObject>(size,format);frames[1]=std::make_unique<QOpenGLFramebufferObject>(size,format);require(frames[0]->isValid()&&frames[1]->isValid(),"GPU framebuffer creation failed");frameBytes=needed;gpuBytes+=needed;}
    GLuint texture(const Layer &layer,QRect bounds){QByteArray key=layer.pixels.contentIdentity();key.append(QByteArray::number(bounds.x())+','+QByteArray::number(bounds.y())+','+QByteArray::number(bounds.width())+','+QByteArray::number(bounds.height()));auto it=sources.find(key);if(it!=sources.end()){it->touched=++clock;return it->id;}const qint64 bytes=qint64(bounds.width())*bounds.height()*4;require(bytes>0&&bytes<=SourceLimit,"Visible source exceeds GPU texture budget");GLint limit=0;gl->glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);require(bounds.width()<=limit&&bounds.height()<=limit,"Visible source exceeds GPU texture size");while(!sources.isEmpty()&&(sourceBytes+bytes>SourceLimit||gpuBytes.load()+bytes>GlobalLimit))evict();require(gpuBytes.load()+bytes<=GlobalLimit,"GPU source budget exceeded");const auto image=layer.pixels.region(bounds).convertToFormat(QImage::Format_RGBA8888_Premultiplied);require(!image.isNull(),"GPU source allocation failed");GLuint id=0;gl->glGenTextures(1,&id);gl->glBindTexture(GL_TEXTURE_2D,id);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);gl->glPixelStorei(GL_UNPACK_ALIGNMENT,4);gl->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width(),image.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,image.constBits());if(gl->glGetError()!=GL_NO_ERROR){gl->glDeleteTextures(1,&id);throw std::runtime_error("GPU texture upload failed");}sources[key]={id,bytes,++clock};sourceBytes+=bytes;gpuBytes+=bytes;++uploads;return id;}
    void draw(QOpenGLShaderProgram &p,QRectF target,QSize viewport){p.setUniformValue("target",QVector4D(float(target.x()),float(target.y()),float(target.width()),float(target.height())));p.setUniformValue("viewport",QVector2D(float(viewport.width()),float(viewport.height())));array.bind();gl->glDrawArrays(GL_TRIANGLE_STRIP,0,4);array.release();}
    void clear(){current();while(!sources.isEmpty())evict();releaseFrames();}
    ~Impl(){if(QOpenGLContext::currentContext()==context){clear();array.destroy();vertices.destroy();}}
};
GpuCompositor::GpuCompositor():impl_(std::make_unique<Impl>()){}
GpuCompositor::~GpuCompositor()=default;
bool GpuCompositor::supports(const Snapshot &snapshot){if(snapshot.properties.value(s("colorMode"))==s("CMYK"))return false;for(const auto &layer:snapshot.layers){const auto &p=layer.properties;if((layer.type()!=s("raster")&&!p.value(s("textRasterCache")).toBool())||!layer.mask.isNull()||!p.value(s("parentId")).toString().isEmpty()||p.value(s("clipping")).toBool()||!p.value(s("filters")).toArray().isEmpty()||p.value(s("fillOpacity")).toDouble(1)!=1||p.contains(s("cornerRadii")))return false;if(p.value(s("stylesEnabled")).toBool(true)){const auto styles=p.value(s("styles")).toObject();for(auto it=styles.begin();it!=styles.end();++it)if(it.value().toObject().value(s("enabled")).toBool())return false;}}return true;}
const QOpenGLFramebufferObject &GpuCompositor::compose(const Snapshot &snapshot,QRect region,double scale){auto &p=*impl_;p.current();require(supports(snapshot),"Document uses the CPU renderer");require(scale>0&&std::isfinite(scale)&&!region.isEmpty(),"Invalid GPU viewport");const QSize size(std::max(1,qRound(region.width()*scale)),std::max(1,qRound(region.height()*scale)));p.frame(size);p.gl->glDisable(GL_DITHER);p.gl->glDisable(GL_FRAMEBUFFER_SRGB);p.gl->glDisable(GL_BLEND);p.gl->glDisable(GL_DEPTH_TEST);p.gl->glDisable(GL_SCISSOR_TEST);p.gl->glViewport(0,0,size.width(),size.height());p.output=0;p.frames[0]->bind();p.gl->glClearColor(0,0,0,0);p.gl->glClear(GL_COLOR_BUFFER_BIT);p.program.bind();p.program.setUniformValue("backdrop",0);p.program.setUniformValue("source",1);p.program.setUniformValue("frameSize",QVector2D(float(size.width()),float(size.height())));p.program.setUniformValue("documentRect",QVector4D(float(region.x()),float(region.y()),float(region.width()),float(region.height())));p.program.setUniformValue("scale",float(scale));const QStringList blends{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("darken"),s("lighten"),s("difference"),s("soft-light"),s("hard-light")};
    for(const auto &layer:snapshot.layers){const auto &props=layer.properties;if(!props.value(s("visible")).toBool(true)||props.value(s("opacity")).toDouble(1)<=0||layer.pixels.isNull())continue;bool valid;const auto inverse=layerTransform(props).inverted(&valid);require(valid,"GPU layer transform is singular");auto needed=inverse.mapRect(QRectF(region)).toAlignedRect().adjusted(-1,-1,1,1).intersected(QRect({},layer.pixels.size()));if(needed.isEmpty())continue;const int x=needed.left()/512*512,y=needed.top()/512*512;needed=QRect(x,y,((needed.right()-x)/512+1)*512,((needed.bottom()-y)/512+1)*512).intersected(QRect({},layer.pixels.size())).adjusted(-1,-1,1,1);p.gl->glActiveTexture(GL_TEXTURE1);const auto source=p.texture(layer,needed);p.frames[1-p.output]->bind();p.gl->glActiveTexture(GL_TEXTURE0);p.gl->glBindTexture(GL_TEXTURE_2D,p.frames[p.output]->texture());p.gl->glActiveTexture(GL_TEXTURE1);p.gl->glBindTexture(GL_TEXTURE_2D,source);QMatrix3x3 matrix;matrix(0,0)=float(inverse.m11());matrix(0,1)=float(inverse.m21());matrix(0,2)=float(inverse.dx());matrix(1,0)=float(inverse.m12());matrix(1,1)=float(inverse.m22());matrix(1,2)=float(inverse.dy());matrix(2,0)=matrix(2,1)=0;matrix(2,2)=1;p.program.setUniformValue("inverseLayer",matrix);p.program.setUniformValue("sourceRect",QVector4D(float(needed.x()),float(needed.y()),float(needed.width()),float(needed.height())));p.program.setUniformValue("coverage",(int(props.value(s("opacity")).toDouble(1)*256)*255)>>8);p.program.setUniformValue("blend",int(std::max<qsizetype>(0,blends.indexOf(props.value(s("blend")).toString()))));p.draw(p.program,QRectF({},size),size);p.output=1-p.output;}
    p.program.release();p.gl->glActiveTexture(GL_TEXTURE0);return *p.frames[p.output];}
QImage GpuCompositor::readback()const{impl_->current();return impl_->frames[impl_->output]?impl_->frames[impl_->output]->toImage():QImage();}
void GpuCompositor::present(QRectF target,QSize viewport,GLuint framebuffer){auto &p=*impl_;p.current();require(bool(p.frames[p.output]),"GPU frame is unavailable");p.gl->glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);p.gl->glViewport(0,0,viewport.width(),viewport.height());p.gl->glDisable(GL_DEPTH_TEST);p.gl->glEnable(GL_BLEND);p.gl->glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);p.gl->glActiveTexture(GL_TEXTURE0);p.gl->glBindTexture(GL_TEXTURE_2D,p.frames[p.output]->texture());p.display.bind();p.display.setUniformValue("image",0);p.draw(p.display,target,viewport);p.display.release();p.gl->glDisable(GL_BLEND);}
void GpuCompositor::clear(){impl_->clear();}
GpuCompositor::Stats GpuCompositor::stats()const{return {impl_->sourceBytes,impl_->frameBytes,int(impl_->sources.size()),impl_->uploads};}
qint64 GpuCompositor::allocatedBytes(){return gpuBytes.load();}
}
