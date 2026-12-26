#include "gpu-compositor.h"
#include "compositor.h"
#include "effects.h"
#include "effect-blend.h"
#include "domain/affine.h"
#include "filters.h"
#include "canvas-rgba.h"
#include <QCryptographicHash>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QJsonArray>
#include <QMatrix3x3>
#include <QJsonDocument>
#include <QScopeGuard>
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
static constexpr qint64 GlobalLimit=GpuCompositor::CacheBudget,SourceLimit=64LL*1024*1024;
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
uniform sampler2D layerMask;uniform bool masked;
uniform vec2 frameSize;uniform vec4 documentRect;uniform float scale;
uniform mat3 inverseLayer;uniform vec4 sourceRect;uniform vec4 sourceDomain;uniform int coverage;uniform int blend;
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
vec4 sourceSample(vec2 local){
 vec2 position=local-vec2(.5),fraction=floor(fract(position)*256.0+.0001);
 ivec2 at=ivec2(floor(position)-sourceRect.xy),limit=textureSize(source,0)-ivec2(1);
 vec4 tl=floor(texelFetch(source,clamp(at,ivec2(0),limit),0)*255.0+.5);
 if(fraction.x==0.0&&fraction.y==0.0)return tl/255.0;
 vec4 tr=floor(texelFetch(source,clamp(at+ivec2(1,0),ivec2(0),limit),0)*255.0+.5);
 vec4 bl=floor(texelFetch(source,clamp(at+ivec2(0,1),ivec2(0),limit),0)*255.0+.5);
 vec4 br=floor(texelFetch(source,clamp(at+ivec2(1,1),ivec2(0),limit),0)*255.0+.5);
 // The raster path truncates vertical interpolation before horizontal interpolation.
 vec4 left=floor((tl*(256.0-fraction.y)+bl*fraction.y)/256.0);
 vec4 right=floor((tr*(256.0-fraction.y)+br*fraction.y)/256.0);
 return floor((left*(256.0-fraction.x)+right*fraction.x)/256.0)/255.0;
}
void main(){
 vec2 pixel=vec2(gl_FragCoord.x,frameSize.y-gl_FragCoord.y);
 vec2 document=documentRect.xy+pixel/scale;
 vec2 local=(inverseLayer*vec3(document,1.0)).xy;
 vec2 coordinate=(local-sourceRect.xy)/sourceRect.zw;
 vec4 b=texture(backdrop,gl_FragCoord.xy/frameSize);
 vec4 t=(local.x>=sourceDomain.x&&local.y>=sourceDomain.y&&local.x<sourceDomain.x+sourceDomain.z&&local.y<sourceDomain.y+sourceDomain.w)?sourceSample(local):vec4(0.0);
 // Match the CPU's byte boundaries: source-over scales source bytes first;
 // artistic modes quantize a full blend before interpolating coverage.
 b=floor(b*255.0+.5);t=floor(t*255.0+.5);
 if(masked)t=byteDivide(t*floor(texelFetch(layerMask,ivec2(pixel),0).a*255.0+.5));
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
static const char *adjustFragment=R"GLSL(#version 330 core
in vec2 uv;out vec4 result;
uniform sampler2D backdrop;uniform sampler2D colorLut;
uniform vec2 frameSize;uniform int kind;uniform float opacity;
uniform mat3 hueMatrix;uniform float saturation;uniform float lightness;
vec4 byteDivide(vec4 n){return floor((n+floor(n/256.0)+128.0)/256.0);}
void main(){
 vec4 base=floor(texture(backdrop,gl_FragCoord.xy/frameSize)*255.0+.5);
 if(base.a==0.0){result=vec4(0.0);return;}
 vec3 rgb=clamp(floor(base.rgb*255.0/base.a+.5),0.0,255.0),adjusted;
 if(kind==1)adjusted=vec3(texture(colorLut,vec2((rgb.r+.5)/256.0,.5)).r,texture(colorLut,vec2((rgb.g+.5)/256.0,.5)).g,texture(colorLut,vec2((rgb.b+.5)/256.0,.5)).b)*255.0;
 else{float l=dot(rgb,vec3(.2126,.7152,.0722));adjusted=hueMatrix*rgb;adjusted=(vec3(l)+(adjusted-vec3(l))*saturation)*(1.0-abs(lightness))+vec3(max(0.0,lightness)*255.0);}
 adjusted=roundEven(clamp(adjusted,0.0,255.0));vec4 next=vec4(byteDivide(vec4(adjusted*base.a,0.0)).rgb,base.a);
 result=floor(mix(base,next,opacity)+.5)/255.0;
}
)GLSL";
static const char *blurFragment=R"GLSL(#version 330 core
in vec2 uv;out vec4 result;
uniform sampler2D source;uniform sampler2D original;
uniform vec2 direction;uniform int radius;uniform int mode;uniform float strength;
vec4 byteDivide(vec4 n){return floor((n+floor(n/256.0)+128.0)/256.0);}
void main(){
 ivec2 size=textureSize(source,0),at=ivec2(gl_FragCoord.xy);
 if(mode==0){vec4 p=floor(texelFetch(source,at,0)*255.0+.5);result=vec4(p.rgb*p.a/255.0,p.a);return;}
 if(mode==1){vec4 sum=vec4(0.0);for(int i=-radius;i<=radius;++i)sum+=texelFetch(source,clamp(at+ivec2(direction)*i,ivec2(0),size-ivec2(1)),0);result=sum/float(radius*2+1);return;}
 vec4 p=texelFetch(source,at,0);vec3 color=roundEven(clamp(p.a>0.0?p.rgb*255.0/p.a:vec3(0.0),0.0,255.0));float alpha=roundEven(clamp(p.a,0.0,255.0));
 if(strength<1.0){vec4 before=floor(texelFetch(original,at,0)*255.0+.5);float a=before.a*(1.0-strength),b=alpha*strength,total=a+b;color=roundEven(total>0.0?(before.rgb*a+color*b)/total:vec3(0.0));alpha=roundEven(total);}
 result=vec4(byteDivide(vec4(color*alpha,0.0)).rgb,alpha)/255.0;
}
)GLSL";
static QImage sourcePixels(const Layer &layer,QRect bounds,QImage::Format format){
    const auto valid=bounds.intersected(QRect({},layer.pixels.size()));auto input=layer.pixels.region(valid).convertToFormat(format);QImage image(bounds.size(),format);
    for(int y=0;y<bounds.height();++y){const int sy=std::clamp(bounds.y()+y,valid.top(),valid.bottom())-valid.y();auto *row=reinterpret_cast<quint32 *>(image.scanLine(y));const auto *source=reinterpret_cast<const quint32 *>(input.constScanLine(sy));const int left=valid.x()-bounds.x();std::fill(row,row+left,source[0]);memcpy(row+left,source,size_t(valid.width())*4);std::fill(row+left+valid.width(),row+bounds.width(),source[valid.width()-1]);}return image;
}
struct GpuCompositor::Impl {
    QOpenGLContext *context=QOpenGLContext::currentContext();
    QOpenGLFunctions_3_3_Core *gl=nullptr;
    QOpenGLShaderProgram program,display,adjust,blur;
    QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject array;
    std::unique_ptr<QOpenGLFramebufferObject> frames[2];int output=0;
    struct Texture{GLuint id=0;qint64 bytes=0;quint64 touched=0;};
    QHash<QByteArray,Texture> sources;
    qint64 sourceBytes=0,frameBytes=0;quint64 clock=0,uploads=0;
    void current()const{require(QOpenGLContext::currentContext()==context,"GPU renderer used from another context");}
    Impl(){require(context&&!context->isOpenGLES(),"Desktop OpenGL 3.3 is unavailable");gl=QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context);require(gl&&gl->initializeOpenGLFunctions(),"OpenGL 3.3 functions are unavailable");const auto compile=[&](QOpenGLShaderProgram &p,const char *code){if(!p.addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||!p.addShaderFromSourceCode(QOpenGLShader::Fragment,code)||!p.link())throw std::runtime_error(p.log().toStdString());};compile(program,fragment);compile(display,displayFragment);compile(adjust,adjustFragment);compile(blur,blurFragment);require(array.create()&&vertices.create(),"GPU vertex allocation failed");array.bind();vertices.bind();constexpr GLfloat data[]{0,0,1,0,0,1,1,1};vertices.allocate(data,sizeof(data));gl->glEnableVertexAttribArray(0);gl->glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(GLfloat),nullptr);array.release();vertices.release();}
    void evict(){if(sources.isEmpty())return;auto oldest=sources.begin();for(auto it=sources.begin();it!=sources.end();++it)if(it->touched<oldest->touched)oldest=it;gl->glDeleteTextures(1,&oldest->id);sourceBytes-=oldest->bytes;gpuBytes-=oldest->bytes;sources.erase(oldest);}
    void releaseFrames(){for(auto &frame:frames)frame.reset();gpuBytes-=frameBytes;frameBytes=0;}
    void frame(QSize size){if(frames[0]&&frames[0]->size()==size)return;releaseFrames();const qint64 needed=qint64(size.width())*size.height()*8;while(!sources.isEmpty()&&gpuBytes.load()+needed>GlobalLimit)evict();require(needed>0&&gpuBytes.load()+needed<=GlobalLimit,"GPU frame budget exceeded");QOpenGLFramebufferObjectFormat format;format.setAttachment(QOpenGLFramebufferObject::NoAttachment);format.setInternalTextureFormat(GL_RGBA8);auto first=std::make_unique<QOpenGLFramebufferObject>(size,format),second=std::make_unique<QOpenGLFramebufferObject>(size,format);require(first->isValid()&&second->isValid(),"GPU framebuffer creation failed");frames[0]=std::move(first);frames[1]=std::move(second);frameBytes=needed;gpuBytes+=needed;}
    GLuint upload(const QByteArray &key,const QImage &image){const qint64 bytes=image.sizeInBytes();require(bytes>0&&bytes<=SourceLimit,"Visible source exceeds GPU texture budget");GLint limit=0;gl->glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);require(image.width()<=limit&&image.height()<=limit,"Visible source exceeds GPU texture size");while(!sources.isEmpty()&&(sourceBytes+bytes>SourceLimit||gpuBytes.load()+bytes>GlobalLimit))evict();require(gpuBytes.load()+bytes<=GlobalLimit,"GPU source budget exceeded");require(!image.isNull(),"GPU source allocation failed");GLuint id=0;gl->glGenTextures(1,&id);gl->glBindTexture(GL_TEXTURE_2D,id);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);gl->glPixelStorei(GL_UNPACK_ALIGNMENT,4);gl->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width(),image.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,image.constBits());if(gl->glGetError()!=GL_NO_ERROR){gl->glDeleteTextures(1,&id);throw std::runtime_error("GPU texture upload failed");}sources[key]={id,bytes,++clock};sourceBytes+=bytes;gpuBytes+=bytes;++uploads;return id;}
    GLuint texture(const Layer &layer,QRect bounds){QByteArray key=layer.pixels.contentIdentity();const auto filters=layer.properties.value(s("filters")).toArray();if(!filters.isEmpty())key+=QJsonDocument(filters).toJson(QJsonDocument::Compact);key.append(QByteArray::number(bounds.x())+','+QByteArray::number(bounds.y())+','+QByteArray::number(bounds.width())+','+QByteArray::number(bounds.height()));auto it=sources.find(key);if(it!=sources.end()){it->touched=++clock;return it->id;}if(!filters.isEmpty())return filteredTexture(key,layer,bounds,filters);return upload(key,sourcePixels(layer,bounds,QImage::Format_RGBA8888_Premultiplied));}
    GLuint filteredTexture(const QByteArray &key,const Layer &layer,QRect bounds,const QJsonArray &filters){
        QJsonObject filter;for(const auto &value:filters){const auto candidate=value.toObject();if(candidate.value(s("enabled")).toBool(true)&&candidate.value(s("strength")).toDouble(1)>0)filter=candidate;}if(filter.isEmpty())return upload(key,sourcePixels(layer,bounds,QImage::Format_RGBA8888_Premultiplied));
        const auto bytes=qint64(bounds.width())*bounds.height()*4,temporary=bytes*10;while(!sources.isEmpty()&&(sourceBytes+bytes>SourceLimit||gpuBytes.load()+temporary>GlobalLimit))evict();require(bytes>0&&bytes<=SourceLimit&&gpuBytes.load()+temporary<=GlobalLimit,"GPU filter workspace exceeds budget");GLint limit=0;gl->glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);require(bounds.width()<=limit&&bounds.height()<=limit,"Visible source exceeds GPU texture size");gpuBytes+=temporary;const auto account=qScopeGuard([&]{gpuBytes-=temporary;});
        const auto image=canvasRgba(layer.pixels.region(bounds));GLuint input=0;gl->glGenTextures(1,&input);const auto release=qScopeGuard([&]{if(input)gl->glDeleteTextures(1,&input);});gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,input);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);gl->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width(),image.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,image.constBits());
        QOpenGLFramebufferObjectFormat format;format.setAttachment(QOpenGLFramebufferObject::NoAttachment);format.setInternalTextureFormat(GL_RGBA32F);QOpenGLFramebufferObject work[2]{{bounds.size(),format},{bounds.size(),format}};format.setInternalTextureFormat(GL_RGBA8);QOpenGLFramebufferObject outputFrame(bounds.size(),format);require(work[0].isValid()&&work[1].isValid()&&outputFrame.isValid(),"Cannot allocate GPU filter frames");
        gl->glViewport(0,0,bounds.width(),bounds.height());blur.bind();blur.setUniformValue("source",1);blur.setUniformValue("original",2);blur.setUniformValue("mode",0);gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,input);work[0].bind();draw(blur,QRectF({},bounds.size()),bounds.size());int current=0;
        const auto values=filter.value(s("values")).toObject();const double value=values.value(s("radius")).toDouble();const bool gaussian=filter.value(s("kind"))==s("gaussian");const int radius=std::max(1,int(std::round(gaussian?std::sqrt(4*value*value+1)/2-.5:value))),rounds=gaussian?3:1;blur.setUniformValue("mode",1);blur.setUniformValue("radius",radius);
        for(int pass=0;pass<rounds*2;++pass){gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,work[current].texture());work[1-current].bind();blur.setUniformValue("direction",pass%2?QPoint(0,1):QPoint(1,0));draw(blur,QRectF({},bounds.size()),bounds.size());current=1-current;}
        outputFrame.bind();gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,work[current].texture());gl->glActiveTexture(GL_TEXTURE2);gl->glBindTexture(GL_TEXTURE_2D,input);blur.setUniformValue("mode",2);blur.setUniformValue("strength",float(filter.value(s("strength")).toDouble(1)));draw(blur,QRectF({},bounds.size()),bounds.size());blur.release();const auto id=outputFrame.takeTexture();if(!id||gl->glGetError()!=GL_NO_ERROR){if(id)gl->glDeleteTextures(1,&id);throw std::runtime_error("GPU filter execution failed");}gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,id);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);sources[key]={id,bytes,++clock};sourceBytes+=bytes;gpuBytes+=bytes;++uploads;return id;
    }
    GLuint lut(const QString &kind,const QJsonObject &values){const auto key=QByteArray("lut:")+kind.toLatin1()+QJsonDocument(values).toJson(QJsonDocument::Compact);auto it=sources.find(key);if(it!=sources.end()){it->touched=++clock;return it->id;}QImage ramp(256,1,QImage::Format_RGBA8888);for(int x=0;x<256;++x)ramp.setPixelColor(x,0,QColor(x,x,x));return upload(key,adjustImage(ramp,kind,values));}
    void adjustment(const Layer &layer,QSize size){const auto effect=layer.properties.value(s("adjustment")).toObject();const auto kind=effect.value(s("kind")).toString();const auto values=effect.value(s("values")).toObject();gl->glActiveTexture(GL_TEXTURE1);const auto table=kind==s("hue")?0:lut(kind,values);frames[1-output]->bind();gl->glActiveTexture(GL_TEXTURE0);gl->glBindTexture(GL_TEXTURE_2D,frames[output]->texture());gl->glActiveTexture(GL_TEXTURE1);gl->glBindTexture(GL_TEXTURE_2D,table);adjust.bind();adjust.setUniformValue("backdrop",0);adjust.setUniformValue("colorLut",1);adjust.setUniformValue("frameSize",QVector2D(float(size.width()),float(size.height())));adjust.setUniformValue("kind",kind==s("hue")?2:1);adjust.setUniformValue("opacity",float(layer.properties.value(s("opacity")).toDouble(1)));
        const double angle=values.value(s("hue")).toDouble()*3.14159265358979323846/180,co=std::cos(angle),si=std::sin(angle);QMatrix3x3 matrix;matrix(0,0)=float(.213+.787*co-.213*si);matrix(0,1)=float(.715-.715*co-.715*si);matrix(0,2)=float(.072-.072*co+.928*si);matrix(1,0)=float(.213-.213*co+.143*si);matrix(1,1)=float(.715+.285*co+.140*si);matrix(1,2)=float(.072-.072*co-.283*si);matrix(2,0)=float(.213-.213*co-.787*si);matrix(2,1)=float(.715-.715*co+.715*si);matrix(2,2)=float(.072+.928*co+.072*si);adjust.setUniformValue("hueMatrix",matrix);adjust.setUniformValue("saturation",float(1+values.value(s("saturation")).toDouble()/100));adjust.setUniformValue("lightness",float(values.value(s("lightness")).toDouble()/100));draw(adjust,QRectF({},size),size);adjust.release();output=1-output;}

    void draw(QOpenGLShaderProgram &p,QRectF target,QSize viewport){p.setUniformValue("target",QVector4D(float(target.x()),float(target.y()),float(target.width()),float(target.height())));p.setUniformValue("viewport",QVector2D(float(viewport.width()),float(viewport.height())));array.bind();gl->glDrawArrays(GL_TRIANGLE_STRIP,0,4);array.release();}
    void clear(){current();while(!sources.isEmpty())evict();releaseFrames();}
    ~Impl(){if(QOpenGLContext::currentContext()==context){clear();array.destroy();vertices.destroy();}else{gpuBytes-=sourceBytes+frameBytes;sourceBytes=0;frameBytes=0;}}
};
GpuCompositor::GpuCompositor():impl_(std::make_unique<Impl>()){}
GpuCompositor::~GpuCompositor()=default;
bool GpuCompositor::supports(const Snapshot &snapshot,double scale){if(snapshot.properties.value(s("colorMode"))==s("CMYK"))return false;for(const auto &layer:snapshot.layers){const auto &p=layer.properties;if(p.contains(s("filterRegion"))||p.contains(s("filterAlpha")))return false;if(!isNativeQtBlendMode(p.value(s("blend")).toString(s("source-over"))))return false;if(p.value(s("textBlendGamma")).toDouble()>0)return false;if(layer.type()==s("adjustment")&&!QStringList{s("brightness"),s("curves"),s("hue")}.contains(p.value(s("adjustment")).toObject().value(s("kind")).toString()))return false;if((layer.type()!=s("raster")&&layer.type()!=s("adjustment")&&!p.value(s("textRasterCache")).toBool())||(!layer.mask.isNull()&&(scale<.5||scale>2||layer.type()!=s("raster")))||!p.value(s("parentId")).toString().isEmpty()||p.value(s("clipping")).toBool()||p.value(s("fillOpacity")).toDouble(1)!=1||p.contains(s("cornerRadii")))return false;int active=0;for(const auto &entry:p.value(s("filters")).toArray()){const auto filter=entry.toObject();if(!filter.value(s("enabled")).toBool(true)||filter.value(s("strength")).toDouble(1)<=0)continue;++active;const auto kind=filter.value(s("kind")).toString();const double radius=filter.value(s("values")).toObject().value(s("radius")).toDouble();if((kind!=s("gaussian")&&kind!=s("box"))||radius<=0||radius>32||scale!=1)return false;}if(active>1)return false;if(effectsEnabled(p))return false;}return true;}
const QOpenGLFramebufferObject &GpuCompositor::compose(const Snapshot &snapshot,QRectF region,double scale){auto &p=*impl_;p.current();require(supports(snapshot,scale),"Document uses the CPU renderer");require(scale>0&&std::isfinite(scale)&&!region.isEmpty(),"Invalid GPU viewport");const QSize size(std::max(1,qRound(region.width()*scale)),std::max(1,qRound(region.height()*scale)));p.frame(size);p.gl->glDisable(GL_DITHER);p.gl->glDisable(GL_FRAMEBUFFER_SRGB);p.gl->glDisable(GL_BLEND);p.gl->glDisable(GL_DEPTH_TEST);p.gl->glDisable(GL_SCISSOR_TEST);p.gl->glViewport(0,0,size.width(),size.height());p.output=0;p.frames[0]->bind();p.gl->glClearColor(0,0,0,0);p.gl->glClear(GL_COLOR_BUFFER_BIT);p.program.bind();p.program.setUniformValue("backdrop",0);p.program.setUniformValue("source",1);p.program.setUniformValue("layerMask",2);p.program.setUniformValue("frameSize",QVector2D(float(size.width()),float(size.height())));p.program.setUniformValue("documentRect",QVector4D(float(region.x()),float(region.y()),float(region.width()),float(region.height())));p.program.setUniformValue("scale",float(scale));const QStringList blends{s("source-over"),s("multiply"),s("screen"),s("overlay"),s("darken"),s("lighten"),s("difference"),s("soft-light"),s("hard-light")};
    for(const auto &layer:snapshot.layers){const auto &props=layer.properties;if(!props.value(s("visible")).toBool(true)||props.value(s("opacity")).toDouble(1)<=0)continue;if(layer.type()==s("adjustment")){p.adjustment(layer,size);p.program.bind();continue;}if(layer.pixels.isNull())continue;bool valid;const auto inverse=layerTransform(props).inverted(&valid);require(valid,"GPU layer transform is singular");int padding=0;for(const auto &entry:props.value(s("filters")).toArray()){const auto filter=entry.toObject();if(filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0)padding+=filterHalo(filter);}const auto domain=QRect({},layer.pixels.size()).adjusted(-padding,-padding,padding,padding);auto needed=inverse.mapRect(region).toAlignedRect().adjusted(-1,-1,1,1).intersected(domain);if(needed.isEmpty())continue;const int halo=padding+1;needed=needed.adjusted(-halo,-halo,halo,halo).intersected(domain);const int x=int(std::floor(needed.left()/512.))*512,y=int(std::floor(needed.top()/512.))*512;needed=QRect(x,y,((needed.right()-x)/512+1)*512,((needed.bottom()-y)/512+1)*512).intersected(domain).adjusted(-halo,-halo,halo,halo);p.gl->glActiveTexture(GL_TEXTURE1);const auto source=p.texture(layer,needed);
        const auto mask=props.value(s("mask")).toObject();
        const bool masked=!layer.mask.isNull()&&mask.value(s("enabled")).toBool(true);
        if(masked){
            const auto area=region.toAlignedRect();
            require(QRectF(area)==region&&qint64(size.width())*size.height()*4+qint64(needed.width())*needed.height()*4<=SourceLimit,
                "Mask exceeds viewport budget");
            const auto key=QByteArray("mask:")+QByteArray::number(scale,'g',17)+':'+layer.mask.contentIdentity()+QJsonDocument(mask).toJson(QJsonDocument::Compact)+
                QByteArray::number(area.x())+','+QByteArray::number(area.y())+','+QByteArray::number(area.width())+','+QByteArray::number(area.height());
            p.gl->glActiveTexture(GL_TEXTURE2);
            auto it=p.sources.find(key);
            if(it==p.sources.end()){
                auto alpha=renderMask(layer,area,scale);require(alpha.size()==size,"Invalid GPU mask bounds");
                p.upload(key,alpha);
            }else{it->touched=++p.clock;p.gl->glBindTexture(GL_TEXTURE_2D,it->id);}
            require(p.gl->glIsTexture(source),"GPU source evicted");
        }
        p.program.bind();p.program.setUniformValue("masked",int(masked));p.gl->glViewport(0,0,size.width(),size.height());p.frames[1-p.output]->bind();p.gl->glActiveTexture(GL_TEXTURE0);p.gl->glBindTexture(GL_TEXTURE_2D,p.frames[p.output]->texture());p.gl->glActiveTexture(GL_TEXTURE1);p.gl->glBindTexture(GL_TEXTURE_2D,source);QMatrix3x3 matrix;matrix(0,0)=float(inverse.m11());matrix(0,1)=float(inverse.m21());matrix(0,2)=float(inverse.dx());matrix(1,0)=float(inverse.m12());matrix(1,1)=float(inverse.m22());matrix(1,2)=float(inverse.dy());matrix(2,0)=matrix(2,1)=0;matrix(2,2)=1;p.program.setUniformValue("inverseLayer",matrix);p.program.setUniformValue("sourceRect",QVector4D(float(needed.x()),float(needed.y()),float(needed.width()),float(needed.height())));p.program.setUniformValue("sourceDomain",QVector4D(float(domain.x()),float(domain.y()),float(domain.width()),float(domain.height())));p.program.setUniformValue("coverage",(int(std::clamp(props.value(s("opacity")).toDouble(1),0.,1.)*256)*255)>>8);p.program.setUniformValue("blend",int(std::max<qsizetype>(0,blends.indexOf(props.value(s("blend")).toString()))));p.draw(p.program,QRectF({},size),size);p.output=1-p.output;}
    p.program.release();p.gl->glActiveTexture(GL_TEXTURE0);return *p.frames[p.output];}
QImage GpuCompositor::readback()const{impl_->current();return impl_->frames[impl_->output]?impl_->frames[impl_->output]->toImage():QImage();}
void GpuCompositor::present(QRectF target,QSize viewport,GLuint framebuffer){auto &p=*impl_;p.current();require(bool(p.frames[p.output]),"GPU frame is unavailable");p.gl->glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);p.gl->glViewport(0,0,viewport.width(),viewport.height());p.gl->glDisable(GL_DEPTH_TEST);p.gl->glEnable(GL_BLEND);p.gl->glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);p.gl->glActiveTexture(GL_TEXTURE0);p.gl->glBindTexture(GL_TEXTURE_2D,p.frames[p.output]->texture());p.display.bind();p.display.setUniformValue("image",0);p.draw(p.display,target,viewport);p.display.release();p.gl->glDisable(GL_BLEND);}
void GpuCompositor::clear(){impl_->clear();}
GpuCompositor::Stats GpuCompositor::stats()const{return {impl_->sourceBytes,impl_->frameBytes,int(impl_->sources.size()),impl_->uploads};}
qint64 GpuCompositor::allocatedBytes(){return gpuBytes.load();}
}
