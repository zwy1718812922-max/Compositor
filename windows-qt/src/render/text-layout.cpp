#include "text-layout.h"
#include "studio-path.h"
#include <QTextCharFormat>
#include "compositor.h"
#include <QJsonArray>
#include <QFontMetricsF>
#include <QRawFont>
#include <QGlyphRun>
#include <QRegularExpression>
#include <QTextLayout>
#include <cmath>
#include <limits>
#include <numbers>
#include <array>

namespace compositor {
static QString s(const char *v){return QString::fromLatin1(v);}
void blendTextGamma(QImage &target,const QImage &source,double opacity,double gamma,QRect coverage){
    const auto bounds=(coverage.isNull()?target.rect():coverage.intersected(target.rect())).intersected(source.rect());if(bounds.isEmpty())return;
    struct Transfer {double gamma=0;std::array<double,256> forward{};std::array<uchar,65536> inverse{};};
    thread_local Transfer transfer;
    if(transfer.gamma!=gamma){transfer.gamma=gamma;for(int i=0;i<256;++i){const double value=i/255.;const double linear=value<=.04045?value/12.92:std::pow((value+.055)/1.055,2.4);transfer.forward[i]=std::pow(linear,1/gamma);}for(int i=0;i<65536;++i){const double value=std::pow(i/65535.,gamma);const double encoded=value<=.0031308?value*12.92:1.055*std::pow(value,1/2.4)-.055;transfer.inverse[i]=uchar(std::clamp(qRound(encoded*255),0,255));}}
    // Most text occupies a small part of the viewport. Blend only covered
    // pixels instead of converting the whole viewport twice for every text layer.
    if(target.format()==QImage::Format_ARGB32_Premultiplied&&source.format()==QImage::Format_ARGB32_Premultiplied&&target.size()==source.size()){
        for(int y=bounds.top();y<=bounds.bottom();++y){auto *a=reinterpret_cast<QRgb *>(target.scanLine(y));const auto *b=reinterpret_cast<const QRgb *>(source.constScanLine(y));for(int x=bounds.left();x<=bounds.right();++x){if(!qAlpha(b[x]))continue;const auto top=qUnpremultiply(b[x]),base=qUnpremultiply(a[x]);const double sa=qAlpha(top)/255.*opacity,ba=qAlpha(base)/255.,alpha=sa+ba*(1-sa);if(!alpha)continue;int channels[3]={qRed(top),qGreen(top),qBlue(top)};const int previous[3]={qRed(base),qGreen(base),qBlue(base)};if(qAlpha(base)&&sa!=1)for(int c=0;c<3;++c){const double value=(transfer.forward[channels[c]]*sa+transfer.forward[previous[c]]*ba*(1-sa))/alpha;channels[c]=transfer.inverse[std::clamp(qRound(value*65535),0,65535)];}a[x]=qPremultiply(qRgba(channels[0],channels[1],channels[2],std::clamp(qRound(alpha*255),0,255)));}}
        return;
    }
    auto base=target.convertToFormat(QImage::Format_RGBA8888);const auto top=source.convertToFormat(QImage::Format_RGBA8888);
    for(int y=bounds.top();y<=bounds.bottom();++y){auto *a=base.scanLine(y)+bounds.left()*4;const auto *b=top.constScanLine(y)+bounds.left()*4;for(int x=bounds.left();x<=bounds.right();++x,a+=4,b+=4){if(!b[3])continue;const double sa=b[3]/255.*opacity,ba=a[3]/255.,alpha=sa+ba*(1-sa);if(!alpha)continue;if(!a[3]||sa==1){for(int c=0;c<3;++c)a[c]=b[c];}else for(int c=0;c<3;++c){const double value=(transfer.forward[b[c]]*sa+transfer.forward[a[c]]*ba*(1-sa))/alpha;a[c]=transfer.inverse[std::clamp(qRound(value*65535),0,65535)];}a[3]=uchar(std::clamp(qRound(alpha*255),0,255));}}
    target=base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
// Preserve the integer font engine and use document units for fractional
// metrics, painting, and the editing proxy. QFont pixel sizes are integers.
static double sanitizedFontSize(const QJsonObject &p){const double raw=p.value(s("fontSize")).toDouble(64);return std::isfinite(raw)&&raw>0?std::clamp(raw,.1,10000.):64.;}
double textFontScale(const QJsonObject &p){const double pixels=sanitizedFontSize(p);return pixels/std::max(1,qRound(pixels));}
QFont textFont(const QJsonObject &p){const double pixels=sanitizedFontSize(p);QFont font(p.value(s("font")).toString(s("Microsoft YaHei")));font.setPixelSize(std::max(1,qRound(pixels)));font.setWeight(QFont::Weight(p.value(s("bold")).toBool()?700:p.value(s("fontWeight")).toInt(400)));font.setItalic(p.value(s("italic")).toBool());font.setLetterSpacing(QFont::AbsoluteSpacing,p.value(s("letterSpacing")).toDouble()/textFontScale(p));const auto options=p.value(s("textOptions")).toObject();if(options.contains(s("kerning")))font.setKerning(options.value(s("kerning")).toBool());if(options.contains(s("ligatures")))font.setFeature("liga",options.value(s("ligatures")).toBool());if(options.contains(s("contextual")))font.setFeature("calt",options.value(s("contextual")).toBool());const auto spacing=options.value(s("eastAsianSpacing")).toString();if(spacing==s("proportional"))font.setFeature("palt",1);if(spacing==s("half"))font.setFeature("halt",1);return font;}

double textBaseline(const QJsonObject &p){return QFontMetricsF(textFont(p)).ascent()*textFontScale(p);}

bool textAppearanceKey(const QString &key){return QStringList{s("flowPath"),s("cjkRules"),s("text"),s("textRuns"),s("font"),s("fontSize"),s("fontWeight"),s("color"),s("bold"),s("italic"),s("underline"),s("strike"),s("align"),s("letterSpacing"),s("lineHeight"),s("textMode"),s("boxWidth"),s("boxHeight"),s("paragraph"),s("textOptions"),s("textWarp"),s("textBlendGamma")}.contains(key)||key.startsWith(s("paragraph."))||key.startsWith(s("textOptions."))||key.startsWith(s("textWarp."));}
void clearTextCache(Layer &layer){auto &p=layer.properties;if(layer.type()!=s("text")||!p.value(s("textRasterCache")).toBool())return;const auto source=p.value(s("textGeometry")).toObject().value(s("matrix")).toArray();if(source.size()==6){const auto a=layerTransform(p);const double m0=a.m11()*source[0].toDouble()+a.m21()*source[1].toDouble(),m1=a.m12()*source[0].toDouble()+a.m22()*source[1].toDouble(),m2=a.m11()*source[2].toDouble()+a.m21()*source[3].toDouble(),m3=a.m12()*source[2].toDouble()+a.m22()*source[3].toDouble();const double scale=std::hypot(m0,m1),sy=(m0*m3-m1*m2)/scale,skew=(m0*m2+m1*m3)/(scale*sy);if(!std::isfinite(skew)||std::min(scale,std::abs(sy))<.01-1e-8||std::max(scale,std::abs(sy))>100+1e-8||std::abs(skew)>100)throw std::runtime_error("PSD text transform is outside the editable range");const auto origin=p.value(s("textCacheOrigin")).toObject();const double dx=source[4].toDouble()-origin.value(s("x")).toDouble(p.value(s("x")).toDouble()),dy=source[5].toDouble()-origin.value(s("y")).toDouble(p.value(s("y")).toDouble()),baseline=textBaseline(p);p[s("x")]=p.value(s("x")).toDouble()+a.m11()*dx+a.m21()*dy-m2*baseline;p[s("y")]=p.value(s("y")).toDouble()+a.m12()*dx+a.m22()*dy-m3*baseline;p[s("scale")]=std::clamp(scale,.01,100.);p[s("scaleY")]=std::clamp(std::abs(sy),.01,100.);p[s("skew")]=skew;p[s("rotation")]=std::atan2(m1,m0)*180/std::numbers::pi;p[s("flipX")]=false;p[s("flipY")]=sy<0;}
    layer.pixels={};p.remove(s("textRasterCache"));p.remove(s("textGeometry"));p.remove(s("psdTextSource"));p.remove(s("textCacheOrigin"));
}
static QString displayText(const QJsonObject &p){auto text=p.value(s("text")).toString();const auto digits=p.value(s("textOptions")).toObject().value(s("digits")).toString();const ushort zero=digits==s("arabic")?0x660:digits==s("extended")?0x6f0:0;if(zero)for(auto &ch:text)if(ch>=QLatin1Char('0')&&ch<=QLatin1Char('9'))ch=QChar(zero+ch.unicode()-'0');return text;}
// Native and PSD ranges both count UTF-16 code units.
static void formatRuns(QTextLayout &layout,const QJsonObject &p,int offset){
    QList<QTextLayout::FormatRange> ranges;
    for(const auto &entry:p.value(s("textRuns")).toArray()){
        auto style=entry.toObject();
        const auto a=style.value(s("start")).toInt(-1),n=style.value(s("length")).toInt();
        if(a<0||a>10000||n<=0||n>10000)continue;
        const int start=std::max(0,a-offset),end=std::min(int(layout.text().size()),a+n-offset);
        if(end<=start)continue;
        auto merged=p;
        for(auto it=style.begin();it!=style.end();++it)merged[it.key()]=it.value();
        QTextCharFormat fmt;
        auto font=textFont(merged);
        font.setPixelSize(std::clamp(qRound(sanitizedFontSize(merged)/textFontScale(p)),1,10000));
        font.setUnderline(merged.value(s("underline")).toBool());
        font.setStrikeOut(merged.value(s("strike")).toBool());
        fmt.setFont(font);
        QColor color(merged.value(s("color")).toString());
        if(color.isValid())fmt.setForeground(color);
        ranges.append({start,end-start,fmt});
    }
    layout.setFormats(ranges);
}
static double advance(const QString &text,const QFont &font,const QJsonObject &p,int offset){
    if(!p.contains(s("textRuns")))return QFontMetricsF(font).horizontalAdvance(text);
    QTextLayout layout(text,font);formatRuns(layout,p,offset);
    layout.beginLayout();auto line=layout.createLine();layout.endLayout();
    return line.isValid()?line.horizontalAdvance():0.;
}
TextLayout layoutText(const QJsonObject &p){TextLayout result;result.font=textFont(p);result.fontScale=textFontScale(p);
    if(p.contains(s("flowPath"))){
        const auto bounds=typeOutline(p).boundingRect();
        result.size={std::max(1.,bounds.right()),std::max(1.,bounds.bottom())};
        return result;
    }
    const auto avoidBreak=[&](const QString &line,const QString &token){
        return p.value(s("cjkRules")).toBool()&&!token.isEmpty()&&
            (QStringLiteral("。！？，、；：》）】」”’").contains(token.front())||
             QStringLiteral("《（【「“‘").contains(line.back()));
    };
    const auto paragraph=p.value(s("paragraph")).toObject();const bool box=p.value(s("textMode"))==s("paragraph");const double width=p.value(s("boxWidth")).toDouble(std::numeric_limits<double>::infinity()),left=paragraph.value(s("leftIndent")).toDouble(),right=paragraph.value(s("rightIndent")).toDouble(),first=paragraph.value(s("firstIndent")).toDouble(),leading=p.value(s("lineHeight")).toDouble(1.35);
    double lineHeight=sanitizedFontSize(p)*leading;
    for(auto item:p.value(s("textRuns")).toArray())lineHeight=std::max(lineHeight,std::clamp(item.toObject().value(s("fontSize")).toDouble(),0.,1000.)*leading);double y=0,maximum=12;int index=0,paragraphStart=0;
    static const QRegularExpression tokens(QStringLiteral("[\\p{Latin}\\p{N}\\p{M}'’-]+|[^\\p{Latin}\\p{N}\\p{M}'’-]"));
    for(const auto &content:displayText(p).split(QLatin1Char('\n'))){y+=paragraph.value(s("spaceBefore")).toDouble();QString prefix;if(paragraph.value(s("list"))==s("bullet"))prefix=QStringLiteral("• ");else if(paragraph.value(s("list"))==s("number"))prefix=QString::number(index+1)+s(". ");QString line;int number=0,consumed=0;const auto push=[&](bool last){const double available=std::max(1.,width-left-right-(number==0?first:0)),x=left+(number==0?first:0);result.lines.push_back({line,x,y,available,index,last,paragraphStart+std::max(0,consumed-int(prefix.size())),std::max(0,int(prefix.size())-consumed)});consumed+=int(line.size());maximum=std::max(maximum,advance(line,result.font,p,paragraphStart+consumed-int(line.size()+prefix.size()))*result.fontScale+x);y+=lineHeight;++number;line.clear();};auto matches=tokens.globalMatch(prefix+content);while(matches.hasNext()){const auto token=matches.next().captured();double available=width-left-right-(number==0?first:0);if(box&&!line.isEmpty()&&!avoidBreak(line,token)&&advance(line+token,result.font,p,paragraphStart+consumed-int(prefix.size()))*result.fontScale>available)push(false);for(const auto character:token.toUcs4()){const auto letter=QString::fromUcs4(&character,1);available=width-left-right-(number==0?first:0);if(box&&!line.isEmpty()&&!avoidBreak(line,letter)&&advance(line+letter,result.font,p,paragraphStart+consumed-int(prefix.size()))*result.fontScale>available)push(false);line+=letter;}}push(true);y+=paragraph.value(s("spaceAfter")).toDouble();paragraphStart+=int(content.size())+1;++index;}
    result.size=box?QSizeF(p.value(s("boxWidth")).toDouble(300),p.value(s("boxHeight")).toDouble(200)):QSizeF(maximum,y);return result;
}
static bool cjk(char32_t c){const auto script=QChar::script(c);return script==QChar::Script_Han||script==QChar::Script_Hiragana||script==QChar::Script_Katakana||script==QChar::Script_Hangul;}
struct PlacedTextLine {std::vector<std::pair<QString,double>> fragments;double origin=0,width=0;};
static PlacedTextLine placeTextLine(const TextLine &line,const TextLayout &layout,const QJsonObject &p){const auto align=p.value(s("align")).toString(s("left"));const bool paragraph=p.value(s("textMode"))==s("paragraph");const bool justified=paragraph&&align.startsWith(s("justify-"))&&(!line.last||align==s("justify-all"));const auto lastAlign=align.startsWith(s("justify-"))?align.mid(8):align;const double available=paragraph?line.width:layout.size.width(),origin=paragraph?line.x:0,natural=advance(line.text,layout.font,p,line.start-line.prefix)*layout.fontScale;std::vector<std::pair<QString,double>> fragments;double paintedWidth=natural;
        if(justified){const auto chars=line.text.toUcs4();QList<qsizetype> gaps;for(qsizetype i=0;i+1<chars.size();++i)if(QChar::isSpace(chars[i])||cjk(chars[i])||cjk(chars[i+1]))gaps.append(i);const double extra=std::max(0.,available-natural),spacing=gaps.isEmpty()?0:extra/gaps.size();qsizetype first=0;int passed=0;auto ends=gaps;if(!chars.isEmpty())ends.append(chars.size()-1);for(auto last:ends){const auto text=QString::fromUcs4(chars.constData()+first,last-first+1),before=QString::fromUcs4(chars.constData(),first);if(!text.isEmpty())fragments.emplace_back(text,advance(before,layout.font,p,line.start-line.prefix)*layout.fontScale+spacing*passed);first=last+1;++passed;}if(!gaps.isEmpty()&&extra>0)paintedWidth=available;}
        else fragments.emplace_back(line.text,0);
        const double offset=justified?0:lastAlign==s("center")?(available-paintedWidth)/2:lastAlign==s("right")?available-paintedWidth:0;
return {std::move(fragments),origin+offset,paintedWidth};}
bool typeOverflow(const QJsonObject &p){
    if(p.contains(s("flowPath"))){bool overflow=false;typeOutline(p,&overflow);return overflow;}
    if(p.value(s("textMode"))!=s("paragraph"))return false;
    const auto layout=layoutText(p);
    const auto runs=p.value(s("textRuns")).toArray();
    for(const auto &line:layout.lines){
        const auto placed=placeTextLine(line,layout,p);
        double height=layout.font.pixelSize()*layout.fontScale;
        for(const auto &v:runs){
            const auto run=v.toObject();
            const int from=run.value(s("start")).toInt(),to=from+run.value(s("length")).toInt();
            if(from<line.start+line.text.size()-line.prefix&&to>line.start)
                height=std::max(height,run.value(s("fontSize")).toDouble());
        }
        if(line.y+height>layout.size.height()+.01||placed.origin<-.01||
            placed.width>line.width+.01||placed.origin+placed.width>layout.size.width()+.01)return true;
    }
    return false;
}
QList<InkPath> shapedOutlines(const QJsonObject &p){
    const auto layout=layoutText(p);
    const auto base=QColor(p.value(s("color")).toString());
    const auto styles=p.value(s("textRuns")).toArray();
    const bool rtl=p.value(s("paragraph")).toObject().value(s("direction"))==s("rtl");
    QList<InkPath> result;
    int elements=0;
    for(auto &line:layout.lines){
        auto placed=placeTextLine(line,layout,p);
        int start=line.start-line.prefix;
        for(auto &[text,x]:placed.fragments){
            QTextLayout run(text,layout.font);formatRuns(run,p,start);
            QTextOption option;option.setWrapMode(QTextOption::NoWrap);
            option.setTextDirection(rtl?Qt::RightToLeft:Qt::LeftToRight);run.setTextOption(option);
            run.beginLayout();auto item=run.createLine();
            if(item.isValid())item.setLineWidth(std::max(1.,advance(text,layout.font,p,start)));
            run.endLayout();
            QTransform position;position.translate(placed.origin+x,line.y);position.scale(layout.fontScale,layout.fontScale);
            for(auto &glyphs:run.glyphRuns(0,-1,QTextLayout::RetrieveAll)){
                auto ids=glyphs.glyphIndexes();auto indices=glyphs.stringIndexes();auto positions=glyphs.positions();
                for(int i=0;i<ids.size();++i){
                    auto ink=base;auto index=start+int(indices.value(i));
                    for(auto v:styles){
                        auto st=v.toObject();auto a=st.value(s("start")).toInt();
                        if(index>=a&&index<a+st.value(s("length")).toInt()&&st.contains(s("color")))ink=QColor(st.value(s("color")).toString());
                    }
                    auto path=position.map(glyphs.rawFont().pathForGlyph(ids[i]).translated(positions[i]));
                    if(path.isEmpty())continue;
                    if(result.isEmpty()||result.back().color!=ink)result.append(InkPath{{},ink});
                    result.back().path.setFillRule(Qt::WindingFill);result.back().path.addPath(path);
                    elements+=path.elementCount();
                    if(elements>100000)throw std::runtime_error("Text outline exceeds path limit");
                }
            }
            start+=int(text.size());
        }
        for(bool under:{false,true})if(p.value(s(under?"underline":"strike")).toBool()){
            double em=sanitizedFontSize(p);QPainterPath path;
            path.addRect(placed.origin,line.y+em*(under?1.:.55),placed.width,std::max(1.,em/18));
            result.append(InkPath{path,base});
        }
    }
    return result;
}
QList<QRectF> textCursorGeometry(const QJsonObject &p){
    if(p.contains(s("flowPath"))){QList<QRectF> carets;typeOutline(p,nullptr,nullptr,&carets);return carets;}
    const auto layout=layoutText(p);QList<QRectF> result(p.value(s("text")).toString().size()+1);const auto direction=p.value(s("paragraph")).toObject().value(s("direction")).toString(s("ltr"));const double height=sanitizedFontSize(p)*p.value(s("lineHeight")).toDouble(1.35);
    for(const auto &line:layout.lines){const auto placed=placeTextLine(line,layout,p);int consumed=0;
        for(const auto &[text,x]:placed.fragments){QTextLayout run(text,layout.font);formatRuns(run,p,line.start+consumed-line.prefix);QTextOption option;option.setWrapMode(QTextOption::NoWrap);option.setTextDirection(direction==s("rtl")?Qt::RightToLeft:Qt::LeftToRight);run.setTextOption(option);run.beginLayout();auto item=run.createLine();if(item.isValid())item.setLineWidth(std::max(1.,advance(text,layout.font,p,line.start+consumed-line.prefix)));run.endLayout();
            for(int i=0;i<=text.size();++i){if(consumed+i<line.prefix||!run.isValidCursorPosition(i))continue;const int position=line.start+consumed+i-line.prefix;if(position>=0&&position<result.size())result[position]=QRectF(placed.origin+x+(item.isValid()?item.cursorToX(i)*layout.fontScale:0),line.y,1,height);}consumed+=int(text.size());
        }
        if(line.text.isEmpty()&&line.start<result.size())result[line.start]=QRectF(placed.origin,line.y,1,height);
    }return result;
}
int textPositionAt(const QList<QRectF> &cursors,QPointF point){
    double best=std::numeric_limits<double>::infinity();int result=0;for(int i=0;i<cursors.size();++i){const auto &rect=cursors[i];if(rect.isEmpty())continue;const double vertical=point.y()<rect.top()?rect.top()-point.y():point.y()>rect.bottom()?point.y()-rect.bottom():0;const double distance=vertical*1000000+std::abs(point.x()-rect.x());if(distance<best){best=distance;result=i;}}return result;
}
static void paintTextRaw(QPainter &painter,const QJsonObject &p,const TextLayout &layout){
    const bool paragraph=p.value(s("textMode"))==s("paragraph");const auto direction=p.value(s("paragraph")).toObject().value(s("direction")).toString(s("ltr"));painter.save();painter.setPen(QColor(p.value(s("color")).toString(s("#ffffff"))));if(paragraph)painter.setClipRect(QRectF({},layout.size),Qt::IntersectClip);
    for(const auto &line:layout.lines){const auto placed=placeTextLine(line,layout,p);int consumed=0;const auto &fragments=placed.fragments;const double origin=placed.origin,offset=0,paintedWidth=placed.width;
        for(const auto &[text,x]:fragments){QTextLayout run(text,layout.font);formatRuns(run,p,line.start+consumed-line.prefix);QTextOption option;option.setWrapMode(QTextOption::NoWrap);option.setTextDirection(direction==s("rtl")?Qt::RightToLeft:Qt::LeftToRight);run.setTextOption(option);run.beginLayout();auto item=run.createLine();if(item.isValid())item.setLineWidth(std::max(1.,advance(text,layout.font,p,line.start+consumed-line.prefix)));run.endLayout();painter.save();painter.translate(origin+offset+x,line.y);painter.scale(layout.fontScale,layout.fontScale);run.draw(&painter,{0,0});painter.restore();consumed+=int(text.size());}
        const auto size=sanitizedFontSize(p);if(p.value(s("underline")).toBool())painter.fillRect(QRectF(origin+offset,line.y+size,paintedWidth,std::max(1.,size/18)),painter.pen().color());if(p.value(s("strike")).toBool())painter.fillRect(QRectF(origin+offset,line.y+size*.55,paintedWidth,std::max(1.,size/18)),painter.pen().color());
    }painter.restore();
}
void paintText(QPainter &painter,const QJsonObject &p){
    if(p.contains(s("flowPath"))){typeOutline(p,nullptr,&painter);return;}
    const auto layout=layoutText(p);
    const auto warp=p.value(s("textWarp")).toObject();
    const QString style=warp.value(s("style")).toString(s("none"));
    const double bend=std::clamp(warp.value(s("bend")).toDouble(0.),-100.,100.)/100.;
    const double hDist=std::clamp(warp.value(s("horizontal")).toDouble(0.),-100.,100.)/100.*0.45;
    const double vDist=std::clamp(warp.value(s("vertical")).toDouble(0.),-100.,100.)/100.*0.45;
    if(style==s("none")||(std::abs(bend)<1e-4&&std::abs(hDist)<1e-4&&std::abs(vDist)<1e-4)||layout.size.width()<1||layout.size.height()<1){
        paintTextRaw(painter,p,layout);
        return;
    }
    const double w=layout.size.width(),h=layout.size.height();
    const double ss=std::min(2.,std::min(4096./std::max(1.,w),4096./std::max(1.,h)));
    const int sw=std::max(1,qCeil(w*ss)),sh=std::max(1,qCeil(h*ss));
    QImage src(sw,sh,QImage::Format_ARGB32_Premultiplied);
    src.fill(Qt::transparent);
    {QPainter sp(&src);sp.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);sp.scale(ss,ss);paintTextRaw(sp,p,layout);}
    const double padX=std::min(256.,std::max(16.,w*0.20));
    const double padY=std::min(512.,std::max(24.,h*0.85));
    const int dw=std::max(1,qCeil((w+padX*2.)*ss)),dh=std::max(1,qCeil((h+padY*2.)*ss));
    if(qint64(dw)*dh>16LL*1024*1024){paintTextRaw(painter,p,layout);return;}
    QImage dst(dw,dh,QImage::Format_ARGB32_Premultiplied);
    dst.fill(Qt::transparent);
    const double halfW=w*0.5,halfH=h*0.5;
    auto samplePremul=[&](double fx,double fy)->QRgb{
        const int x0=int(std::floor(fx)),y0=int(std::floor(fy));
        if(x0<-1||y0<-1||x0>=sw||y0>=sh)return 0;
        const double tx=fx-x0,ty=fy-y0;
        auto at=[&](int ix,int iy)->QRgb{return (ix>=0&&iy>=0&&ix<sw&&iy<sh)?reinterpret_cast<const QRgb *>(src.constScanLine(iy))[ix]:0;};
        const QRgb p00=at(x0,y0),p10=at(x0+1,y0),p01=at(x0,y0+1),p11=at(x0+1,y0+1);
        const double w00=(1.-tx)*(1.-ty),w10=tx*(1.-ty),w01=(1.-tx)*ty,w11=tx*ty;
        const int r=std::clamp(qRound(w00*qRed(p00)+w10*qRed(p10)+w01*qRed(p01)+w11*qRed(p11)),0,255);
        const int g=std::clamp(qRound(w00*qGreen(p00)+w10*qGreen(p10)+w01*qGreen(p01)+w11*qGreen(p11)),0,255);
        const int b=std::clamp(qRound(w00*qBlue(p00)+w10*qBlue(p10)+w01*qBlue(p01)+w11*qBlue(p11)),0,255);
        const int a=std::clamp(qRound(w00*qAlpha(p00)+w10*qAlpha(p10)+w01*qAlpha(p01)+w11*qAlpha(p11)),0,255);
        return qRgba(r,g,b,a);
    };
    for(int dy=0;dy<dh;++dy){
        auto *row=reinterpret_cast<QRgb *>(dst.scanLine(dy));
        const double ly=(dy+0.5)/ss-padY;
        const double v=(ly-halfH)/std::max(1.,halfH);
        for(int dx=0;dx<dw;++dx){
            const double lx=(dx+0.5)/ss-padX;
            const double u=(lx-halfW)/std::max(1.,halfW);
            const double denomY=1.+hDist*u,denomX=1.+vDist*v;
            if(std::abs(denomY)<0.15||std::abs(denomX)<0.15)continue;
            double sx=u/denomX,sy=v/denomY;
            if(style==s("arch")){
                sy+=bend*(1.-sx*sx)*0.65;
            }else if(style==s("arc")){
                if(std::abs(bend)>1e-3){
                    const double R=1.6/std::abs(bend);
                    const double cy=(bend>0?R:-R);
                    const double px=sx,py=sy-cy;
                    const double rad=std::hypot(px,py);
                    const double ang=std::atan2(px,bend>0?-py:py);
                    sx=ang*R;
                    sy=(bend>0?(R-rad):(rad-R));
                }
            }else if(style==s("flag")){
                sy+=bend*std::sin(sx*std::numbers::pi)*0.55;
            }else if(style==s("wave")){
                sy+=bend*std::sin(sx*std::numbers::pi*1.5)*0.48;
            }else if(style==s("bulge")){
                const double scaleY=std::max(0.25,1.+bend*(1.-sx*sx)*0.60);
                sy/=scaleY;
            }
            if(sx<-1.05||sx>1.05||sy<-1.05||sy>1.05)continue;
            const double srcX=((sx+1.)*halfW)*ss-0.5;
            const double srcY=((sy+1.)*halfH)*ss-0.5;
            row[dx]=samplePremul(srcX,srcY);
        }
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform,true);
    painter.drawImage(QRectF(-padX,-padY,w+padX*2.,h+padY*2.),dst);
    painter.restore();
}
}
