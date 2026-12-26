#include <QTabletEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QSaveFile>
#include <QImageReader>
#include <QDataStream>
#include "render/cancellation.h"
#include "canvas-view.h"
#include <QColorSpace>
#include "persistence/project-store.h"
#include "render/compositor.h"
#include "render/effect-blend.h"
#include "render/viewport-render.h"
#include "render/text-layout.h"
#include "render/effects.h"
#include "render/gpu-compositor.h"
#include "raster/pixel-read-scope.h"
#include "domain/layer-commands.h"
#include "domain/guides.h"
#include "domain/document-geometry.h"
#include "domain/artboards.h"
#include "domain/shapes.h"
#include <QInputDialog>
#include <QMenu>
#include <QWidgetAction>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QContextMenuEvent>
#include <QInputMethodEvent>
#include <QInputMethod>
#include <QGuiApplication>
#include <QApplication>
#include <QJsonArray>
#include <QPushButton>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QWheelEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QResizeEvent>
#include <QTimer>
#include <QScopeGuard>
#include <QGraphicsView>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QScrollBar>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <cmath>

namespace compositor {
static QString s(const char *v) { return QString::fromLatin1(v); }
class InlineTextEditor final:public QPlainTextEdit {
    QTimer blink_;
    bool caret_=true;
    bool selecting_=false;
    int anchor_=0;
    QJsonObject properties_;
    mutable QJsonObject measured_;
    mutable QList<QRectF> cursors_;
    const QList<QRectF> &cursors()const{auto properties=properties_;properties[s("text")]=toPlainText();if(properties!=measured_){measured_=properties;cursors_=textCursorGeometry(properties);const double scale=textFontScale(properties);for(auto &rect:cursors_)rect=QRectF(rect.topLeft()/scale,rect.size()/scale);}return cursors_;}
    QRectF caretRect()const{const auto &geometry=cursors();const auto position=textCursor().position();return position>=0&&position<geometry.size()?geometry[position]:QRectF();}
    int hit(QPointF position)const{return textPositionAt(cursors(),position);}
    void selectAt(int position,bool extend){auto cursor=textCursor();cursor.setPosition(position,extend?QTextCursor::KeepAnchor:QTextCursor::MoveAnchor);setTextCursor(cursor);}
public:
    QColor ink=Qt::white;
    void setProperties(const QJsonObject &properties){properties_=properties;viewport()->update();}
    InlineTextEditor(){
        // Only the compositor-aligned caret is visible; Qt still handles input
        // and preedit text, whose native layout can differ after line wrapping.
        setCursorWidth(0);
        const int interval=QApplication::cursorFlashTime();if(interval>0){blink_.setInterval(std::max(1,interval/2));connect(&blink_,&QTimer::timeout,this,[this]{caret_=!caret_;viewport()->update();});blink_.start();}connect(this,&QPlainTextEdit::cursorPositionChanged,this,[this]{caret_=true;if(blink_.isActive())blink_.start();viewport()->update();});}
protected:
    void paintEvent(QPaintEvent *event)override{QPlainTextEdit::paintEvent(event);QPainter painter(viewport());const auto cursor=textCursor();if(cursor.hasSelection()){const auto &geometry=cursors();for(int i=cursor.selectionStart();i<cursor.selectionEnd()&&i+1<geometry.size();++i){const auto a=geometry[i],b=geometry[i+1];if(a.isEmpty())continue;const double right=b.y()==a.y()?b.x():a.x()+QFontMetricsF(font()).horizontalAdvance(toPlainText().mid(i,1));painter.fillRect(QRectF(std::min(a.x(),right),a.y(),std::max(1.,std::abs(right-a.x())),a.height()),QColor(100,150,220,85));}}if(hasFocus()&&caret_){painter.setPen(QPen(ink,1));const auto area=caretRect();painter.drawLine(area.topLeft(),area.bottomLeft());}}
    void mousePressEvent(QMouseEvent *event)override{if(event->button()!=Qt::LeftButton){QPlainTextEdit::mousePressEvent(event);return;}setFocus(Qt::MouseFocusReason);const bool extend=event->modifiers().testFlag(Qt::ShiftModifier);selectAt(hit(event->position()),extend);anchor_=textCursor().anchor();selecting_=true;event->accept();}
    void mouseMoveEvent(QMouseEvent *event)override{if(!selecting_){QPlainTextEdit::mouseMoveEvent(event);return;}auto cursor=textCursor();cursor.setPosition(anchor_);cursor.setPosition(hit(event->position()),QTextCursor::KeepAnchor);setTextCursor(cursor);event->accept();}
    void mouseReleaseEvent(QMouseEvent *event)override{if(event->button()==Qt::LeftButton){selecting_=false;event->accept();return;}QPlainTextEdit::mouseReleaseEvent(event);}
    void mouseDoubleClickEvent(QMouseEvent *event)override{if(event->button()!=Qt::LeftButton){QPlainTextEdit::mouseDoubleClickEvent(event);return;}selectAt(hit(event->position()),false);auto cursor=textCursor();cursor.select(QTextCursor::WordUnderCursor);setTextCursor(cursor);anchor_=cursor.anchor();event->accept();}
    void keyPressEvent(QKeyEvent *event)override{if(!(event->modifiers()&(Qt::ControlModifier|Qt::AltModifier))&&(event->key()==Qt::Key_Up||event->key()==Qt::Key_Down||event->key()==Qt::Key_Home||event->key()==Qt::Key_End)){const auto rect=caretRect();auto point=rect.center();if(event->key()==Qt::Key_Up)point.ry()-=rect.height();if(event->key()==Qt::Key_Down)point.ry()+=rect.height();if(event->key()==Qt::Key_Home)point.setX(-1000000);if(event->key()==Qt::Key_End)point.setX(1000000);selectAt(hit(point),event->modifiers().testFlag(Qt::ShiftModifier));event->accept();return;}QPlainTextEdit::keyPressEvent(event);}
    QVariant inputMethodQuery(Qt::InputMethodQuery query)const override{if(query==Qt::ImCursorRectangle&&!properties_.isEmpty())return caretRect();return QPlainTextEdit::inputMethodQuery(query);}
    void inputMethodEvent(QInputMethodEvent *event)override{
        auto attributes=event->attributes();if(!event->preeditString().isEmpty()){QTextCharFormat format;format.setForeground(ink);attributes.append({QInputMethodEvent::TextFormat,0,int(event->preeditString().size()),QVariant::fromValue(format)});}QInputMethodEvent input(event->preeditString(),attributes);input.setCommitString(event->commitString(),event->replacementStart(),event->replacementLength());QPlainTextEdit::inputMethodEvent(&input);event->setAccepted(input.isAccepted());
    }
};
class TextBoxHandle final:public QGraphicsRectItem {
public:
    QString key;
    std::function<void()> started;
    std::function<void(QPointF)> moved;
    std::function<void()> finished;
    explicit TextBoxHandle(QString name):QGraphicsRectItem(-3.5,-3.5,7,7),key(std::move(name)){setBrush(QColor(s("#73a5ff")));setPen(QPen(Qt::white,1));setZValue(10);setAcceptedMouseButtons(Qt::LeftButton);setData(0,s("text-handle-")+key);setCursor(key==s("n")||key==s("s")?Qt::SizeVerCursor:key==s("e")||key==s("w")?Qt::SizeHorCursor:key==s("nw")||key==s("se")?Qt::SizeFDiagCursor:Qt::SizeBDiagCursor);}
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event)override{if(started)started();event->accept();}
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event)override{if(moved)moved(event->scenePos());event->accept();}
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event)override{if(moved)moved(event->scenePos());if(finished)finished();event->accept();}
};
class CanvasTextSurface final:public QGraphicsView {
    QGraphicsScene scene_;
    QGraphicsProxyWidget *proxy_=nullptr;
    QJsonObject style_;
    QGraphicsPolygonItem *frame_=nullptr;
    std::vector<TextBoxHandle *> handles_;
public:
    QPlainTextEdit *editor=nullptr;
    std::function<void(QPointF,Qt::MouseButton,Qt::KeyboardModifiers)> outside;
    std::function<void()> resizeStarted;
    std::function<void(const QString &,QPointF)> resizing;
    explicit CanvasTextSurface(QWidget *parent):QGraphicsView(parent),scene_(this){
        setObjectName(s("native-text-surface"));setScene(&scene_);setFrameShape(QFrame::NoFrame);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setAlignment(Qt::AlignLeft|Qt::AlignTop);setBackgroundBrush(Qt::NoBrush);setAutoFillBackground(false);viewport()->setAutoFillBackground(false);viewport()->setAttribute(Qt::WA_TranslucentBackground);setStyleSheet(QStringLiteral("QGraphicsView { background: transparent; border: 0; }"));setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing|QPainter::SmoothPixmapTransform);
        editor=new InlineTextEditor;editor->setObjectName(s("canvas-text-editor"));editor->setFrameShape(QFrame::NoFrame);editor->setMinimumSize(1,1);editor->document()->setDocumentMargin(0);editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);proxy_=scene_.addWidget(editor);proxy_->setCacheMode(QGraphicsItem::NoCache);
        // The compositor draws committed text once; the widget owns selection,
        // caret, and preedit glyphs without flattening text styles into the UI.
        editor->setStyleSheet(QStringLiteral("QPlainTextEdit { color: transparent; selection-color: transparent; selection-background-color: transparent; background: transparent; border: 0; }"));editor->setAutoFillBackground(false);editor->viewport()->setAutoFillBackground(false);
        scene_.setStickyFocus(true);frame_=scene_.addPolygon({},QPen(QColor(s("#73a5ff")),1,Qt::DashLine));frame_->setAcceptedMouseButtons(Qt::NoButton);frame_->setZValue(9);
        for(const auto &name:QStringList{s("nw"),s("n"),s("ne"),s("e"),s("se"),s("s"),s("sw"),s("w")}){auto *handle=new TextBoxHandle(name);handle->started=[this]{if(resizeStarted)resizeStarted();};handle->moved=[this,handle](QPointF point){if(resizing)resizing(handle->key,point);};handle->finished=[this]{focusEditor();};scene_.addItem(handle);handles_.push_back(handle);}
    }
    void place(const QJsonObject &properties,const QTransform &transform,QSizeF extent){
        static_cast<InlineTextEditor *>(editor)->setProperties(properties);
        const double fontScale=textFontScale(properties);auto editorTransform=transform;editorTransform.scale(fontScale,fontScale);
        auto style=properties;for(const auto *key:{"text","x","y","scale","scaleY","rotation","skew","flipX","flipY","opacity"})style.remove(s(key));
        if(style!=style_){style_=style;const QSignalBlocker blocker(editor);editor->setFont(textFont(properties));static_cast<InlineTextEditor *>(editor)->ink=QColor(properties.value(s("color")).toString(s("#ffffff")));auto palette=editor->palette();palette.setColor(QPalette::Text,Qt::transparent);palette.setColor(QPalette::HighlightedText,Qt::transparent);editor->setPalette(palette);const auto paragraph=properties.value(s("paragraph")).toObject();const bool rtl=paragraph.value(s("direction"))==s("rtl");editor->setLayoutDirection(rtl?Qt::RightToLeft:Qt::LeftToRight);editor->setLineWrapMode(properties.value(s("textMode"))==s("paragraph")?QPlainTextEdit::WidgetWidth:QPlainTextEdit::NoWrap);
            const auto old=editor->textCursor();auto cursor=old;cursor.select(QTextCursor::Document);QTextBlockFormat format;format.setLayoutDirection(rtl?Qt::RightToLeft:Qt::LeftToRight);const auto align=properties.value(s("align")).toString(s("left"));format.setAlignment(align==s("center")?Qt::AlignHCenter:align==s("right")?Qt::AlignRight:align.startsWith(s("justify-"))?Qt::AlignJustify:Qt::AlignLeft);format.setLeftMargin(paragraph.value(s("leftIndent")).toDouble()/fontScale);format.setRightMargin(paragraph.value(s("rightIndent")).toDouble()/fontScale);format.setTextIndent(paragraph.value(s("firstIndent")).toDouble()/fontScale);format.setTopMargin(paragraph.value(s("spaceBefore")).toDouble()/fontScale);format.setBottomMargin(paragraph.value(s("spaceAfter")).toDouble()/fontScale);format.setLineHeight(properties.value(s("fontSize")).toDouble(64)*properties.value(s("lineHeight")).toDouble(1.35)/fontScale,QTextBlockFormat::FixedHeight);cursor.setBlockFormat(format);editor->setTextCursor(old);
        }
        proxy_->resize(extent/fontScale);proxy_->setTransform(editorTransform);proxy_->setOpacity(properties.value(s("opacity")).toDouble(1));setSceneRect(QRectF(QPointF(),size()));
        const bool paragraph=properties.value(s("textMode"))==s("paragraph");frame_->setVisible(paragraph);frame_->setPolygon(transform.map(QPolygonF(QRectF({},extent))));for(auto *handle:handles_){handle->setVisible(paragraph);const auto key=handle->key;handle->setPos(transform.map(QPointF(key.contains(QLatin1Char('w'))?0:key.contains(QLatin1Char('e'))?extent.width():extent.width()/2,key.contains(QLatin1Char('n'))?0:key.contains(QLatin1Char('s'))?extent.height():extent.height()/2)));}
    }
    QTransform editorTransform()const{return proxy_->sceneTransform();}
    void focusEditor(){setFocus(Qt::MouseFocusReason);scene_.setFocus(Qt::MouseFocusReason);proxy_->setFocus(Qt::MouseFocusReason);editor->setFocus(Qt::MouseFocusReason);}
protected:
    void resizeEvent(QResizeEvent *event)override{QGraphicsView::resizeEvent(event);setSceneRect(QRectF(QPointF(),size()));}
    void mousePressEvent(QMouseEvent *event)override{const auto point=mapToScene(event->position().toPoint());bool handle=false;for(auto *item:handles_)handle|=item->isVisible()&&item->contains(item->mapFromScene(point));if(!handle&&!proxy_->contains(proxy_->mapFromScene(point))){if(outside)outside(event->position(),event->button(),event->modifiers());return;}QGraphicsView::mousePressEvent(event);}
};
// Keep the top-level editor raster-backed. A QOpenGLWidget would make every
// panel and native window resize participate in OpenGL window composition.
class CanvasSurface final : public QWidget {
public:
    CanvasView *owner;
    std::unique_ptr<QOffscreenSurface> glSurface;
    std::unique_ptr<QOpenGLContext> glContext;
    std::unique_ptr<GpuCompositor> renderer;
    QImage scene;
    std::optional<quint64> sceneRevision;
    QPointF scenePan;
    double sceneZoom=0;
    QColor sceneBackground;
    int sceneChecker=0;
    double sceneRotation=0;
    bool sceneReady=false,gpuAttempted=false,sceneInteractive=false,sceneFlipped=false;
    quint64 scenePreviewSerial=0;
    QString backend=s("cpu-presented");
    Snapshot gpuPrevious;
    QRectF gpuRegion;
    QImage gpuFrame;
    QRect gpuDamage(const Snapshot &next,QRectF region)const{
        const auto full=region.toAlignedRect();
        if(gpuFrame.isNull()||region!=gpuRegion||gpuPrevious.properties!=next.properties||gpuPrevious.layers.size()!=next.layers.size())return full;
        QRect damage;
        for(size_t i=0;i<next.layers.size();++i){
            const auto &a=gpuPrevious.layers[i],&b=next.layers[i];
            if(a.type()!=s("raster")||a.id()!=b.id()||!b.properties.value(s("filters")).toArray().isEmpty()
               ||!a.mask.isNull()||!b.mask.isNull()||a.pixels.size()!=b.pixels.size())return full;
            if(a.properties!=b.properties){
                const QRectF local({},b.pixels.size());
                damage|=layerTransform(a.properties).mapRect(local).toAlignedRect();
                damage|=layerTransform(b.properties).mapRect(local).toAlignedRect();
            }else if(!a.pixels.sameContent(b.pixels)){
                damage|=layerTransform(b.properties).mapRect(a.pixels.changedTileBounds(b.pixels));
            }
        }
        return damage.isEmpty()?QRect():damage.adjusted(-2,-2,2,2).intersected(full);
    }
    explicit CanvasSurface(CanvasView *view):QWidget(view),owner(view){
        setObjectName(s("native-gpu-surface"));setAttribute(Qt::WA_TransparentForMouseEvents);setAttribute(Qt::WA_OpaquePaintEvent);setFocusPolicy(Qt::NoFocus);
    }
    ~CanvasSurface()override{
        if(glContext&&glSurface&&glContext->makeCurrent(glSurface.get())){renderer.reset();glContext->doneCurrent();}
    }
    QImage gpuImage(const Snapshot &snapshot,QRectF visible,double scale){
        auto *previous=QOpenGLContext::currentContext();auto *previousSurface=previous?previous->surface():nullptr;
        const auto restore=qScopeGuard([&]{if(glContext)glContext->doneCurrent();if(previous&&previousSurface)previous->makeCurrent(previousSurface);});
        if(!gpuAttempted){
            gpuAttempted=true;QSurfaceFormat format;format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);format.setRenderableType(QSurfaceFormat::OpenGL);format.setSamples(0);format.setSwapInterval(0);
            glContext=std::make_unique<QOpenGLContext>();glContext->setFormat(format);if(!glContext->create())throw std::runtime_error("Cannot create offscreen GPU context");
            glSurface=std::make_unique<QOffscreenSurface>();glSurface->setFormat(glContext->format());glSurface->create();
        }
        if(!glContext||!glContext->isValid()||!glSurface||!glSurface->isValid()||!glContext->makeCurrent(glSurface.get()))throw std::runtime_error("Offscreen GPU context unavailable");
        if(!renderer)renderer=std::make_unique<GpuCompositor>();const auto full=visible.toAlignedRect();
        const auto damage=scale==1.?gpuDamage(snapshot,visible):full;
        if(damage.isEmpty())return gpuFrame;
        renderer->compose(snapshot,damage,scale);
        auto image=renderer->readback();
        if(image.isNull())throw std::runtime_error("GPU readback failed");
        setProperty("gpuReadbacks",property("gpuReadbacks").toULongLong()+1);
        setProperty("gpuDamage",damage);
        if(scale!=1.){gpuPrevious={};gpuFrame={};return image;}
        if(damage==full)gpuFrame=image;
        else{QPainter patch(&gpuFrame);patch.setCompositionMode(QPainter::CompositionMode_Source);patch.drawImage(damage.topLeft()-full.topLeft(),image);}
        gpuPrevious=snapshot;gpuRegion=visible;return gpuFrame;
    }
protected:
    void paintEvent(QPaintEvent *)override{
        const double ratio=devicePixelRatioF();const QSize physical=size()*ratio;if(physical.isEmpty())return;const auto visual=owner->document_->visualRevision();const auto previewSerial=owner->property("previewSerial").toULongLong();const bool ready=owner->effectsReady();
        const bool changed=sceneInteractive!=owner->interacting()||!sceneRevision||*sceneRevision!=visual||scenePan!=owner->pan_||sceneZoom!=owner->zoom_||sceneRotation!=owner->viewRotation_||sceneFlipped!=owner->viewFlipped_||sceneBackground!=owner->workspaceBackground||sceneChecker!=owner->checkerSize||sceneReady!=ready||scenePreviewSerial!=previewSerial||scene.devicePixelRatioF()!=ratio;
        // During a resize only the extent changes. Reuse the completed frame
        // until the short resize timer settles; keep edits and zoom responsive.
        if(changed||(scene.size()!=physical&&!owner->surfaceResizeTimer_.isActive())){
            if(scene.size()!=physical||scene.devicePixelRatioF()!=ratio){scene=QImage(physical,QImage::Format_ARGB32_Premultiplied);scene.setDevicePixelRatio(ratio);setProperty("bufferAllocations",property("bufferAllocations").toInt()+1);}
            const auto &snapshot=owner->document_->snapshot();const auto physicalPan=owner->pan_*ratio;const bool aligned=std::abs(physicalPan.x()-std::round(physicalPan.x()))<1e-6&&std::abs(physicalPan.y()-std::round(physicalPan.y()))<1e-6;
            const bool managed=owner->managedPreviewNeeded();
            bool eligible=!owner->viewTransformed()&&owner->tool!=s("brush")&&owner->tool!=s("eraser")&&!owner->retouchTool()&&!owner->toneBrushTool()&&!owner->smudgeTool()&&!owner->zoomPresentation_&&!owner->interacting()&&owner->zoom_>=.5&&(ratio==1||(aligned&&!managed))&&GpuCompositor::supports(snapshot,owner->zoom_);
            if(eligible)for(const auto &layer:snapshot.layers){const auto t=layerTransform(layer.properties);const auto integral=[](double n){return std::abs(n-std::round(n))<1e-8;};
                const bool lattice=integral(t.m11())&&integral(t.m12())&&integral(t.m21())&&integral(t.m22())&&
                    std::abs(std::abs(t.determinant())-1)<1e-8&&std::abs(t.m11())+std::abs(t.m12())<1.01&&std::abs(t.m21())+std::abs(t.m22())<1.01;
                eligible&=integral(t.dx())&&integral(t.dy())&&
                    ((t.m11()==1&&t.m22()==1&&t.m12()==0&&t.m21()==0)||(owner->zoom_==1&&lattice));}
            QPainter content(&scene);owner->paintCanvas(content,!eligible,false);backend=s("cpu-presented");
            if(eligible){const auto visible=owner->visibleDocumentRegion();try{if(!visible.isEmpty())content.drawImage(owner->pan_+QPointF(visible.topLeft())*owner->zoom_,gpuImage(snapshot,visible,owner->zoom_));backend=s("gpu");}catch(const std::exception &error){setProperty("gpuFailure",QString::fromUtf8(error.what()));owner->paintCanvas(content,true,false);}}
            sceneInteractive=owner->interacting();sceneRevision=visual;scenePan=owner->pan_;sceneZoom=owner->zoom_;sceneRotation=owner->viewRotation_;sceneFlipped=owner->viewFlipped_;sceneBackground=owner->workspaceBackground;sceneChecker=owner->checkerSize;sceneReady=owner->effectsReady();scenePreviewSerial=owner->property("previewSerial").toULongLong();setProperty("sceneRenders",property("sceneRenders").toULongLong()+1);
        }
        QPainter painter(this);painter.fillRect(rect(),owner->workspaceBackground);painter.drawImage(QPointF(),scene);owner->paintOverlays(painter);painter.end();setProperty("presentedFrames",property("presentedFrames").toULongLong()+1);if(sceneReady&&sceneRevision){setProperty("presentedVisual",*sceneRevision);if(!scene.isNull()&&!owner->property("initializingPreview").toBool()&&owner->property("sourcePresentationError").toString().isEmpty()&&(!owner->property("firstFrameVisual").isValid()||owner->property("firstFrameVisual").toULongLong()!=*sceneRevision)){owner->setProperty("firstFrameVisual",qulonglong(*sceneRevision));QTimer::singleShot(0,owner,[view=QPointer<CanvasView>(owner)]{if(view&&view->viewportChanged)view->viewportChanged();});}}
    }
};
bool CanvasView::releaseGpuCache(){
    if(!surface_||!surface_->renderer)return true;
    auto *previous=QOpenGLContext::currentContext();
    auto *previousSurface=previous?previous->surface():nullptr;
    if(!surface_->glContext||!surface_->glSurface||!surface_->glContext->makeCurrent(surface_->glSurface.get()))return false;
    const auto restore=qScopeGuard([&]{
        surface_->glContext->doneCurrent();
        if(previous&&previousSurface)previous->makeCurrent(previousSurface);
    });
    surface_->renderer->clear();surface_->gpuPrevious={};surface_->gpuFrame={};surface_->sceneRevision.reset();
    return true;
}
CanvasView::CanvasView(std::shared_ptr<Document> document, QWidget *parent) : QWidget(parent), selection(document->sessionSelection), document_(std::move(document)) {
    viewportRenderCache_=std::make_shared<ViewportRenderCache>();
    setAttribute(Qt::WA_TabletTracking);
    brushSprayTimer_.setInterval(16);connect(&brushSprayTimer_,&QTimer::timeout,this,[this]{if(!dragging_||!stroke_||!brushProfile.spray){brushSprayTimer_.stop();return;}try{paintTo(last_);}catch(const std::exception &e){cancelGesture();if(error)error(QString::fromUtf8(e.what()));}});
    sourceSettleTimer_.setSingleShot(true);sourceSettleTimer_.setInterval(300);connect(&sourceSettleTimer_,&QTimer::timeout,this,[this]{refreshPreview();});
    interactionSettleTimer_.setSingleShot(true);interactionSettleTimer_.setInterval(140);connect(&interactionSettleTimer_,&QTimer::timeout,this,[this]{refreshPreview();if(changed)changed();});
    surfaceResizeTimer_.setSingleShot(true);surfaceResizeTimer_.setInterval(60);connect(&surfaceResizeTimer_,&QTimer::timeout,this,[this]{if(surface_)surface_->update();update();});
    setObjectName(s("canvas")); setFocusPolicy(Qt::StrongFocus); setMouseTracking(true); setMinimumSize(240,180);
    if(QGuiApplication::platformName()==s("windows")&&!qEnvironmentVariableIsSet("COMPOSITOR_DISABLE_GPU")){
        surface_=new CanvasSurface(this);surface_->setGeometry(rect());surface_->show();
    }
}
struct CanvasView::SelectionOverlay {
    std::shared_ptr<const char> identity;QRect area;double scale=0;bool quick=false,aiTint=false;quint64 job=0;
    QImage image;QPainterPath outline;
};
CanvasView::~CanvasView(){cancelRetouch();cancelMoveScene();cancelSharpCamera();cancelColorSample(false);cancelFramePreviews();if(selectionOverlay_&&selectionOverlay_->job&&scheduler)scheduler->cancel(selectionOverlay_->job);selectionOverlay_.reset();cancelSelection();cancelEffects();if(textEditor_){textEditor_->blockSignals(true);if(document_->inTransaction())document_->cancel();textEditor_=nullptr;}delete textSurface_;textSurface_=nullptr;delete surface_;surface_=nullptr;}
// Camera changes reuse source-resolution pixels, independently of draft frames.
struct CanvasView::ZoomPresentation {
    std::vector<QImage> levels;
    double baseScale=1;
    static std::shared_ptr<ZoomPresentation> build(const TiledImage &pixels,const std::function<bool()> &cancelled,const std::shared_ptr<ZoomPresentation> &previous={},QRect damage={}){
        auto result=std::make_shared<ZoomPresentation>();const auto size=pixels.size();const qint64 count=qint64(size.width())*size.height();
        result->baseScale=count<=24LL*1024*1024?1:std::sqrt(8.*1024*1024/count);
        const QSize baseSize=result->baseScale==1?size:QSize(std::max(1,qRound(size.width()*result->baseScale)),std::max(1,qRound(size.height()*result->baseScale)));
        const bool canPatch=previous&&std::abs(previous->baseScale-result->baseScale)<1e-12&&!previous->levels.empty()&&previous->levels.front().size()==baseSize;
        if(canPatch&&damage.isEmpty())return previous;
        QRect dirtyClip;
        if(canPatch){
            result->levels.push_back(previous->levels.front());
            if(result->baseScale==1){
                dirtyClip=damage.intersected(QRect({},size));
                if(!dirtyClip.isEmpty()){QPainter patch(&result->levels.front());patch.setCompositionMode(QPainter::CompositionMode_Source);patch.drawImage(dirtyClip.topLeft(),pixels.region(dirtyClip).convertToFormat(QImage::Format_ARGB32_Premultiplied));}
            }else{
                dirtyClip=damage.intersected(QRect({},size));
                if(!dirtyClip.isEmpty()){
                    const PixelReadScope readScope(true);
                    const int halo=std::min(16384,int(std::ceil(2./result->baseScale))+2);
                    const QRect affected=dirtyClip.adjusted(-halo,-halo,halo,halo).intersected(QRect({},size));
                    QPainter patch(&result->levels.front());
                    patch.setRenderHint(QPainter::Antialiasing);
                    patch.setRenderHint(QPainter::SmoothPixmapTransform);
                    patch.scale(result->baseScale,result->baseScale);
                    for(int y=affected.top()/512*512;y<=affected.bottom();y+=512)for(int x=affected.left()/512*512;x<=affected.right();x+=512){
                        if(cancelled&&cancelled())throw std::runtime_error("Preview cancelled");
                        const QRect part=QRect(x,y,512,512).intersected(QRect({},size)),padded=part.adjusted(-halo,-halo,halo,halo).intersected(QRect({},size));
                        patch.save();const auto restoreTile=qScopeGuard([&]{patch.restore();});
                        patch.setRenderHint(QPainter::Antialiasing,false);
                        auto clip=QRectF(part);if(part.left()==0)clip.setLeft(clip.left()-halo);if(part.top()==0)clip.setTop(clip.top()-halo);if(part.right()==size.width()-1)clip.setRight(clip.right()+halo);if(part.bottom()==size.height()-1)clip.setBottom(clip.bottom()+halo);
                        patch.setClipRect(clip,Qt::IntersectClip);
                        patch.setCompositionMode(QPainter::CompositionMode_Source);
                        patch.fillRect(clip,Qt::transparent);
                        patch.setCompositionMode(QPainter::CompositionMode_SourceOver);
                        patch.setRenderHint(QPainter::Antialiasing,true);
                        patch.drawImage(padded.topLeft(),pixels.region(padded));
                    }
                }
            }
        }else if(result->baseScale==1)result->levels.push_back(pixels.region(QRect({},size)).convertToFormat(QImage::Format_ARGB32_Premultiplied));
        else{const PixelReadScope readScope(true);Snapshot flat;flat.properties=blankDocument(size,std::make_shared<PagePool>()).properties;flat.layers={Layer{baseLayer(s("raster"),s("Display")),pixels,{}}};result->levels.push_back(compositor::render(flat,QRect({},size),result->baseScale,false));}
        while(std::max(result->levels.back().width(),result->levels.back().height())>512){
            if(cancelled&&cancelled())throw std::runtime_error("Preview cancelled");
            const auto &level=result->levels.back();
            result->levels.push_back(level.scaled(std::max(1,level.width()/2),std::max(1,level.height()/2),Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
        }
        return result;
    }
};
void CanvasView::paintZoomPresentation(QPainter &painter){
    if(!zoomPresentation_||zoomPresentation_->levels.empty())return;setProperty("displayedContentVisual",qulonglong(effectsVisual_.value_or(0)));
    const auto &presentation=*zoomPresentation_;const auto size=document_->snapshot().size();const double density=zoom_*painter.device()->devicePixelRatioF();painter.save();const auto restorePainter=qScopeGuard([&]{painter.restore();});painter.setRenderHint(QPainter::SmoothPixmapTransform,true);
    if(density<=presentation.baseScale||presentation.baseScale==1){size_t level=0;while(level+1<presentation.levels.size()&&double(presentation.levels[level+1].width())/size.width()>=density)++level;painter.drawImage(QRectF(pan_,QSizeF(size)*zoom_),presentation.levels[level]);setProperty("zoomSourceScale",double(presentation.levels[level].width())/size.width());}
    else{const PixelReadScope reads(true);const auto visible=visibleDocumentRegion();for(int y=visible.top()/512*512;y<=visible.bottom();y+=512)for(int x=visible.left()/512*512;x<=visible.right();x+=512){const quint64 key=(quint64(y)<<32)|quint32(x);auto *tile=zoomTiles_.object(key);const QRect patch=QRect(x,y,512,512).intersected(QRect({},size));const QRect padded=patch.adjusted(-1,-1,1,1).intersected(QRect({},size));if(!tile){const int end=std::min(x+4*512,(visible.right()/512+1)*512);const QRect band=QRect(x,y,end-x,512).intersected(QRect({},size)).adjusted(-1,-1,1,1).intersected(QRect({},size));const auto pixels=effectsCache_.region(band).convertToFormat(QImage::Format_ARGB32_Premultiplied);for(int column=x;column<end;column+=512){const quint64 entry=(quint64(y)<<32)|quint32(column);if(zoomTiles_.contains(entry))continue;const auto bounds=QRect(column,y,512,512).intersected(QRect({},size)).adjusted(-1,-1,1,1).intersected(QRect({},size));auto image=pixels.copy(bounds.translated(-band.topLeft()));zoomTiles_.insert(entry,new QImage(image),int(image.sizeInBytes()));}tile=zoomTiles_.object(key);}painter.save();const auto restoreTile=qScopeGuard([&]{painter.restore();});painter.setClipRect(QRectF(pan_+QPointF(patch.topLeft())*zoom_,QSizeF(patch.size())*zoom_),Qt::IntersectClip);painter.drawImage(QRectF(pan_+QPointF(padded.topLeft())*zoom_,QSizeF(padded.size())*zoom_),*tile);}setProperty("zoomSourceScale",1.);}
}
// Cache the stationary stack once per move. The moving ink is positioned from
// the live document on every paint, independently of whole-scene worker latency.
struct CanvasView::MoveScene {
    struct Ink {QImage pixels;QPointF origin;double opacity=1,gamma=0;QSizeF extent;QString id,blend;QPointF original;bool moving=false;};
    QImage below,composed,resting;QRegion previousDamage;int derivedLayers=0;Ink moving;std::vector<Ink> above;QRect rectangle;QPointF pan,original;double zoom=0,density=0;QSize viewSize;QString originalId,movingId;bool copy=false,finished=false;quint64 finalVisual=0;std::optional<quint64> paintedVisual;
};
void CanvasView::cancelMoveScene(bool discard){++moveSceneSerial_;const auto job=moveSceneJob_;moveSceneJob_=0;if(job)cameraJobs_.cancel(job);if(discard)moveScene_.reset();setProperty("moveSceneActive",false);}
void CanvasView::finishMoveScene(){setProperty("committedMoveVisual",qulonglong(document_->visualRevision()));cancelMoveScene(false);if(moveScene_){moveScene_->finished=true;moveScene_->finalVisual=document_->visualRevision();if(moveScene_->copy&&moveCopied_)moveScene_->movingId=document_->snapshot().activeId();}}
bool CanvasView::moveSceneValid()const{
    if(!moveScene_||moveScene_->viewSize!=size()||moveScene_->pan!=pan_||moveScene_->zoom!=zoom_||moveScene_->density!=zoom_*devicePixelRatioF())return false;
    for(const auto &ink:moveScene_->above)if(ink.moving&&ink.pixels.isNull()){const auto *layer=document_->snapshot().find(moveScene_->copy&&moveCopied_?document_->snapshot().activeId():ink.id);if(layer&&layerTransform(layer->properties).mapRect(QRectF({},layerSize(*layer))).adjusted(-effectPadding(layer->properties)-4,-effectPadding(layer->properties)-4,effectPadding(layer->properties)+4,effectPadding(layer->properties)+4).intersects(moveScene_->rectangle))return false;}
    if(moveScene_->moving.pixels.isNull()&&moveScene_->moving.moving){const auto *layer=document_->snapshot().find(moveScene_->copy&&moveCopied_?document_->snapshot().activeId():moveScene_->moving.id);if(layer&&layerTransform(layer->properties).mapRect(QRectF({},layerSize(*layer))).adjusted(-effectPadding(layer->properties)-4,-effectPadding(layer->properties)-4,effectPadding(layer->properties)+4,effectPadding(layer->properties)+4).intersects(moveScene_->rectangle))return false;}
    if(propertyInteraction_&&document_->inTransaction())return moveBaseline_.has_value();
    if(dragging_)return tool==s("move")&&moveBaseline_.has_value()&&!moveMaskOnly_&&(!moveScene_->copy||moveCopied_);
    return moveScene_->finished&&moveScene_->finalVisual==document_->visualRevision();
}
void CanvasView::setPropertyInteraction(bool active,const QString &path){
    if(active){if(path!=s("x")&&path!=s("y")&&path!=s("opacity"))return;cancelSharpCamera();propertyInteraction_=true;moveBaseline_=document_->snapshot();moveCopy_=moveCopied_=moveMaskOnly_=false;prepareMoveScene();}
    else if(propertyInteraction_){finishMoveScene();propertyInteraction_=false;moveBaseline_.reset();moveTranslation_.reset();sourceSettleTimer_.start();refreshPreview();}
}
void CanvasView::prepareMoveScene(){
    if(viewTransformed())return;
    const auto resting=moveSceneValid()?moveScene_->composed:QImage();setProperty("moveSceneStatus",QStringLiteral("eligibility"));cancelMoveScene();if(!scheduler||!moveBaseline_||moveMaskOnly_)return;const auto snapshot=*moveBaseline_;auto selected=snapshot.selectedLayers;if(!selected.contains(snapshot.activeId()))selected={snapshot.activeId()};if((selected.size()!=1&&moveCopy_)||snapshot.properties.value(s("colorMode")).toString(s("RGB"))!=s("RGB"))return;
    const auto *moving=snapshot.find(snapshot.activeId());if(!moving||moving->type()==s("group")||moving->type()==s("adjustment")||moving->properties.value(s("clipping")).toBool()||(!moving->mask.isNull()&&!moving->properties.value(s("mask")).toObject().value(s("linked")).toBool()))return;
    for(const auto &layer:snapshot.layers)if(selected.contains(layer.id())&&(layer.type()==s("group")||layer.type()==s("adjustment")||(!layer.mask.isNull()&&!layer.properties.value(s("mask")).toObject().value(s("linked")).toBool())))return;
    for(const auto &layer:snapshot.layers)if(layerVisible(snapshot,layer)&&layer.type()==s("group")){const auto blend=layer.properties.value(s("blend")).toString();if(layer.properties.value(s("clipping")).toBool()||layer.properties.value(s("fillOpacity")).toDouble(1)!=1||layer.properties.contains(s("artboard"))||!layer.mask.isNull()||effectsEnabled(layer.properties)||layer.properties.value(s("opacity")).toDouble(1)!=1||(blend!=s("pass-through")&&blend!=s("source-over")))return;}
    std::vector<Layer> ordered;std::function<void(const QString &)> gather=[&](const QString &parent){for(const auto &layer:snapshot.layers)if(layer.properties.value(s("parentId")).toString()==parent&&layer.properties.value(s("visible")).toBool(true)){if(layer.type()==s("group"))gather(layer.id());else ordered.push_back(layer);}};gather({});auto where=std::find_if(ordered.begin(),ordered.end(),[&](const Layer &l){return selected.contains(l.id());});if(where==ordered.end())return;const auto index=size_t(where-ordered.begin());for(size_t i=index+1;i<ordered.size();++i)if(ordered[i].type()==s("adjustment")||ordered[i].properties.value(s("clipping")).toBool())return;
    if(ordered[index].properties.value(s("clipping")).toBool())return;
    for(size_t i=index;i<ordered.size();++i)if(ordered[i].properties.value(s("blend"))!=s("source-over")){auto parent=ordered[i].properties.value(s("parentId")).toString();while(!parent.isEmpty()){const auto *group=snapshot.find(parent);if(!group||group->properties.value(s("blend"))!=s("pass-through"))return;parent=group->properties.value(s("parentId")).toString();}}
    auto scene=std::make_shared<MoveScene>();scene->rectangle=visibleDocumentRegion();scene->pan=pan_;scene->zoom=zoom_;scene->density=zoom_*devicePixelRatioF();scene->viewSize=size();scene->originalId=scene->movingId=moving->id();scene->original={moving->properties.value(s("x")).toDouble(),moving->properties.value(s("y")).toDouble()};scene->copy=moveCopy_;if(scene->rectangle.isEmpty())return;
    const auto serial=++moveSceneSerial_;const auto rectangle=scene->rectangle;const auto density=scene->density;const QSize projected(std::max(1,qRound(rectangle.width()*density)),std::max(1,qRound(rectangle.height()*density)));const auto reserve=renderReservation(snapshot,rectangle.size(),projected)+128LL*1024*1024;setProperty("moveSceneReserve",qlonglong(reserve));if(reserve>512LL*1024*1024)return;
    // Preserve the already displayed pixels outside the moving material. Every
    // temporary surface uses the same device-pixel origin as the resting canvas.
    if(!resting.isNull())scene->resting=resting;else if(zoomPresentation_&&effectsVisual_&&*effectsVisual_==document_->visualRevision()){
        scene->resting=QImage(size()*devicePixelRatioF(),QImage::Format_ARGB32_Premultiplied);scene->resting.setDevicePixelRatio(devicePixelRatioF());scene->resting.fill(Qt::transparent);{QPainter painter(&scene->resting);paintZoomPresentation(painter);}scene->resting.setDevicePixelRatio(1);
    }
    QPointer<CanvasView> owner(this);
    setProperty("moveSceneStatus",QStringLiteral("preparing"));moveSceneJob_=cameraJobs_.submit(document_->id(),QStringLiteral("准备移动显示"),reserve,[snapshot,ordered,index,scene,selected,derived=sourceLayerSurfaces_,derivedSnapshot=effectsSnapshot_](const Scheduler::Cancellation &cancel)->QVariant{QElapsedTimer elapsed;elapsed.start();const RenderCancellationScope scope([cancel]{return cancel->load();});auto sourceProperties=snapshot.properties;sourceProperties.remove(s("activeId"));auto cachedProperties=derivedSnapshot?derivedSnapshot->properties:QJsonObject();cachedProperties.remove(s("activeId"));const bool derivedCompatible=derivedSnapshot&&sourceProperties==cachedProperties&&snapshot.colorProfile==derivedSnapshot->colorProfile;QSet<QString> keep;for(size_t i=0;i<index+(scene->copy?1:0);++i)keep.insert(ordered[i].id());auto below=snapshot;below.layers.erase(std::remove_if(below.layers.begin(),below.layers.end(),[&](const Layer &l){return l.type()!=s("group")&&!keep.contains(l.id());}),below.layers.end());for(auto &layer:below.layers){const auto cached=derived.constFind(layer.id());const auto *original=derivedSnapshot?derivedSnapshot->find(layer.id()):nullptr;if(!derivedCompatible||cached==derived.cend()||!original||original->properties!=layer.properties||!original->pixels.sameContent(layer.pixels)||!original->mask.sameContent(layer.mask)||original->attachments!=layer.attachments)continue;
            auto properties=baseLayer(s("raster"),layer.properties.value(s("name")).toString());for(const auto *key:{"id","parentId","opacity","blend","visible","locked","clipping"})if(layer.properties.contains(s(key)))properties[s(key)]=layer.properties.value(s(key));properties[s("x")]=cached->second.x();properties[s("y")]=cached->second.y();layer=Layer{properties,cached->first,{}};++scene->derivedLayers;}
        const auto under=compositor::render(below,scene->rectangle,scene->density,true,false,true);const double ratio=scene->density/scene->zoom;scene->below=QImage(scene->viewSize*ratio,QImage::Format_ARGB32_Premultiplied);scene->below.fill(Qt::transparent);{QPainter painter(&scene->below);painter.drawImage(QRectF(scene->pan*ratio+QPointF(scene->rectangle.topLeft())*scene->density,QSizeF(scene->rectangle.size())*scene->density),under);}qint64 bytes=0;
        const auto ink=[&](const Layer &layer){const int padding=effectPadding(layer.properties)+4;if(!layerTransform(layer.properties).mapRect(QRectF({},layerSize(layer))).adjusted(-padding,-padding,padding,padding).intersects(scene->rectangle)){MoveScene::Ink hidden;hidden.id=layer.id();hidden.moving=selected.contains(layer.id());return hidden;}NativeLayerSurface surface;QPointF inkOrigin;
            const auto cached=derived.constFind(layer.id());const auto *original=derivedSnapshot?derivedSnapshot->find(layer.id()):nullptr;
            if(derivedCompatible&&cached!=derived.cend()&&original&&original->properties==layer.properties&&original->pixels.sameContent(layer.pixels)&&original->mask.sameContent(layer.mask)&&original->attachments==layer.attachments){const PixelReadScope reads(true);surface={cached->first.region(QRect({},cached->first.size())).convertToFormat(QImage::Format_ARGB32_Premultiplied),QRect({},cached->second.size())};inkOrigin=cached->second.topLeft();++scene->derivedLayers;}
            else{surface=nativeLayerSurface(layer,scene->density);inkOrigin=QPointF(layer.properties.value(s("x")).toDouble(),layer.properties.value(s("y")).toDouble())+QPointF(surface.rectangle.topLeft());}
            if(surface.pixels.isNull())throw std::runtime_error("Move ink exceeds cache limit");
            // Minify moving ink with a mip that still resolves every device pixel,
            // so fine texture does not shimmer as its subpixel position changes.
            if(selected.contains(layer.id()))while(surface.pixels.width()/2>=surface.rectangle.width()*scene->density&&surface.pixels.height()/2>=surface.rectangle.height()*scene->density&&surface.pixels.width()>1&&surface.pixels.height()>1){checkRenderCancellation();surface.pixels=surface.pixels.scaled(surface.pixels.width()/2,surface.pixels.height()/2,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);}
            bytes+=surface.pixels.sizeInBytes();if(bytes>256LL*1024*1024)throw std::runtime_error("Move ink budget exceeded");const auto props=layer.properties;const double gamma=layer.type()==s("text")&&props.value(s("blend"))==s("source-over")&&!effectsEnabled(props)?props.value(s("textBlendGamma")).toDouble():0;return MoveScene::Ink{surface.pixels,inkOrigin,props.value(s("opacity")).toDouble(1),gamma,QSizeF(surface.rectangle.size()),layer.id(),props.value(s("blend")).toString(),QPointF(props.value(s("x")).toDouble(),props.value(s("y")).toDouble()),selected.contains(layer.id())};};scene->moving=ink(ordered[index]);for(size_t i=index+1;i<ordered.size();++i){checkRenderCancellation();scene->above.push_back(ink(ordered[i]));}return elapsed.nsecsElapsed()/1e6;},[owner,scene,serial](const Scheduler::Result &result){if(!owner||owner->moveSceneSerial_!=serial)return;owner->moveSceneJob_=0;owner->setProperty("moveSceneError",result.error);owner->setProperty("moveSceneStatus",result.error.isEmpty()?QStringLiteral("ready"):result.error);if(result.cancelled||!result.error.isEmpty()||(!owner->propertyInteraction_&&(!owner->dragging_||owner->tool!=s("move"))))return;owner->moveScene_=scene;owner->setProperty("moveScenePrepareMs",result.value.toDouble());owner->setProperty("moveSceneDerivedLayers",scene->derivedLayers);owner->cancelFramePreviews();owner->setProperty("previewSerial",owner->property("previewSerial").toULongLong()+1);owner->update();});
}
bool CanvasView::paintMoveScene(QPainter &painter){
    if(!moveSceneValid())return false;auto &scene=*moveScene_;if(dragging_&&scene.copy)scene.movingId=document_->snapshot().activeId();if(!document_->snapshot().find(scene.movingId))return false;const auto visual=document_->visualRevision();
    if(!scene.paintedVisual||*scene.paintedVisual!=visual){
        QElapsedTimer clock;clock.start();const QPointF devicePan=scene.pan*(scene.density/scene.zoom);
        const auto currentFor=[&](const MoveScene::Ink &ink){return ink.moving?document_->snapshot().find(scene.copy?scene.movingId:ink.id):nullptr;};
        const auto targetFor=[&](const MoveScene::Ink &ink){const auto *current=currentFor(ink);const auto delta=current?QPointF(current->properties.value(s("x")).toDouble(),current->properties.value(s("y")).toDouble())-ink.original:QPointF();return QRectF(devicePan+(ink.origin+delta)*scene.density,ink.extent*scene.density);};
        QRegion damage;bool original=!scene.copy;
        const auto include=[&](const MoveScene::Ink &ink){if(!ink.moving||ink.pixels.isNull())return;const auto target=targetFor(ink);damage+=target.toAlignedRect().adjusted(-2,-2,2,2);if(!scene.copy)damage+=QRectF(devicePan+ink.origin*scene.density,ink.extent*scene.density).toAlignedRect().adjusted(-2,-2,2,2);const auto *current=currentFor(ink);original&=current&&QPointF(current->properties.value(s("x")).toDouble(),current->properties.value(s("y")).toDouble())==ink.original&&current->properties.value(s("opacity")).toDouble(1)==ink.opacity;};
        include(scene.moving);for(const auto &ink:scene.above)include(ink);const auto nextDamage=damage;damage=(scene.resting.isNull()?damage+scene.previousDamage:damage).intersected(scene.below.rect());
        if(original&&!scene.resting.isNull()){scene.composed=scene.resting;scene.previousDamage=nextDamage;}
        else{
            if(scene.composed.isNull()){scene.composed=scene.resting.isNull()?scene.below.copy():scene.resting.copy();if(scene.resting.isNull())damage=scene.below.rect();}
            if(!scene.resting.isNull()){QPainter p(&scene.composed);p.setClipRegion(scene.previousDamage);p.setCompositionMode(QPainter::CompositionMode_Source);p.drawImage(0,0,scene.resting);}
            {QPainter p(&scene.composed);p.setClipRegion(damage);p.setCompositionMode(QPainter::CompositionMode_Source);p.drawImage(0,0,scene.below);}
            const auto draw=[&](const MoveScene::Ink &ink){if(ink.pixels.isNull())return;const auto target=targetFor(ink);const auto clip=target.toAlignedRect().intersected(scene.composed.rect());if(clip.isEmpty()||!damage.intersects(clip))return;const auto *current=currentFor(ink);const double opacity=current?current->properties.value(s("opacity")).toDouble(1):ink.opacity;
                if(ink.gamma>0){QImage top(clip.size(),QImage::Format_ARGB32_Premultiplied);top.fill(Qt::transparent);{QPainter p(&top);p.setRenderHint(QPainter::SmoothPixmapTransform);p.translate(-clip.x(),-clip.y());p.drawImage(target,ink.pixels);}auto base=scene.composed.copy(clip);blendTextGamma(base,top,opacity,ink.gamma);QPainter p(&scene.composed);p.setClipRegion(damage);p.setCompositionMode(QPainter::CompositionMode_Source);p.drawImage(clip.topLeft(),base);}
                else if(!isNativeQtBlendMode(ink.blend)){QImage top(clip.size(),QImage::Format_ARGB32_Premultiplied);top.fill(Qt::transparent);{QPainter p(&top);p.setRenderHint(QPainter::SmoothPixmapTransform);p.translate(-clip.x(),-clip.y());p.drawImage(target,ink.pixels);}auto base=scene.composed.copy(clip);compositeLayerSurface(base,top,ink.blend,opacity);QPainter p(&scene.composed);p.setClipRegion(damage);p.setCompositionMode(QPainter::CompositionMode_Source);p.drawImage(clip.topLeft(),base);}
                else{QPainter p(&scene.composed);p.setClipRegion(damage);p.setRenderHint(QPainter::SmoothPixmapTransform);p.setOpacity(opacity);p.setCompositionMode(blendMode(ink.blend));p.drawImage(target,ink.pixels);}
            };draw(scene.moving);for(const auto &ink:scene.above)draw(ink);scene.previousDamage=nextDamage;
        }
        scene.paintedVisual=visual;setProperty("moveSceneCompositeMs",clock.nsecsElapsed()/1e6);
    }
    painter.drawImage(QRectF(QPointF(),QSizeF(scene.viewSize)),scene.composed);setProperty("displayedContentVisual",qulonglong(visual));setProperty("moveSceneActive",true);return true;
}

struct CanvasView::FramePreview {
    QImage pixels;
    QColorSpace colorSpace;
    QRect rectangle,requestedRectangle,viewRectangle;
    double scale=0,requestedScale=0,viewScale=0;
    std::optional<quint64> visual,requestedVisual;
    quint64 serial=0,job=0;
    QString error;
};
// Requested camera changes are rendered off the GUI thread. Publish pixels and
// their camera together; pointer gestures always hit the view actually shown.
void CanvasView::cancelSharpCamera(bool applyTarget){
    const auto pending=applyTarget?pendingMove_:std::nullopt;setProperty("cameraPending",false);pendingMove_.reset();++cameraSerial_;const auto job=cameraJob_;cameraJob_=0;if(applyTarget&&cameraTarget_){zoom_=cameraTarget_->zoom;pan_=cameraTarget_->pan;syncTextEditor();}cameraTarget_.reset();if(job)cameraJobs_.cancel(job);if(pending){pendingMove_=pending;QTimer::singleShot(0,this,[this]{replayPendingMove();});}
}
void CanvasView::translateCamera(QPointF delta){
    if(viewTransformed()){const auto inv=viewTransform().inverted();delta=inv.map(delta)-inv.map(QPointF());}
    const auto base=cameraTarget_.value_or(CameraTarget{zoom_,pan_});const auto next=base.pan+delta;
    const auto region=QRectF(-next/base.zoom,(QPointF(width(),height())-next)/base.zoom).toAlignedRect().intersected(QRect({},document_->snapshot().size()));
    const bool full=zoomPresentation_&&effectsVisual_&&*effectsVisual_==document_->visualRevision();
    const bool sharp=sharpCameraVisual_&&*sharpCameraVisual_==document_->visualRevision()&&sharpCameraRectangle_.contains(region)&&sharpCameraScale_+1e-6>=std::min(1.,base.zoom*devicePixelRatioF());
    if(base.zoom==zoom_&&(full||sharp||region.isEmpty())){pan_=next;if(cameraTarget_)cameraTarget_=CameraTarget{base.zoom,next};syncTextEditor();if(viewportChanged)viewportChanged();
        const int margin=qCeil(96./(zoom_*devicePixelRatioF()));if(!full&&!sharpCameraRectangle_.contains(region.adjusted(-margin,-margin,margin,margin).intersected(QRect({},document_->snapshot().size()))))requestSharpCamera(zoom_,next);
    }else requestSharpCamera(base.zoom,next);
    sourceSettleTimer_.start();interactionSettleTimer_.start();update();
}
void CanvasView::primeViewport(){
    if(scheduler&&managedPreviewNeeded()&&!property("startupVersion").toByteArray().isEmpty()
       &&document_->visualRevision()==0&&!cameraJob_){
        requestSharpCamera(zoom_,pan_);
    }
}
static QString viewportFile(const QString &root,const QString &path,const QByteArray &version,QRect rect,double density){
    if(root.isEmpty()||path.isEmpty()||version.isEmpty())return {};
    QByteArray key;QDataStream stream(&key,QIODevice::WriteOnly);
    stream<<QCoreApplication::applicationVersion()<<ProjectStore::pathKey(path)<<version<<rect<<density;
    return QDir(root).filePath(QString::fromLatin1(QCryptographicHash::hash(key,QCryptographicHash::Sha256).toHex())+s(".png"));
}
void CanvasView::requestSharpCamera(double zoom,QPointF pan){
    if(property("initializingPreview").toBool())return;
    if(!property("sourcePresentationError").toString().isEmpty()&&property("cameraFailedVisual").isValid()&&property("cameraFailedVisual").toULongLong()==document_->visualRevision()&&property("cameraFailedZoom").toDouble()==zoom&&property("cameraFailedPan").toPointF()==pan)return;

    const auto desiredRegion=QRectF(-pan/zoom,(QPointF(width(),height())-pan)/zoom).toAlignedRect().intersected(QRect({},document_->snapshot().size()));
    if(sharpCameraVisual_&&*sharpCameraVisual_==document_->visualRevision()&&sharpCameraRectangle_.contains(desiredRegion)&&sharpCameraScale_+1e-6>=std::min(1.,zoom*devicePixelRatioF())){const auto pending=pendingMove_;cancelSharpCamera();zoom_=zoom;pan_=pan;syncTextEditor();if(viewportChanged)viewportChanged();update();if(pending){pendingMove_=pending;QTimer::singleShot(0,this,[this]{replayPendingMove();});}return;}
    setProperty("sourcePresentationError",QString());setProperty("cameraFailedVisual",QVariant());setProperty("cameraPending",true);cameraTarget_=CameraTarget{zoom,pan};if(cameraJob_)return;const auto target=*cameraTarget_;const auto visual=document_->visualRevision();const auto serial=++cameraSerial_;const auto snapshot=document_->snapshot();const int margin=qCeil(128./(zoom*devicePixelRatioF()));const auto rectangle=QRectF(-pan/zoom,(QPointF(width(),height())-pan)/zoom).toAlignedRect().adjusted(-margin,-margin,margin,margin).intersected(QRect({},snapshot.size()));const double requestedDensity=std::min(1.,zoom*devicePixelRatioF());const double density=requestedDensity;
    const auto disk=visual==0&&!property("firstFrameVisual").isValid()?viewportFile(property("startupCacheRoot").toString(),document_->path(),property("startupVersion").toByteArray(),rectangle,density):QString();
    struct Output{QImage pixels;double ms=0;bool hit=false;};auto result=std::make_shared<Output>();QPointer<CanvasView> owner(this);const QSize projected(std::max(1,qRound(rectangle.width()*density)),std::max(1,qRound(rectangle.height()*density)));
    try{cameraJob_=cameraJobs_.submit(document_->id(),QStringLiteral("清晰视口"),512LL*1024*1024,[snapshot,rectangle,density,projected,result,disk,cache=viewportRenderCache_](const Scheduler::Cancellation &cancel)->QVariant{QElapsedTimer elapsed;elapsed.start();
        if(!disk.isEmpty()&&QFileInfo::exists(disk)){
            QImageReader reader(disk,"png");
            if(reader.size()==projected){
                result->pixels=reader.read();
                if(!result->pixels.isNull()){result->hit=true;result->ms=elapsed.nsecsElapsed()/1e6;return true;}
            }
        }
        const auto reservation=renderReservation(snapshot,rectangle.size(),projected);const RenderCancellationScope scope([cancel]{return cancel->load();});const PixelReadScope reads(true);if(!rectangle.isEmpty()){if(reservation<=512LL*1024*1024&&!hasLayerEffects(snapshot))result->pixels=compositor::render(snapshot,rectangle,density,true,false,true);else result->pixels=renderViewport(snapshot,rectangle,density,[cancel]{return cancel->load();},cache.get(),!hasLayerEffects(snapshot));}result->ms=elapsed.nsecsElapsed()/1e6;return true;},[owner,target,visual,serial,rectangle,density,result,disk](const Scheduler::Result &outcome){
        if(!owner||owner->cameraSerial_!=serial)return;owner->cameraJob_=0;
        if(!outcome.error.isEmpty()){owner->setProperty("cameraPending",false);owner->setProperty("sourcePresentationError",outcome.error);owner->setProperty("cameraFailedVisual",qulonglong(visual));owner->setProperty("cameraFailedZoom",target.zoom);owner->setProperty("cameraFailedPan",target.pan);owner->cameraTarget_.reset();owner->pendingMove_.reset();owner->update();if(owner->error)owner->error(outcome.error);return;}
        if(outcome.cancelled||owner->document_->visualRevision()!=visual||(owner->dragging_&&!owner->panning_)){owner->setProperty("cameraPending",false);owner->cameraTarget_.reset();owner->pendingMove_.reset();owner->update();return;}
        const auto desired=owner->cameraTarget_;const bool reversed=desired&&(target.zoom-owner->zoom_)*(desired->zoom-owner->zoom_)<0;
        auto published=target;bool stalePan=false;if(desired&&std::min(1.,desired->zoom*owner->devicePixelRatioF())<=density+1e-6){const auto region=QRectF(-desired->pan/desired->zoom,(QPointF(owner->width(),owner->height())-desired->pan)/desired->zoom).toAlignedRect().intersected(QRect({},owner->document_->snapshot().size()));stalePan=!region.isEmpty()&&!rectangle.contains(region);if(!stalePan)published=*desired;}
        // A zoom-out request can outrun the prepared viewport's margin. Publish
        // a sharp intermediate target that still advances toward the latest input;
        // do not publish an obsolete pan, an overshoot, or a reversed zoom.
        const bool advancing=desired&&((owner->zoom_<target.zoom&&target.zoom<=desired->zoom)||(desired->zoom<=target.zoom&&target.zoom<owner->zoom_));const bool publish=!reversed&&(!stalePan||advancing);
        if(publish&&!disk.isEmpty()){
            owner->setProperty("persistentViewportHit",result->hit);
            if(!result->hit&&owner->scheduler&&!result->pixels.isNull()&&result->pixels.sizeInBytes()<=48*1024*1024){
                try{owner->scheduler->submit(s("viewport-cache"),QStringLiteral("缓存首屏"),48LL*1024*1024,
                    [disk,result](const Scheduler::Cancellation &cancel)->QVariant{
                        QDir dir=QFileInfo(disk).absoluteDir();
                        if(cancel->load()||!dir.mkpath(s(".")))return false;
                        QSaveFile file(disk);
                        if(!file.open(QIODevice::WriteOnly)||!result->pixels.save(&file,"PNG",10)||cancel->load()||!file.commit())return false;
                        qint64 total=0;
                        for(const auto &entry:dir.entryInfoList({s("*.png")},QDir::Files|QDir::NoSymLinks,QDir::Time))
                            if((total+=entry.size())>256LL*1024*1024)QFile::remove(entry.absoluteFilePath());
                        return true;
                    },[](const Scheduler::Result &){},Scheduler::Priority::Background);
                }catch(const std::exception &){ /* Optional cache must never block opening. */ }
            }
        }
        if(publish){owner->sharpCameraPixels_=result->pixels;owner->sharpCameraVisual_=visual;owner->sharpCameraRectangle_=rectangle;owner->sharpCameraScale_=density;owner->zoom_=published.zoom;owner->pan_=published.pan;owner->syncTextEditor();owner->setProperty("sharpCameraWorkMs",result->ms);owner->setProperty("sharpCameraRevision",qulonglong(visual));owner->setProperty("zoomPresentationReady",true);owner->setProperty("previewSerial",owner->property("previewSerial").toULongLong()+1);if(owner->viewportChanged)owner->viewportChanged();}
        if(!desired||(publish&&desired->zoom==published.zoom&&desired->pan==published.pan))owner->cameraTarget_.reset();
        if(!owner->cameraTarget_&&!owner->pendingMove_)owner->setProperty("cameraPending",false);owner->update();if(!owner->cameraTarget_&&owner->pendingMove_)QTimer::singleShot(0,owner,[owner]{if(owner)owner->replayPendingMove();});if(owner->cameraTarget_)QTimer::singleShot(0,owner,[owner]{if(owner&&owner->cameraTarget_)owner->requestSharpCamera(owner->cameraTarget_->zoom,owner->cameraTarget_->pan);});
    });}catch(const std::exception &error){cameraJob_=0;cameraTarget_.reset();pendingMove_.reset();setProperty("cameraPending",false);setProperty("sourcePresentationError",QString::fromUtf8(error.what()));setProperty("cameraFailedVisual",qulonglong(visual));setProperty("cameraFailedZoom",zoom);setProperty("cameraFailedPan",pan);}
}
void CanvasView::paintSharpCamera(QPainter &painter){
    if(property("sourcePresentationPending").toBool()&&!zoomPresentation_&&!sharpCameraVisual_)return;
    if(zoomPresentation_&&effectsJob_&&property("visibilityEdit").isValid()&&
       property("visibilityEdit").toULongLong()==document_->visualRevision()){
        paintZoomPresentation(painter);return;
    }
    const auto rectangle=visibleDocumentRegion();const auto density=std::min(1.,zoom_*painter.device()->devicePixelRatioF());const auto visual=document_->visualRevision();
    if((!sharpCameraVisual_||*sharpCameraVisual_!=visual||(!rectangle.isEmpty()&&!sharpCameraRectangle_.contains(rectangle))||sharpCameraScale_+1e-6<density)&&!cameraTarget_)requestSharpCamera(zoom_,pan_);
    const auto &frame=framePreviews_[0];
    painter.save();const auto restorePainter=qScopeGuard([&]{painter.restore();});painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if(frame&&!frame->pixels.isNull()&&frame->rectangle.contains(rectangle)&&frame->scale+.000001>=density&&frame->visual&&(!sharpCameraVisual_||*frame->visual>*sharpCameraVisual_)){setProperty("displayedContentVisual",qulonglong(frame->visual.value_or(0)));painter.drawImage(QRectF(pan_+QPointF(frame->rectangle.topLeft())*zoom_,QSizeF(frame->rectangle.size())*zoom_),frame->pixels);}
    else if(!sharpCameraPixels_.isNull()&&sharpCameraRectangle_.contains(rectangle)&&sharpCameraScale_+.000001>=density){setProperty("displayedContentVisual",qulonglong(sharpCameraVisual_.value_or(0)));painter.drawImage(QRectF(pan_+QPointF(sharpCameraRectangle_.topLeft())*zoom_,QSizeF(sharpCameraRectangle_.size())*zoom_),sharpCameraPixels_);}
    else if(zoomPresentation_)paintZoomPresentation(painter);
    setProperty("zoomSourceScale",density);
}
QRect CanvasView::visibleDocumentRegion()const{
    const QRect bounds({},document_->snapshot().size());
    if(!viewTransformed())return QRectF(documentPoint({}),documentPoint({double(width()),double(height())})).toAlignedRect().intersected(bounds);
    return visibleDocumentRectF().toAlignedRect().intersected(bounds);
}
void CanvasView::cancelFramePreviews(){for(auto &state:framePreviews_)if(state){++state->serial;if(state->job&&scheduler)scheduler->cancel(state->job);state.reset();}}
bool CanvasView::framePreviewReady(int index,QRect rectangle,double scale)const{const auto &state=framePreviews_[size_t(index)];return rectangle.isEmpty()||(state&&state->visual&&*state->visual==document_->visualRevision()&&state->viewRectangle==rectangle&&state->viewScale==scale&&!state->pixels.isNull());}
void CanvasView::requestFramePreview(int index,QRect rectangle,double scale){
    if(rectangle.isEmpty())return;auto &entry=framePreviews_[size_t(index)];if(!entry)entry=std::make_shared<FramePreview>();const auto state=entry;const auto visual=document_->visualRevision();if(state->job)return;if(framePreviewReady(index,rectangle,scale)||(state->requestedVisual&&*state->requestedVisual==visual&&state->requestedRectangle==rectangle&&state->requestedScale==scale))return;const auto serial=++state->serial;if(state->job&&scheduler)scheduler->cancel(state->job);state->job=0;state->requestedVisual=visual;state->requestedRectangle=rectangle;state->requestedScale=scale;state->error.clear();const auto snapshot=document_->snapshot();const bool brushCamera=index==0&&(tool==s("brush")||tool==s("eraser")||retouchTool())&&!sharpCameraPixels_.isNull()&&sharpCameraRectangle_.contains(rectangle)&&sharpCameraScale_+1e-6>=std::min(1.,scale*devicePixelRatioF());const auto sampleRectangle=brushCamera?sharpCameraRectangle_:index==0&&!dragging_?QRect({},snapshot.size()):rectangle;const double sampleScale=index==1?scale:brushCamera?sharpCameraScale_:std::min(scale*devicePixelRatioF(),std::sqrt(8.*1024*1024/(qint64(sampleRectangle.width())*sampleRectangle.height())));struct Output{QImage pixels;QColorSpace colorSpace;double ms=0;};auto output=std::make_shared<Output>();auto pool=std::make_shared<PagePool>();
    const auto work=[snapshot,rectangle=sampleRectangle,scale=sampleScale,pool,output,explicitRegion=index==1,warmBounds=!state->visual.has_value()](const std::function<bool()> &cancelled){QElapsedTimer elapsed;elapsed.start();const RenderCancellationScope cancellation(cancelled);checkRenderCancellation();if(warmBounds)for(const auto &layer:snapshot.layers){if(!layer.pixels.isNull())layer.pixels.contentBounds(qint64(layer.pixels.width())*layer.pixels.height()>8LL*1024*1024);}QImage image;if(explicitRegion&&hasLayerEffects(snapshot)){
        // Style previews sample the completed native composition, matching
        // export instead of changing alpha blending order while minifying.
        const int halo=int(std::min(16384.,std::ceil(1/scale)+3));const auto crop=rectangle.adjusted(-halo,-halo,halo,halo).intersected(QRect({},snapshot.size()));Snapshot display;display.properties=snapshot.properties;display.properties[s("colorMode")]=s("RGB");if(!crop.isEmpty()){auto properties=baseLayer(s("raster"),s("Preview"));properties[s("x")]=crop.x();properties[s("y")]=crop.y();display.layers.push_back({properties,renderTiled(snapshot,crop,pool,true,cancelled),{}});}image=renderViewport(display,rectangle,scale,cancelled);
    }else image=explicitRegion?renderViewport(snapshot,rectangle,scale,cancelled):compositor::render(snapshot,rectangle,scale,true,false,true);if(cancelled&&cancelled())throw std::runtime_error("Preview canceled");output->colorSpace=image.colorSpace();output->pixels=std::move(image);output->ms=elapsed.nsecsElapsed()/1e6;};
    if(!scheduler){try{work({});state->pixels=output->pixels;state->colorSpace=output->colorSpace;state->rectangle=sampleRectangle;state->scale=sampleScale;state->viewRectangle=rectangle;state->viewScale=scale;state->visual=visual;}catch(const std::exception &error){state->error=QString::fromUtf8(error.what());}return;}
    QPointer<CanvasView> owner(this);try{const QSize size(std::max(1,qRound(sampleRectangle.width()*sampleScale)),std::max(1,qRound(sampleRectangle.height()*sampleScale)));const qint64 outputBytes=qint64(size.width())*size.height()*8;auto reservation=renderReservation(snapshot,sampleRectangle.size(),size)+outputBytes;if(index==1&&hasLayerEffects(snapshot))reservation=std::max(reservation,renderReservation(snapshot)+outputBytes);state->job=scheduler->submit(document_->id(),QStringLiteral("更新图像预览"),reservation,[work](const Scheduler::Cancellation &cancel)->QVariant{work([cancel]{return cancel->load();});return true;},[owner,state,index,visual,serial,rectangle,scale,sampleRectangle,sampleScale,output,transaction=document_->transactionSerial()](const Scheduler::Result &result){if(!owner||owner->framePreviews_[size_t(index)]!=state||state->serial!=serial)return;state->job=0;if(owner->document_->visualRevision()!=visual&&!(owner->document_->inTransaction()&&owner->document_->transactionSerial()==transaction&&rectangle==owner->visibleDocumentRegion()&&scale==owner->zoom_)){state->requestedVisual.reset();owner->requestFramePreview(index,index==1?rectangle:owner->visibleDocumentRegion(),index==1?scale:owner->zoom_);return;}if(result.cancelled){state->requestedVisual.reset();owner->update();return;}if(!result.error.isEmpty())state->error=result.error;else{state->pixels=output->pixels;state->colorSpace=output->colorSpace;state->rectangle=sampleRectangle;state->scale=sampleScale;state->viewRectangle=rectangle;state->viewScale=scale;state->visual=visual;owner->setProperty("lastPreviewWorkMs",output->ms);owner->setProperty("previewCompleted",owner->property("previewCompleted").toInt()+1);}owner->setProperty("previewSerial",owner->property("previewSerial").toULongLong()+1);owner->update();},(tool==s("brush")||tool==s("eraser")||retouchTool())?Scheduler::Priority::Interactive:Scheduler::Priority::Normal);}catch(const std::exception &error){state->error=QString::fromUtf8(error.what());}
}
bool CanvasView::managedPreviewNeeded()const{
    const auto &snapshot=document_->snapshot();if(scheduler&&((tool==s("brush")||tool==s("eraser")||retouchTool())||qint64(snapshot.size().width())*snapshot.size().height()>2LL*1024*1024))return true;if(hasLayerEffects(snapshot))return true;for(const auto &layer:snapshot.layers){if(!layerIsRendered(snapshot,layer))continue;if(layer.type()==s("adjustment"))return true;const auto mask=layer.properties.value(s("mask")).toObject();if(!layer.mask.isNull()&&mask.value(s("enabled")).toBool(true)&&mask.value(s("feather")).toDouble()>0)return true;for(const auto &value:layer.properties.value(s("filters")).toArray()){const auto filter=value.toObject();if(filter.value(s("enabled")).toBool(true)&&filter.value(s("strength")).toDouble(1)>0)return true;}}return false;
}
void CanvasView::cancelEffects(){setProperty("sourcePresentationPending",false);++effectsSerial_;if(effectsJob_&&scheduler)scheduler->cancel(effectsJob_);effectsJob_=0;effectsRequested_.reset();effectsRequestedRegion_={};}
QRect CanvasView::requiredEffectsRegion(QRect rectangle,double scale)const{
    const QRect canvas({},document_->snapshot().size());if(rectangle.isNull())rectangle=visibleDocumentRegion();rectangle=rectangle.intersected(canvas);if(rectangle.isEmpty())return {};const int halo=int(std::min(16384.,std::ceil(1/std::max(.000001,scale>0?scale:zoom_))+3));return rectangle.adjusted(-halo,-halo,halo,halo).intersected(canvas);
}
bool CanvasView::effectsRegionReady(QRect rectangle,double scale)const{if(!managedPreviewNeeded())return true;const auto required=requiredEffectsRegion(rectangle,scale);return required.isEmpty()||(effectsVisual_&&*effectsVisual_==document_->visualRevision()&&effectsRegion_.contains(required));}
bool CanvasView::effectsReady()const{if(cameraTarget_||pendingMove_)return false;if(sharpCameraVisual_&&*sharpCameraVisual_==document_->visualRevision()&&!sharpCameraPixels_.isNull()&&(visibleDocumentRegion().isEmpty()||sharpCameraRectangle_.contains(visibleDocumentRegion()))&&sharpCameraScale_+1e-6>=std::min(1.,zoom_*devicePixelRatioF()))return true;if(effectsVisual_&&*effectsVisual_==document_->visualRevision()&&zoomPresentation_)return true;if(interacting()&&managedPreviewNeeded())return framePreviewReady(0,visibleDocumentRegion(),zoom_);if(managedPreviewNeeded()&&!hasLayerEffects(document_->snapshot()))return framePreviewReady(0,visibleDocumentRegion(),zoom_);return effectsRegionReady({})&&(!scheduler||!hasLayerEffects(document_->snapshot())||framePreviewReady(0,visibleDocumentRegion(),zoom_));}
void CanvasView::requestEffects(QRect rectangle,double scale){
    if(property("initializingPreview").toBool())return;
    // Prioritize the exact viewport before warming the full-resolution source.
    if(cameraJob_&&!property("firstFrameVisual").isValid()&&!property("startupVersion").toByteArray().isEmpty())return;
    const bool sourcePresentation=scheduler&&managedPreviewNeeded();
    // Brush edits keep the same native source and mip sampling as the resting
    // canvas. Switching to a viewport-sized render shifts untouched details.
    const bool brushPresentation=sourcePresentation&&(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool());
    if(sourcePresentation&&effectsVisual_&&*effectsVisual_==document_->visualRevision()&&zoomPresentation_)return;
    bool visibilityEdit=false;
    if(zoomPresentation_&&effectsSnapshot_&&!document_->inTransaction()&&!dragging_){
        const auto &old=effectsSnapshot_->layers;const auto &now=document_->snapshot().layers;
        if(old.size()==now.size())for(size_t i=0;i<old.size();++i){
            if(old[i].id()!=now[i].id()){visibilityEdit=false;break;}
            if(old[i].properties.value(s("visible"))!=now[i].properties.value(s("visible")))visibilityEdit=true;
        }
    }
    if(visibilityEdit)setProperty("visibilityEdit",qulonglong(document_->visualRevision()));
    const bool committedMove=property("committedMoveVisual").isValid()&&property("committedMoveVisual").toULongLong()==document_->visualRevision();
    if(scheduler&&!brushPresentation&&(document_->inTransaction()||dragging_||(zoomPresentation_&&!committedMove&&!visibilityEdit&&(interacting()||sourceSettleTimer_.isActive())))){cancelEffects();if(dragging_||document_->inTransaction()){if(!moveSceneValid()&&!moveSceneJob_)requestFramePreview(0,visibleDocumentRegion(),zoom_);}else for(auto &state:framePreviews_)if(state&&state->job){++state->serial;const auto job=state->job;state->job=0;state->requestedVisual.reset();scheduler->cancel(job);}return;}
    if(!managedPreviewNeeded()){cancelFramePreviews();cancelEffects();zoomPresentation_.reset();zoomTiles_.clear();sourceLayerSurfaces_.clear();effectsCache_={};effectsRegion_={};effectsVisual_.reset();effectsError_.clear();return;}
    if(!sourcePresentation&&!hasLayerEffects(document_->snapshot())){cancelEffects();effectsCache_={};effectsRegion_={};effectsVisual_.reset();effectsError_.clear();const auto visible=visibleDocumentRegion();requestFramePreview(0,visible,zoom_);if(framePreviews_[0])effectsError_=framePreviews_[0]->error;if(!rectangle.isNull()&&(rectangle!=visible||scale!=zoom_))requestFramePreview(1,rectangle,scale);return;}
    if(brushPresentation&&effectsJob_)return;
    auto required=requiredEffectsRegion(rectangle,scale);if(!rectangle.isNull())required=required.united(requiredEffectsRegion());if(required.isEmpty()){cancelEffects();return;}const auto visual=document_->visualRevision();if(!zoomPresentation_&&!sourcePresentation)requestFramePreview(0,visibleDocumentRegion(),zoom_);if((effectsRegionReady(rectangle,scale)&&effectsRegionReady({}))||(effectsRequested_&&*effectsRequested_==visual&&effectsRequestedRegion_.contains(required)))return;if(effectsJob_&&effectsRequested_&&*effectsRequested_==visual)required=required.united(effectsRequestedRegion_);
    const auto target=sourcePresentation?QRect({},document_->snapshot().size()):required.adjusted(-64,-64,64,64).intersected(QRect({},document_->snapshot().size()));cancelEffects();effectsError_.clear();effectsRequested_=visual;effectsRequestedRegion_=target;const auto snapshot=document_->snapshot();const auto serial=effectsSerial_;auto presentation=std::make_shared<std::shared_ptr<ZoomPresentation>>();auto pixels=std::make_shared<TiledImage>();auto pool=std::make_shared<PagePool>();auto sourceStats=std::make_shared<SourcePresentationStats>();auto previous=effectsSnapshot_;auto previousPixels=effectsCache_;const auto sourceKey=sourcePresentation?presentationIdentity(snapshot):QByteArray();TiledImage restored;for(const auto &entry:sourceHistory_)if(entry.key==sourceKey&&entry.snapshot.colorProfile==snapshot.colorProfile){restored=entry.pixels;break;}
    if(!scheduler){try{effectsCache_=renderTiled(snapshot,target,pool);effectsRegion_=target;effectsVisual_=visual;}catch(const std::exception &error){effectsError_=QString::fromUtf8(error.what());}return;}
    QPointer<CanvasView> owner(this);
    setProperty("sourcePresentationPending",sourcePresentation);setProperty("sourcePresentationError",QString());
    try{effectsJob_=scheduler->submit(document_->id(),QStringLiteral("更新图层效果"),renderReservation(snapshot)+(sourcePresentation?std::min(qint64(snapshot.size().width())*snapshot.size().height(),24LL*1024*1024)*6:0),[snapshot,target,pixels,pool,presentation,sourcePresentation,sourceStats,previous,previousPixels,restored,previousPresentation=zoomPresentation_,displayDensity=zoom_*devicePixelRatioF()](const Scheduler::Cancellation &cancel)->QVariant{QElapsedTimer workClock;workClock.start();*pixels=!restored.isNull()?restored:sourcePresentation?renderPresentationSource(snapshot,pool,[cancel]{return cancel->load();},sourceStats.get(),previous?&*previous:nullptr,previous?&previousPixels:nullptr,displayDensity):renderTiled(snapshot,target,pool,true,[cancel]{return cancel->load();});if(sourcePresentation)*presentation=ZoomPresentation::build(*pixels,[cancel]{return cancel->load();},sourceStats->incremental?previousPresentation:nullptr,sourceStats->damage);return workClock.nsecsElapsed()/1e6;},[owner,visual,serial,target,pixels,presentation,sourceStats,snapshot,sourceKey,sourcePresentation,restored,brushPresentation,transaction=document_->transactionSerial()](const Scheduler::Result &result){
        if(!owner||owner->effectsSerial_!=serial)return;owner->effectsJob_=0;owner->setProperty("sourcePresentationPending",false);owner->setProperty("sourcePresentationError",result.error);
        if(owner->document_->visualRevision()!=visual&&!(brushPresentation&&owner->document_->inTransaction()&&owner->document_->transactionSerial()==transaction)){owner->effectsRequested_.reset();owner->refreshPreview();return;}
        if(result.cancelled){owner->effectsRequested_.reset();return;}
        if(!result.error.isEmpty())owner->effectsError_=result.error;else{QElapsedTimer publishClock;publishClock.start();struct RetiredSource {std::vector<SourceHistory> history;TiledImage pixels;QHash<QString,QPair<TiledImage,QRect>> surfaces;std::shared_ptr<ZoomPresentation> presentation;std::shared_ptr<MoveScene> move;std::vector<QImage> images;};auto retired=std::make_shared<RetiredSource>();owner->setProperty("sourceTotalMs",result.value.toDouble());owner->setProperty("sourceHistoryHit",!restored.isNull());owner->setProperty("sourceIncremental",sourceStats->incremental);if(sourcePresentation){auto surfaces=sourceStats->layerSurfaces;qint64 held=0;for(const auto &entry:surfaces)held+=qint64(entry.first.width())*entry.first.height()*4;
            auto nextProperties=snapshot.properties;nextProperties.remove(s("activeId"));auto oldProperties=owner->effectsSnapshot_?owner->effectsSnapshot_->properties:QJsonObject();oldProperties.remove(s("activeId"));
            if(owner->effectsSnapshot_&&nextProperties==oldProperties&&snapshot.colorProfile==owner->effectsSnapshot_->colorProfile)for(auto it=owner->sourceLayerSurfaces_.cbegin();it!=owner->sourceLayerSurfaces_.cend();++it){if(surfaces.contains(it.key()))continue;const auto *before=owner->effectsSnapshot_->find(it.key()),*after=snapshot.find(it.key());const qint64 cost=qint64(it->first.width())*it->first.height()*4;if(before&&after&&before->properties==after->properties&&before->pixels.sameContent(after->pixels)&&before->mask.sameContent(after->mask)&&before->attachments==after->attachments&&held+cost<=64LL*1024*1024){surfaces.insert(it.key(),it.value());held+=cost;}}
            owner->effectsSnapshot_=snapshot;retired->surfaces=std::move(owner->sourceLayerSurfaces_);owner->sourceLayerSurfaces_=std::move(surfaces);for(auto it=owner->sourceHistory_.begin();it!=owner->sourceHistory_.end();)if(it->key==sourceKey){retired->history.push_back(std::move(*it));it=owner->sourceHistory_.erase(it);}else ++it;owner->sourceHistory_.push_back({sourceKey,snapshot,*pixels});qint64 bytes=0;for(const auto &entry:owner->sourceHistory_)bytes+=qint64(entry.pixels.width())*entry.pixels.height()*4;while(owner->sourceHistory_.size()>1&&(bytes>256LL*1024*1024||owner->sourceHistory_.size()>4)){const auto &entry=owner->sourceHistory_.front();bytes-=qint64(entry.pixels.width())*entry.pixels.height()*4;retired->history.push_back(std::move(owner->sourceHistory_.front()));owner->sourceHistory_.erase(owner->sourceHistory_.begin());}}owner->setProperty("sourceReused",sourceStats->reused);owner->setProperty("sourceWarmMs",sourceStats->warmMs);owner->setProperty("sourceComposeMs",sourceStats->composeMs);owner->setProperty("sourceRawLayersMs",sourceStats->rawLayersMs);owner->setProperty("sourceEffectsMs",sourceStats->effectsMs);owner->setProperty("sourceFinalTilesMs",sourceStats->finalTilesMs);retired->pixels=std::move(owner->effectsCache_);retired->presentation=std::move(owner->zoomPresentation_);owner->effectsCache_=*pixels;owner->effectsRegion_=target;owner->effectsVisual_=visual;owner->zoomPresentation_=*presentation;
            // Keep the final sharp move frame on this camera. A completed source
            // cache must not resample the visible frame after the pointer stops.
            if(!owner->moveScene_||!owner->moveScene_->finished||!owner->moveSceneValid()){retired->move=owner->moveScene_;owner->cancelMoveScene();}const bool retainSharp=!brushPresentation&&!owner->cameraTarget_&&owner->sharpCameraVisual_&&*owner->sharpCameraVisual_==visual&&!owner->sharpCameraPixels_.isNull()&&owner->sharpCameraRectangle_.contains(owner->visibleDocumentRegion())&&owner->sharpCameraScale_+1e-6>=std::min(1.,owner->zoom_*owner->devicePixelRatioF());owner->retainedSharpCamera_=retainSharp?std::optional<CameraTarget>(CameraTarget{owner->zoom_,owner->pan_}):std::nullopt;owner->cancelSharpCamera(true);for(const auto key:owner->zoomTiles_.keys())if(!sourceStats->incremental||QRect(int(quint32(key))-1,int(key>>32)-1,514,514).intersects(sourceStats->damage)){auto *image=owner->zoomTiles_.take(key);retired->images.push_back(std::move(*image));delete image;}if(!retainSharp){retired->images.push_back(std::move(owner->sharpCameraPixels_));owner->sharpCameraVisual_.reset();}owner->setProperty("zoomPresentationRevision",qulonglong(visual));owner->setProperty("zoomPresentationReady",true);
            // Last references may delete spilled pages. Retire old display state
            // on the worker, rather than stalling the next wheel event on file I/O.
            if(owner->scheduler&&(!retired->history.empty()||!retired->pixels.isNull()||!retired->surfaces.isEmpty()||retired->presentation||retired->move||std::any_of(retired->images.begin(),retired->images.end(),[](const QImage &image){return !image.isNull();})))try{owner->scheduler->submit(owner->document_->id(),QStringLiteral("释放旧显示缓存"),0,[retired](const Scheduler::Cancellation &)->QVariant{retired->history.clear();retired->pixels={};retired->surfaces.clear();retired->presentation.reset();retired->move.reset();retired->images.clear();return true;},[](const Scheduler::Result &){},Scheduler::Priority::Background);}catch(const std::exception &){}
            owner->setProperty("sourcePublishMs",publishClock.nsecsElapsed()/1e6);}
        owner->setProperty("previewSerial",owner->property("previewSerial").toULongLong()+1);
        if(brushPresentation&&owner->document_->inTransaction())owner->refreshPreview();else owner->update();
    },(brushPresentation||visibilityEdit)?Scheduler::Priority::Interactive:Scheduler::Priority::Normal);}catch(const std::exception &error){effectsError_=QString::fromUtf8(error.what());setProperty("sourcePresentationPending",false);setProperty("sourcePresentationError",effectsError_);}
}
QImage CanvasView::cachedEffectsPreview(QRect rectangle,double scale)const{
    Snapshot display;display.properties=document_->snapshot().properties;display.properties[s("colorMode")]=s("RGB");auto properties=baseLayer(s("raster"),s("Display"));properties[s("x")]=effectsRegion_.x();properties[s("y")]=effectsRegion_.y();display.layers={Layer{properties,effectsCache_,{}}};return compositor::render(display,rectangle,scale,false);
}
QImage CanvasView::contentPreview(QRect rectangle,double scale){
    if(!std::isfinite(scale)||scale<=0)throw std::runtime_error("Invalid preview scale");
    if(rectangle.isEmpty())return {};
    if(!managedPreviewNeeded())return compositor::render(document_->snapshot(),rectangle,scale);
    const bool useSourceCache=scale==1||hasLayerEffects(document_->snapshot());
    if(useSourceCache&&zoomPresentation_&&effectsVisual_&&*effectsVisual_==document_->visualRevision())return cachedEffectsPreview(rectangle,scale);
    if(useSourceCache&&effectsJob_&&effectsRequested_&&*effectsRequested_==document_->visualRevision()&&effectsRequestedRegion_.contains(rectangle))throw std::runtime_error("Image preview is being updated");
    // Explicit preview consumers may request an offscreen region or a density
    // different from the visible camera. Keep that work separate from repaint.
    requestFramePreview(1,rectangle,scale);const auto &state=framePreviews_[1];
    if(state&&!state->error.isEmpty())throw std::runtime_error(state->error.toStdString());
    if(!framePreviewReady(1,rectangle,scale))throw std::runtime_error("Image preview is being updated");
    return state->pixels;
}

void CanvasView::cancelSelection(){selectionCommitPending_=false;++selectionSerial_;if(selectionJob_&&scheduler)scheduler->cancel(selectionJob_);selectionJob_=0;selectionSeeds_.clear();}
void CanvasView::setSelection(Selection next){cancelSelection();cropRectangle={};document_->selectPixels(std::move(next));notify();}
void CanvasView::setCropMode(const QString &mode){
    cropMode=mode;
    straightenDragging_=false;
    perspectiveHandle_=-1;
    if(cropMode==s("perspective")){
        const QSize sz=document_->snapshot().size();
        const double mx=sz.width()*0.1,my=sz.height()*0.1;
        perspectiveQuad={QPointF(mx,my),QPointF(sz.width()-mx,my),QPointF(sz.width()-mx,sz.height()-my),QPointF(mx,sz.height()-my)};
        perspectiveActive=true;
    }else{
        perspectiveActive=false;
    }
    update();
}
void CanvasView::commitCropTool(){
    if(cropMode==s("perspective")&&perspectiveActive){
        if(perspectiveCropRequested)perspectiveCropRequested(perspectiveQuad);
        perspectiveActive=false;
        update();
        return;
    }
    if(cropRequested)cropRequested(cropRectangle.isEmpty()?selection.bounds():cropRectangle);
}
void CanvasView::clearMeasurement(){
    measureActive=false;measureDragging_=false;update();if(changed)changed();
}
bool CanvasView::addColorSampler(QPointF docPoint){
    const QSize sz=document_->snapshot().size();
    const QPointF clamped(std::clamp(docPoint.x(),0.,double(std::max(0,sz.width()-1))),std::clamp(docPoint.y(),0.,double(std::max(0,sz.height()-1))));
    const double hitDist=12./std::max(0.05,zoom_);
    for(int i=0;i<colorSamplers.size();++i){
        if(QLineF(colorSamplers[i],clamped).length()<=hitDist){colorSamplers[i]=clamped;update();if(changed)changed();return true;}
    }
    if(colorSamplers.size()>=4)return false;
    colorSamplers.append(clamped);
    update();
    if(changed)changed();
    return true;
}
void CanvasView::clearColorSamplers(){
    if(colorSamplers.isEmpty())return;
    colorSamplers.clear();update();if(changed)changed();
}
void CanvasView::finishColorSelection(){
    if(!scheduler)throw std::runtime_error("Selection scheduler is unavailable");
    const auto snapshot=document_->snapshot();const auto revision=document_->revision();const auto serial=++selectionSerial_;const auto mode=selectionGestureMode_;auto seeds=std::move(selectionSeeds_);const bool all=selectionAllLayers,quick=tool==s("quickSelect"),contiguous=quick||selectionContiguous;const int tolerance=selectionTolerance,selectionWidth=selectionDiameter;
    const double scale=quick?std::min(1.,1024./std::max(snapshot.size().width(),snapshot.size().height())):1.;const QSize sampled(std::max(1,qRound(snapshot.size().width()*scale)),std::max(1,qRound(snapshot.size().height()*scale)));qint64 largest=0;for(const auto &layer:snapshot.layers)if(all||layer.id()==snapshot.activeId()){const auto transform=layerTransform(layer.properties);const bool tiled=transform.m12()==0&&transform.m21()==0&&std::min(std::abs(transform.m11()),std::abs(transform.m22()))*scale>=2./1022&&layer.properties.value(s("filters")).toArray().isEmpty();if(!tiled)largest=std::max(largest,qint64(layer.pixels.width())*layer.pixels.height());if(!layer.mask.isNull()&&layer.properties.value(s("mask")).toObject().value(s("enabled")).toBool(true))largest=std::max(largest,qint64(layer.mask.width())*layer.mask.height());}
    const qint64 reservation=largest*8+qint64(sampled.width())*sampled.height()*12+8LL*1024*1024;QPointer<CanvasView> owner(this);
    selectionJob_=scheduler->submit(document_->id(),QStringLiteral("颜色选择"),reservation,[snapshot,seeds=std::move(seeds),sampled,scale,all,quick,contiguous,tolerance,selectionWidth](const Scheduler::Cancellation &cancel){
        auto input=snapshot;if(!all){const auto *active=input.find(input.activeId());if(!active)throw std::runtime_error("Selection layer is unavailable");auto layer=*active;layer.properties[s("parentId")]=QJsonValue();layer.properties[s("opacity")]=1;layer.properties[s("visible")]=true;layer.properties[s("blend")]=s("source-over");layer.properties[s("clipping")]=false;input.layers={std::move(layer)};}
        if(cancel->load())return QVariant();const auto pixels=compositor::render(input,QRect({},input.size()),scale,all);std::vector<QPointF> points;for(const auto &seed:seeds){points.push_back(seed*scale);if(quick)for(const auto &delta:{QPointF(1,0),QPointF(-1,0),QPointF(0,1),QPointF(0,-1)})points.push_back((seed+delta*(selectionWidth/2.))*scale);}
        const auto alpha=colorSelection(pixels,points,tolerance,contiguous,[cancel]{return cancel->load();});auto pool=std::make_shared<PagePool>();auto mask=scaleSelectionAlpha(alpha,sampled,input.size(),pool,[cancel]{return cancel->load();});
        return QVariant::fromValue(Selection::fromAlpha(std::move(mask)));
    },[owner,revision,serial,mode](const Scheduler::Result &result){if(!owner||owner->selectionSerial_!=serial)return;owner->selectionJob_=0;if(result.cancelled||owner->document_->revision()!=revision)return;if(!result.error.isEmpty()){if(owner->error)owner->error(result.error);return;}if(result.value.isValid()){const auto next=result.value.value<Selection>();auto pool=std::make_shared<PagePool>();owner->setSelection(owner->selection.combined(next,mode,owner->document_->snapshot().size(),pool));}});
}
QString CanvasView::renderBackend()const{return surface_?surface_->backend:s("cpu");}
void CanvasView::update(){
    // The opaque presentation child covers this widget completely. Invalidating
    // only its parent can be discarded by Qt without delivering a paint event.
    if(surface_)surface_->update();else QWidget::update();
}
void CanvasView::resizeEvent(QResizeEvent *event){QWidget::resizeEvent(event);if(surface_){surfaceResizeTimer_.start();surface_->setGeometry(rect());}if(textSurface_)textSurface_->setGeometry(rect());syncTextEditor();}
void CanvasView::refreshPreview(){requestEffects();update();}
void CanvasView::notify() {syncTextEditor(); refreshPreview(); if (!dragging_&&changed) changed(); }
void CanvasView::setToolColors(QColor foreground,QColor background,bool remember){
    if(!foreground.isValid()||!background.isValid())return;if(!maskTarget){if(!committedToolColors_)committedToolColors_=qMakePair(color,backgroundColor);if(remember){const bool foregroundChanged=foreground!=committedToolColors_->first,backgroundChanged=background!=committedToolColors_->second;if(foregroundChanged)++foregroundRevision_;committedToolColors_=qMakePair(foreground,background);if(colorChosen&&(foregroundChanged||backgroundChanged))colorChosen(foregroundChanged?foreground:background);}}color=foreground;backgroundColor=background;if(remember&&!maskTarget&&toolColorsCommitted)toolColorsCommitted(color,backgroundColor);notify();
}
void CanvasView::restoreToolColors(QColor foreground,QColor background){committedToolColors_=qMakePair(foreground,background);if(maskTarget)imageToolColors_=committedToolColors_;else{if(color!=foreground)++foregroundRevision_;color=foreground;backgroundColor=background;}update();}
QPair<QColor,QColor> CanvasView::persistentToolColors()const{return imageToolColors_.value_or(qMakePair(color,backgroundColor));}
bool CanvasView::setMaskTarget(bool enabled,bool notifyChange){
    const auto *layer=document_->snapshot().find(document_->snapshot().activeId());enabled=enabled&&layer&&!layer->mask.isNull();if(enabled==maskTarget)return maskTarget;
    if(enabled){imageToolColors_=qMakePair(color,backgroundColor);color=Qt::black;backgroundColor=Qt::white;maskOwner_=layer->id();}
    else{if(imageToolColors_){color=imageToolColors_->first;backgroundColor=imageToolColors_->second;}imageToolColors_.reset();maskOwner_.clear();}
    maskTarget=enabled;if(notifyChange)notify();return maskTarget;
}
void CanvasView::syncMaskTarget(){const auto *layer=document_->snapshot().find(document_->snapshot().activeId());if(maskTarget&&(!layer||layer->mask.isNull()||(!maskOwner_.isEmpty()&&maskOwner_!=layer->id())))setMaskTarget(false,false);}
void CanvasView::fit() {
    const auto size=document_->snapshot().size();const double zoom=std::max(.01,std::min((width()-80.)/size.width(),(height()-80.)/size.height()));const QPointF pan((width()-size.width()*zoom)/2,(height()-size.height()*zoom)/2);
    if(scheduler&&managedPreviewNeeded()&&(!zoomPresentation_||!effectsVisual_||*effectsVisual_!=document_->visualRevision())&&!property("initializingPreview").toBool()){requestSharpCamera(zoom,pan);update();return;}
    cancelSharpCamera();zoom_=zoom;pan_=pan;syncTextEditor();refreshPreview();if(viewportChanged)viewportChanged();
}
void CanvasView::actualSize() { const double dpr=std::max(1.,devicePixelRatioF());const QPointF pan(std::round(pan_.x()*dpr)/dpr,std::round(pan_.y()*dpr)/dpr);if(scheduler&&managedPreviewNeeded()&&(!zoomPresentation_||!effectsVisual_||*effectsVisual_!=document_->visualRevision())&&!property("initializingPreview").toBool()){requestSharpCamera(1,pan);update();return;}cancelSharpCamera();zoom_=1;pan_=pan;syncTextEditor();refreshPreview();if(viewportChanged)viewportChanged(); }
QTransform CanvasView::viewTransform()const{
    if(!viewTransformed())return {};
    QTransform t;
    const double cx=width()/2.,cy=height()/2.;
    t.translate(cx,cy);
    if(std::abs(viewRotation_)>1e-6)t.rotate(viewRotation_);
    if(viewFlipped_)t.scale(-1.,1.);
    t.translate(-cx,-cy);
    return t;
}
void CanvasView::setViewRotation(double degrees){
    if(!std::isfinite(degrees))return;
    degrees=std::fmod(degrees,360.);
    if(degrees>180.)degrees-=360.;
    if(degrees<=-180.)degrees+=360.;
    if(std::abs(degrees)<1e-4)degrees=0.;
    if(std::abs(degrees-viewRotation_)<1e-6)return;
    cancelMoveScene();cancelSharpCamera();
    viewRotation_=degrees;
    syncTextEditor();refreshPreview();update();
    if(viewportChanged)viewportChanged();
}
void CanvasView::setViewFlipped(bool flipped){
    if(viewFlipped_==flipped)return;
    cancelMoveScene();cancelSharpCamera();
    viewFlipped_=flipped;
    syncTextEditor();refreshPreview();update();
    if(viewportChanged)viewportChanged();
}
void CanvasView::resetViewOrientation(){
    if(!viewTransformed())return;
    cancelMoveScene();cancelSharpCamera();
    viewRotation_=0;viewFlipped_=false;
    syncTextEditor();refreshPreview();update();
    if(viewportChanged)viewportChanged();
}
QPointF CanvasView::documentPoint(QPointF screen) const {
    if(viewTransformed())screen=viewTransform().inverted().map(screen);
    return (screen-pan_)/zoom_;
}
QRectF CanvasView::visibleDocumentRectF()const{
    double minX=0,maxX=0,minY=0,maxY=0;bool first=true;
    for(const QPointF &corner:QPolygonF(QRectF(rect()))){
        const QPointF doc=documentPoint(corner);
        if(first){minX=maxX=doc.x();minY=maxY=doc.y();first=false;}
        else{minX=std::min(minX,doc.x());maxX=std::max(maxX,doc.x());minY=std::min(minY,doc.y());maxY=std::max(maxY,doc.y());}
    }
    return QRectF(QPointF(minX,minY),QPointF(maxX,maxY));
}
void CanvasView::centerDocumentPoint(QPointF docPoint){
    cancelSharpCamera();cancelMoveScene();
    const QPointF center(width()/2.,height()/2.);
    pan_=center-docPoint*zoom_;
    syncTextEditor();refreshPreview();update();
    if(viewportChanged)viewportChanged();
}
void CanvasView::paintEvent(QPaintEvent *) {
    syncTextEditor();
    if(surface_&&surface_->isVisible()){surface_->update();return;}
    QPainter painter(this);
    paintCanvas(painter);
}
void CanvasView::paintCanvas(QPainter &painter,bool content,bool overlays) {
    requestEffects();
    painter.fillRect(rect(),workspaceBackground);
    const auto size = document_->snapshot().size(); const QRectF canvas(pan_,QSizeF(size)*zoom_);
    painter.save();
    if(viewTransformed()){painter.setRenderHint(QPainter::SmoothPixmapTransform,true);painter.setTransform(viewTransform(),true);}
    std::vector<QRectF> papers;bool boards=false;for(const auto &layer:document_->snapshot().layers)if(isArtboard(layer)){boards=true;if(layer.properties.value(s("visible")).toBool(true)){const auto p=layer.properties;papers.push_back(QRectF(pan_+QPointF(p.value(s("x")).toDouble(),p.value(s("y")).toDouble())*zoom_,layerSize(layer)*zoom_));}}if(!boards)papers.push_back(canvas);
    for(const auto &paper:papers){painter.save();painter.setClipRect(paper);QPixmap checker(checkerSize*2,checkerSize*2);checker.fill(Qt::white);{QPainter tile(&checker);tile.fillRect(checkerSize,0,checkerSize,checkerSize,QColor(s("#e8e8e8")));tile.fillRect(0,checkerSize,checkerSize,checkerSize,QColor(s("#e8e8e8")));}painter.fillRect(paper,QBrush(checker));painter.restore();}painter.setClipRect(canvas);
    auto visible = visibleDocumentRegion();
    bool rendered=false;
    if (!visible.isEmpty()&&content) try { if(paintMoveScene(painter)){}
    // Preserve the settled camera pixels when the full source arrives. A new
    // camera uses the full source immediately, without a stop-time resampling jump.
    else if(retainedSharpCamera_&&!(tool==s("brush")||tool==s("eraser")||retouchTool())&&retainedSharpCamera_->zoom==zoom_&&retainedSharpCamera_->pan==pan_&&sharpCameraVisual_&&*sharpCameraVisual_==document_->visualRevision()&&sharpCameraRectangle_.contains(visible)&&sharpCameraScale_+1e-6>=std::min(1.,zoom_*painter.device()->devicePixelRatioF())){paintSharpCamera(painter);}
    else if(zoomPresentation_&&effectsVisual_&&*effectsVisual_==document_->visualRevision()){paintZoomPresentation(painter);}
    else if(zoomPresentation_&&(tool==s("brush")||tool==s("eraser")||retouchTool())){paintZoomPresentation(painter);}
    else if((zoomPresentation_||managedPreviewNeeded())&&!dragging_&&!document_->inTransaction()){paintSharpCamera(painter);}
    else if((interacting()||!effectsReady())&&framePreviews_[0]&&!framePreviews_[0]->pixels.isNull()){
        if(tool==s("brush")||tool==s("eraser")||retouchTool())painter.setRenderHint(QPainter::SmoothPixmapTransform);const auto &frame=*framePreviews_[0];if((!sharpCameraVisual_||frame.visual.value_or(0)>=*sharpCameraVisual_)&&frame.rectangle.contains(visible)&&frame.scale+.000001>=std::min(1.,zoom_*painter.device()->devicePixelRatioF())){setProperty("displayedContentVisual",qulonglong(frame.visual.value_or(0)));painter.drawImage(QRectF(pan_+QPointF(frame.rectangle.topLeft())*zoom_,QSizeF(frame.rectangle.size())*zoom_),frame.pixels);}else if(!sharpCameraPixels_.isNull()){painter.setRenderHint(QPainter::SmoothPixmapTransform);setProperty("displayedContentVisual",qulonglong(sharpCameraVisual_.value_or(0)));painter.drawImage(QRectF(pan_+QPointF(sharpCameraRectangle_.topLeft())*zoom_,QSizeF(sharpCameraRectangle_.size())*zoom_),sharpCameraPixels_);}else if(zoomPresentation_)paintZoomPresentation(painter);
    }else if(!sharpCameraPixels_.isNull()){painter.setRenderHint(QPainter::SmoothPixmapTransform);setProperty("displayedContentVisual",qulonglong(sharpCameraVisual_.value_or(0)));painter.drawImage(QRectF(pan_+QPointF(sharpCameraRectangle_.topLeft())*zoom_,QSizeF(sharpCameraRectangle_.size())*zoom_),sharpCameraPixels_);}
    else if(zoomPresentation_)paintZoomPresentation(painter);
    else if(!effectsReady()&&!effectsCache_.isNull())painter.drawImage(pan_+QPointF(visible.topLeft())*zoom_,cachedEffectsPreview(visible,zoom_));
    else if(effectsReady())painter.drawImage(pan_ + QPointF(visible.topLeft())*zoom_,contentPreview(visible,zoom_));rendered=true; }
    catch (const std::exception &e) { setProperty("sourcePresentationError",QString::fromUtf8(e.what()));painter.setPen(Qt::red); painter.drawText(rect(),Qt::AlignCenter,QString::fromUtf8(e.what())); }
    painter.restore();if(rendered&&effectsReady()&&!property("initializingPreview").toBool()){const auto visual=document_->visualRevision();if(!property("firstFrameVisual").isValid()||property("firstFrameVisual").toULongLong()!=visual){setProperty("firstFrameVisual",qulonglong(visual));QTimer::singleShot(0,this,[this]{if(viewportChanged)viewportChanged();});}}if(overlays)paintOverlays(painter);
}
void CanvasView::paintSelectionOverlay(QPainter &painter){
    if(!quickMask&&selection.isEmpty())return;
    const auto area=visibleDocumentRegion().adjusted(-1,-1,1,1).intersected(QRect({},document_->snapshot().size()));if(area.isEmpty())return;
    const double scale=std::min(zoom_,2048./std::max(area.width(),area.height()));
    if(!selectionOverlay_||selectionOverlay_->identity!=selection.identity()||selectionOverlay_->area!=area||selectionOverlay_->scale!=scale||selectionOverlay_->quick!=quickMask||selectionOverlay_->aiTint!=aiRegionOverlay){
        if(selectionOverlay_&&selectionOverlay_->job&&scheduler)scheduler->cancel(selectionOverlay_->job);
        auto next=std::make_shared<SelectionOverlay>();next->identity=selection.identity();next->area=area;next->scale=scale;next->quick=quickMask;next->aiTint=aiRegionOverlay;selectionOverlay_=next;
        const auto work=[next,selected=selection](const std::function<bool()> &cancelled){const RenderCancellationScope scope(cancelled);
            if(!next->quick){
                next->outline=selected.outline(next->area);
                if(!next->aiTint)return;
                const auto area=next->area;const auto scale=next->scale;
                QImage image(QSize(std::max(1,qCeil(area.width()*scale)),std::max(1,qCeil(area.height()*scale))),QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                QPainter mask(&image);mask.setRenderHint(QPainter::Antialiasing);mask.setRenderHint(QPainter::SmoothPixmapTransform);
                mask.scale(scale,scale);mask.translate(-area.x(),-area.y());
                if(!selected.sampled())mask.fillPath(selected.path(area),QColor(235,55,75,130));
                else{
                    for(int y=area.top();y<=area.bottom();y+=512)for(int x=area.left();x<=area.right();x+=512){checkRenderCancellation();const auto tile=QRect(x,y,512,512).intersected(area);mask.drawImage(tile.topLeft(),selected.region(tile));}
                    mask.resetTransform();mask.setCompositionMode(QPainter::CompositionMode_SourceIn);mask.fillRect(image.rect(),QColor(235,55,75,130));
                }
                mask.end();next->image=std::move(image);
                return;
            }
            const auto area=next->area;const auto scale=next->scale;
            QImage image(QSize(std::max(1,qCeil(area.width()*scale)),std::max(1,qCeil(area.height()*scale))),QImage::Format_ARGB32_Premultiplied);image.fill(QColor(255,40,40,128));
            QPainter mask(&image);mask.setRenderHint(QPainter::Antialiasing);mask.setRenderHint(QPainter::SmoothPixmapTransform);mask.scale(scale,scale);mask.translate(-area.x(),-area.y());mask.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            if(!selected.sampled())mask.fillPath(selected.path(area),Qt::white);else for(int y=area.top();y<=area.bottom();y+=512)for(int x=area.left();x<=area.right();x+=512){checkRenderCancellation();const auto tile=QRect(x,y,512,512).intersected(area);mask.drawImage(tile.topLeft(),selected.region(tile));}
            mask.end();next->image=std::move(image);
        };
        try{
            if(scheduler&&selection.sampled()){QPointer<CanvasView> owner(this);next->job=scheduler->submit(document_->id(),QStringLiteral("选区显示"),32LL*1024*1024,[work](const Scheduler::Cancellation &cancel)->QVariant{work([cancel]{return cancel->load();});return true;},[owner,next](const Scheduler::Result &result){next->job=0;if(owner&&owner->selectionOverlay_==next&&!result.cancelled&&result.error.isEmpty())owner->update();},Scheduler::Priority::Interactive);}
            else work({});
        }catch(const std::exception &){selectionOverlay_.reset();return;}
    }
    const auto &ready=*selectionOverlay_;if(ready.job)return;
    if(quickMask)painter.drawImage(QRectF(ready.area),ready.image);
    else{
        if(ready.aiTint&&!ready.image.isNull())painter.drawImage(QRectF(ready.area),ready.image);
        painter.setPen(QPen(Qt::white,1/zoom_,Qt::DashLine));painter.setBrush(Qt::NoBrush);painter.drawPath(ready.outline);
    }
}
void CanvasView::paintOverlays(QPainter &painter){
    painter.save();
    if(viewTransformed())painter.setTransform(viewTransform(),true);
    const QRectF canvas(pan_,QSizeF(document_->snapshot().size())*zoom_);const auto border=canvas.toAlignedRect();const QColor edge(s("#111217"));
    painter.fillRect(QRect(border.left(),border.top(),border.width()+1,1),edge);painter.fillRect(QRect(border.left(),border.top()+border.height(),border.width()+1,1),edge);painter.fillRect(QRect(border.left(),border.top(),1,border.height()+1),edge);painter.fillRect(QRect(border.left()+border.width(),border.top(),1,border.height()+1),edge);
    if(gridVisible){
        const auto docSize=document_->snapshot().size();
        const int major=std::clamp(gridSpacing,4,512);
        const int subDiv=std::clamp(gridSubdivisions,1,8);
        const double majorScreen=major*zoom_;
        const double subStep=double(major)/double(subDiv);
        const double subScreen=subStep*zoom_;
        const QRect vis=visibleDocumentRegion().intersected(QRect({},docSize));
        if(!vis.isEmpty()&&majorScreen>=4.){
            painter.save();
            painter.setClipRect(canvas);
            if(subDiv>1&&subScreen>=6.){
                painter.setPen(QPen(QColor(120,160,210,55),1));
                const int sx0=std::max(0,int(std::floor(vis.left()/subStep)));
                const int sx1=int(std::ceil(vis.right()/subStep));
                for(int i=sx0;i<=sx1;++i){
                    if(i%subDiv==0)continue;
                    const double x=pan_.x()+i*subStep*zoom_;
                    painter.drawLine(QPointF(x,canvas.top()),QPointF(x,canvas.bottom()));
                }
                const int sy0=std::max(0,int(std::floor(vis.top()/subStep)));
                const int sy1=int(std::ceil(vis.bottom()/subStep));
                for(int i=sy0;i<=sy1;++i){
                    if(i%subDiv==0)continue;
                    const double y=pan_.y()+i*subStep*zoom_;
                    painter.drawLine(QPointF(canvas.left(),y),QPointF(canvas.right(),y));
                }
            }
            painter.setPen(QPen(QColor(110,165,230,115),1));
            const int mx0=std::max(0,vis.left()/major);
            const int mx1=(vis.right()+major-1)/major;
            for(int i=mx0;i<=mx1;++i){
                const double x=pan_.x()+i*major*zoom_;
                painter.drawLine(QPointF(x,canvas.top()),QPointF(x,canvas.bottom()));
            }
            const int my0=std::max(0,vis.top()/major);
            const int my1=(vis.bottom()+major-1)/major;
            for(int i=my0;i<=my1;++i){
                const double y=pan_.y()+i*major*zoom_;
                painter.drawLine(QPointF(canvas.left(),y),QPointF(canvas.right(),y));
            }
            painter.restore();
        }
    }
    painter.save(); painter.translate(pan_); painter.scale(zoom_,zoom_);
    if(textCreating_){painter.setPen(QPen(QColor(s("#73a5ff")),1/zoom_,Qt::DashLine));painter.setBrush(Qt::NoBrush);painter.drawRect(QRectF(start_,last_).normalized());}
    if(!cropRectangle.isEmpty()){painter.setPen(QPen(QColor(s("#73a5ff")),1/zoom_,Qt::DashLine));painter.setBrush(Qt::NoBrush);painter.drawRect(cropRectangle);}
    if(tool==s("crop")&&cropMode==s("straighten")&&straightenDragging_){
        painter.setPen(QPen(QColor(0,0,0,180),3./zoom_));painter.drawLine(straightenStart_,straightenEnd_);
        painter.setPen(QPen(QColor(s("#4de8ff")),1.5/zoom_,Qt::DashLine));painter.drawLine(straightenStart_,straightenEnd_);
        painter.setBrush(QColor(s("#4de8ff")));painter.setPen(QPen(Qt::black,1./zoom_));
        const double r=4./zoom_;
        painter.drawEllipse(straightenStart_,r,r);painter.drawEllipse(straightenEnd_,r,r);
        const double deg=computeStraightenAngle(straightenStart_,straightenEnd_);
        painter.save();
        const QPointF mid=(straightenStart_+straightenEnd_)*0.5;
        painter.translate(mid);painter.scale(1./zoom_,1./zoom_);
        const QString badge=QStringLiteral("拉直 %1°").arg(deg,0,'f',1);
        const QRectF bg(8,-22,86,20);
        painter.fillRect(bg,QColor(20,24,30,210));
        painter.setPen(QColor(s("#4de8ff")));
        painter.drawText(bg,Qt::AlignCenter,badge);
        painter.restore();
    }
    if(tool==s("crop")&&cropMode==s("perspective")&&perspectiveActive){
        const QPolygonF poly{perspectiveQuad[0],perspectiveQuad[1],perspectiveQuad[2],perspectiveQuad[3]};
        painter.setPen(QPen(QColor(0,0,0,170),2.5/zoom_));painter.setBrush(Qt::NoBrush);painter.drawPolygon(poly);
        painter.setPen(QPen(QColor(s("#73a5ff")),1.4/zoom_));painter.drawPolygon(poly);
        // 3x3 internal perspective grid
        painter.setPen(QPen(QColor(255,255,255,150),1./zoom_,Qt::DashLine));
        for(int k=1;k<=2;++k){
            const double t=k/3.;
            const QPointF top=perspectiveQuad[0]*(1.-t)+perspectiveQuad[1]*t;
            const QPointF bot=perspectiveQuad[3]*(1.-t)+perspectiveQuad[2]*t;
            const QPointF left=perspectiveQuad[0]*(1.-t)+perspectiveQuad[3]*t;
            const QPointF right=perspectiveQuad[1]*(1.-t)+perspectiveQuad[2]*t;
            painter.drawLine(top,bot);painter.drawLine(left,right);
        }
        const double hr=5.5/zoom_;
        painter.setBrush(QColor(s("#73a5ff")));painter.setPen(QPen(Qt::white,1.2/zoom_));
        for(const auto &pt:perspectiveQuad)painter.drawRect(QRectF(pt.x()-hr,pt.y()-hr,hr*2.,hr*2.));
    }
    if(measureActive){
        painter.setPen(QPen(QColor(0,0,0,180),3./zoom_));painter.drawLine(measureStart,measureEnd);
        painter.setPen(QPen(QColor(s("#ffd644")),1.5/zoom_));painter.drawLine(measureStart,measureEnd);
        const double cr=5./zoom_;
        for(const QPointF &pt:{measureStart,measureEnd}){
            painter.setPen(QPen(Qt::black,2.5/zoom_));
            painter.drawLine(QPointF(pt.x()-cr,pt.y()),QPointF(pt.x()+cr,pt.y()));
            painter.drawLine(QPointF(pt.x(),pt.y()-cr),QPointF(pt.x(),pt.y()+cr));
            painter.setPen(QPen(QColor(s("#ffd644")),1.3/zoom_));
            painter.drawLine(QPointF(pt.x()-cr,pt.y()),QPointF(pt.x()+cr,pt.y()));
            painter.drawLine(QPointF(pt.x(),pt.y()-cr),QPointF(pt.x(),pt.y()+cr));
        }
        const double dx=measureEnd.x()-measureStart.x(),dy=measureEnd.y()-measureStart.y();
        const double dist=std::hypot(dx,dy);
        const double ang=std::atan2(dy,dx)*180./3.14159265358979323846;
        painter.save();
        painter.translate((measureStart+measureEnd)*0.5);painter.scale(1./zoom_,1./zoom_);
        const QString badge=QStringLiteral("D:%1px  ΔX:%2  ΔY:%3  %4°").arg(dist,0,'f',1).arg(dx,0,'f',1).arg(dy,0,'f',1).arg(ang,0,'f',1);
        const QRectF bg(8,-22,220,20);
        painter.fillRect(bg,QColor(20,24,30,215));
        painter.setPen(QColor(s("#ffd644")));
        painter.drawText(bg,Qt::AlignCenter,badge);
        painter.restore();
    }
    if(!colorSamplers.isEmpty()){
        const double cr=6./zoom_;
        for(int i=0;i<colorSamplers.size();++i){
            const QPointF pt=colorSamplers[i];
            painter.setPen(QPen(Qt::black,2.4/zoom_));painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(pt,cr*0.65,cr*0.65);
            painter.drawLine(QPointF(pt.x()-cr,pt.y()),QPointF(pt.x()+cr,pt.y()));
            painter.drawLine(QPointF(pt.x(),pt.y()-cr),QPointF(pt.x(),pt.y()+cr));
            painter.setPen(QPen(QColor(s("#4de8ff")),1.2/zoom_));
            painter.drawEllipse(pt,cr*0.65,cr*0.65);
            painter.drawLine(QPointF(pt.x()-cr,pt.y()),QPointF(pt.x()+cr,pt.y()));
            painter.drawLine(QPointF(pt.x(),pt.y()-cr),QPointF(pt.x(),pt.y()+cr));
            painter.save();
            painter.translate(pt);painter.scale(1./zoom_,1./zoom_);
            const QRectF tag(7,-15,22,15);
            painter.fillRect(tag,QColor(20,24,30,215));
            painter.setPen(QColor(s("#4de8ff")));
            painter.drawText(tag,Qt::AlignCenter,QStringLiteral("#%1").arg(i+1));
            painter.restore();
        }
    }
    paintSelectionOverlay(painter);
    if(dragging_&&tool==s("quickSelect")&&!selectionSeeds_.empty()){QPainterPath path;path.moveTo(selectionSeeds_.front());for(const auto &point:selectionSeeds_)path.lineTo(point);painter.setPen(QPen(QColor(70,140,255,90),selectionDiameter,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter.drawPath(path);}
    painter.restore();
    if(retouchTool()&&retouchSource_){const auto source=pan_+(retouchOffset_&&brushHoverVisible_&&(retouchAligned||dragging_)?documentPoint(brushHover_)+*retouchOffset_:*retouchSource_)*zoom_;painter.save();for(const auto &pen:std::vector<QPen>{QPen(Qt::black,3),QPen(Qt::white,1)}){painter.setPen(pen);painter.drawLine(source-QPointF(7,0),source+QPointF(7,0));painter.drawLine(source-QPointF(0,7),source+QPointF(0,7));}painter.restore();}
    paintDeformation(painter);paintTransform(painter);paintShapeControls(painter);paintCurves(painter);paintGradient(painter);paintArtboards(painter);paintSmartGuides(painter);
    if((tool==s("brush")||tool==s("eraser"))&&symmetryMode!=s("off")){
        const auto docSize=document_->snapshot().size();
        const QPointF cDoc=activeSymmetryCenter();
        const QPointF cScr=pan_+cDoc*zoom_;
        const double diag=std::hypot(double(docSize.width()),double(docSize.height()))*zoom_;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing,true);
        painter.setPen(QPen(QColor(56,217,245,210),1.5,Qt::DashLine));
        if(symmetryMode==s("vertical")||symmetryMode==s("dual"))
            painter.drawLine(QPointF(cScr.x(),canvas.top()),QPointF(cScr.x(),canvas.bottom()));
        if(symmetryMode==s("horizontal")||symmetryMode==s("dual"))
            painter.drawLine(QPointF(canvas.left(),cScr.y()),QPointF(canvas.right(),cScr.y()));
        if(symmetryMode==s("radial")){
            const int n=std::clamp(symmetrySegments,3,12);
            for(int k=0;k<n;++k){
                const double rad=k*2.*3.14159265358979323846/double(n);
                painter.drawLine(cScr,cScr+QPointF(std::cos(rad)*diag,std::sin(rad)*diag));
            }
        }
        painter.setPen(QPen(QColor(20,24,30,220),2.));
        painter.setBrush(QColor(56,217,245,230));
        painter.drawEllipse(cScr,5.,5.);
        painter.restore();
    }
    painter.restore();
    if(retouchTool()&&!retouchPreview_.isNull()&&brushHoverVisible_&&!dragging_){painter.save();const double size=diameter*zoom_;const QRectF target(brushHover_-QPointF(size/2,size/2),QSizeF(size,size));QPainterPath clip;clip.addEllipse(target);painter.setClipPath(clip);painter.setOpacity(.45);painter.drawImage(target,retouchPreview_);painter.restore();}
    if(brushHoverVisible_&&(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool()||tool==s("selectionBrush"))&&!panning_&&!spacePanning_&&!viewRotating_&&!colorSampleDragging()){
        painter.save();painter.setRenderHint(QPainter::Antialiasing);painter.setBrush(Qt::NoBrush);const bool selBrush=tool==s("selectionBrush");const double radius=std::max(2.,(selBrush?double(selectionDiameter):diameter)*zoom_/2);const double roundness=selBrush?1.:brushProfile.roundness;painter.translate(brushHover_);painter.rotate((selBrush?0.:brushProfile.angle)+viewRotation_);for(const auto &pen:std::vector<QPen>{QPen(selBrush&&aiRegionOverlay?QColor(235,55,75,220):QColor(0,0,0,190),2.5),QPen(QColor(255,255,255,220),1)}){painter.setPen(pen);painter.drawEllipse(QRectF(-radius,-radius*roundness,2*radius,2*radius*roundness));if(radius<5){painter.drawLine(QPointF(-5,0),QPointF(5,0));painter.drawLine(QPointF(0,-5),QPointF(0,5));}}painter.restore();
    }
    if(!property("sourcePresentationError").toString().isEmpty()&&!property("firstFrameVisual").isValid()){painter.setPen(QColor(s("#eeeeee")));painter.drawText(rect().adjusted(40,40,-40,-40),Qt::AlignCenter|Qt::TextWordWrap,QStringLiteral("无法显示画布：\n")+property("sourcePresentationError").toString());}
    if(!viewTransformed())paintRulers(painter);
    else{
        QStringList badges;
        if(viewFlipped_)badges.append(QStringLiteral("水平翻转预览"));
        if(std::abs(viewRotation_)>1e-4)badges.append(QStringLiteral("视图旋转 %1°").arg(QString::number(viewRotation_,'f',1)));
        const QString text=badges.join(QStringLiteral(" · "))+QStringLiteral("  (Esc 复位)");
        painter.save();painter.setRenderHint(QPainter::Antialiasing,true);
        QFont f=painter.font();f.setPixelSize(12);painter.setFont(f);
        const int w=painter.fontMetrics().horizontalAdvance(text)+20;
        const QRectF pill(width()-w-14,12,w,26);
        painter.setPen(QColor(QStringLiteral("#7a9fd4")));painter.setBrush(QColor(28,32,40,220));
        painter.drawRoundedRect(pill,13,13);
        painter.setPen(QColor(QStringLiteral("#e6ecf8")));painter.drawText(pill,Qt::AlignCenter,text);
        painter.restore();
    }
}
static bool editable(const Snapshot &snapshot,const Layer &layer){const Layer *current=&layer;while(current){if(current->properties.value(s("locked")).toBool()||!current->properties.value(s("visible")).toBool(true))return false;const auto parent=current->properties.value(s("parentId")).toString();current=parent.isEmpty()?nullptr:snapshot.find(parent);}return true;}
void CanvasView::paintSmartGuides(QPainter &painter){
    if(!smartSnap_||smartSnap_->hits.empty())return;const auto &snap=*smartSnap_;const QColor color(s("#ff43df"));painter.save();painter.setBrush(Qt::NoBrush);painter.setPen(QPen(color,1));const auto screen=[&](QPointF p){return pan_+p*zoom_;};const auto line=[&](QPointF a,QPointF b,bool dashed=false){painter.setPen(QPen(color,1,dashed?Qt::DashLine:Qt::SolidLine));painter.drawLine(screen(a),screen(b));};const auto outline=[&](QRectF r){painter.setPen(QPen(color,1));painter.drawRect(QRectF(screen(r.topLeft()),r.size()*zoom_));};
    const auto distance=[&](QRectF a,QRectF b,bool x){const auto gap=boxGap(a,b,x);if(!gap||gap->second-gap->first<.5)return;const double cross=(x?std::min(a.bottom(),b.bottom()):std::min(a.right(),b.right()))+12/zoom_,middle=(gap->first+gap->second)/2;if(x){line({gap->first,cross},{gap->second,cross});for(double at:{gap->first,gap->second})line({at,cross-4/zoom_},{at,cross+4/zoom_});}else{line({cross,gap->first},{cross,gap->second});for(double at:{gap->first,gap->second})line({cross-4/zoom_,at},{cross+4/zoom_,at});}const auto label=QStringLiteral("%1 像素").arg(std::floor(gap->second-gap->first+.5));const auto at=screen(x?QPointF(middle,cross):QPointF(cross,middle));const auto metrics=painter.fontMetrics();const QRectF box(at.x()-metrics.horizontalAdvance(label)/2.-5,at.y()-10,metrics.horizontalAdvance(label)+10,20);painter.fillRect(box,color);painter.setPen(Qt::white);painter.drawText(box,Qt::AlignCenter,label);};
    outline(snap.box);for(const auto &hit:snap.hits){const auto &target=moveSnapPlan_.targets[size_t(hit.target)];const auto t=target.box,b=snap.box;if(!hit.spacing){if(hit.x)line({hit.value,std::min(b.top(),t.top())-8/zoom_},{hit.value,std::max(b.bottom(),t.bottom())+8/zoom_},true);else line({std::min(b.left(),t.left())-8/zoom_,hit.value},{std::max(b.right(),t.right())+8/zoom_,hit.value},true);}if(!target.canvas){outline(t);distance(b,t,!hit.x);}if(hit.pair>=0){const auto pair=moveSnapPlan_.targets[size_t(hit.pair)].box;outline(pair);distance(pair,t,hit.x);distance(b,t,hit.x);distance(b,pair,hit.x);}}painter.restore();
}
QString CanvasView::guideAt(QPointF screen)const{
    const auto &snapshot=document_->snapshot();const auto ruler=rulerSettings(snapshot);if(!ruler.value(s("guidesVisible")).toBool())return {};if(ruler.value(s("visible")).toBool()&&(screen.x()<24||screen.y()<24))return {};const auto guides=snapshot.properties.value(s("guides")).toArray();for(auto it=guides.end();it!=guides.begin();){const auto guide=(--it)->toObject();const bool x=guide.value(s("axis"))==s("x");if(std::abs((x?screen.x()-pan_.x():screen.y()-pan_.y())-guide.value(s("position")).toDouble()*zoom_)<=4)return guide.value(s("id")).toString();}return {};
}
void CanvasView::moveGuideGesture(QPointF screen,bool shift){const auto point=documentPoint(screen);document_->preview([&](Snapshot &state){if(originDragging_)setRulerOrigin(state,{std::floor(point.x()+.5),std::floor(point.y()+.5)});else{double value=guideDragAxis_==s("x")?point.x():point.y();value=std::clamp(shift?std::floor(value/10+.5)*10:value,-100000.,100000.);moveGuide(state,guideDragId_,value);}});notify();}
void CanvasView::paintRulers(QPainter &painter){
    const auto &snapshot=document_->snapshot();const auto ruler=rulerSettings(snapshot);const bool visible=ruler.value(s("visible")).toBool();painter.save();painter.setClipping(false);
    if(ruler.value(s("guidesVisible")).toBool()){painter.setClipRect(QRect(visible?24:0,visible?24:0,width(),height()));painter.setPen(QPen(QColor(s("#39d5dd")),1));for(const auto &value:snapshot.properties.value(s("guides")).toArray()){const auto guide=value.toObject();if(guide.value(s("axis"))==s("x")){const double x=pan_.x()+guide.value(s("position")).toDouble()*zoom_;painter.drawLine(QPointF(x,0),QPointF(x,height()));}else{const double y=pan_.y()+guide.value(s("position")).toDouble()*zoom_;painter.drawLine(QPointF(0,y),QPointF(width(),y));}}painter.setClipping(false);}
    if(visible){painter.fillRect(QRect(0,0,width(),24),QColor(s("#202226")));painter.fillRect(QRect(0,0,24,height()),QColor(s("#202226")));QFont font=painter.font();font.setPixelSize(10);painter.setFont(font);const auto origin=ruler.value(s("origin")).toObject();const double pixels=rulerPixelsPerUnit(snapshot),raw=60/(pixels*zoom_),magnitude=std::pow(10.,std::floor(std::log10(raw))),normalized=raw/magnitude,major=(normalized<=1?1:normalized<=2?2:normalized<=5?5:10)*magnitude,minor=major/5;
        for(bool x:{true,false}){painter.save();painter.setClipRect(x?QRect(24,0,width()-24,24):QRect(0,24,24,height()-24));const double zero=(x?pan_.x():pan_.y())+origin.value(x?s("x"):s("y")).toDouble()*zoom_,unitScale=pixels*zoom_;const int end=x?width():height();const qint64 first=qint64(std::floor((24-zero)/(unitScale*minor))),last=qint64(std::ceil((end-zero)/(unitScale*minor)));for(qint64 i=first;i<=last;++i){const double at=zero+i*minor*unitScale;const bool large=i%5==0;painter.setPen(QColor(s("#9b9fa8")));if(x)painter.drawLine(QPointF(at,large?14:19),QPointF(at,24));else painter.drawLine(QPointF(large?14:19,at),QPointF(24,at));if(large){const double value=std::abs(i*minor)<minor*.001?0:i*minor;const auto label=QString::number(value,'g',6);painter.setPen(QColor(s("#d9dce3")));if(x)painter.drawText(QPointF(at+3,11),label);else{painter.save();painter.translate(11,at+3);painter.rotate(-90);painter.drawText(QPointF(0,0),label);painter.restore();}}}painter.restore();}painter.fillRect(QRect(0,0,24,24),QColor(s("#30343a")));painter.setPen(QColor(s("#aeb5c3")));painter.drawLine(5,12,19,12);painter.drawLine(12,5,12,19);
    }painter.restore();
}
QString CanvasView::layerAt(QPointF point) const {
    const auto &snapshot=document_->snapshot();
    for(auto it=snapshot.layers.rbegin();it!=snapshot.layers.rend();++it){
        if(it->type()==s("group")||it->type()==s("adjustment")||!layerVisible(snapshot,*it))continue;
        bool invertible=false;const auto inverse=layerTransform(it->properties).inverted(&invertible);
        if(!invertible||!QRectF({},layerSize(*it)).contains(inverse.map(point)))continue;
        auto trial=snapshot;QSet<QString> keep{it->id()};auto parent=it->properties.value(s("parentId")).toString();
        double combinedOpacity=it->properties.value(s("opacity")).toDouble(1);
        while(!parent.isEmpty()&&!keep.contains(parent)){keep.insert(parent);const auto *group=snapshot.find(parent);if(group)combinedOpacity*=group->properties.value(s("opacity")).toDouble(1);parent=group?group->properties.value(s("parentId")).toString():QString();}
        if(combinedOpacity<=0)continue;
        // Text frames remain selectable between glyphs and in paragraph whitespace.
        if(it->type()==s("text"))return it->id();
        trial.layers.erase(std::remove_if(trial.layers.begin(),trial.layers.end(),[&](const Layer &layer){return !keep.contains(layer.id());}),trial.layers.end());
        for(auto &candidate:trial.layers){candidate.properties.remove(s("styles"));candidate.properties.remove(s("filters"));}
        const auto pixel=compositor::render(trial,QRect(qFloor(point.x()),qFloor(point.y()),1,1),1,false);
        if(!pixel.isNull()&&pixel.pixelColor(0,0).alpha()>8)return it->id();
    }
    return {};
}
void CanvasView::mouseDoubleClickEvent(QMouseEvent *event){if(rotateKeyHeld_&&event->button()==Qt::LeftButton){resetViewOrientation();event->accept();return;}if(polygonSelecting_){finishManualSelection();return;}if(event->button()!=Qt::LeftButton)return;
    if(tool==s("move")){
        try{
            pendingMove_.reset();cancelSharpCamera();
            const auto point=documentPoint(event->position());const auto id=layerAt(point);const auto *layer=document_->snapshot().find(id);
            if(layer&&layer->type()==s("text")){
                if(!editable(document_->snapshot(),*layer)){cancelGesture();event->accept();return;}
                changeTool(s("text"));setMaskTarget(false,false);textAt(point,id);event->accept();return;
            }
        }catch(const std::exception &error){cancelGesture();if(this->error)this->error(QString::fromUtf8(error.what()));return;}
        if(beginCurveEdit(event->position()))return;
    }const auto hit=artboardHit(event->position());if(!hit.first.isEmpty()&&hit.second==s("move")){const auto *board=document_->snapshot().find(hit.first);if(board&&event->position().y()<pan_.y()+board->properties.value(s("y")).toDouble()*zoom_&&!layerLocked(document_->snapshot(),*board)){cancelGesture();const auto currentName=board->properties.value(s("name")).toString();QPointer<CanvasView> self(this);bool ok=false;const auto name=QInputDialog::getText(this,QStringLiteral("画板名称"),QStringLiteral("名称"),QLineEdit::Normal,currentName,&ok).trimmed();if(!self)return;if(ok&&!name.isEmpty())document_->edit(QStringLiteral("画板名称"),[&](Snapshot &state){if(auto *target=state.find(hit.first))target->properties[s("name")]=name.left(200);});notify();return;}}const auto ruler=rulerSettings(document_->snapshot());if(ruler.value(s("locked")).toBool())return;const auto guide=guideAt(event->position());try{cancelGesture();if(!guide.isEmpty())document_->edit(QStringLiteral("删除参考线"),[&](Snapshot &state){deleteGuide(state,guide);});else if(ruler.value(s("visible")).toBool()&&event->position().x()<24&&event->position().y()<24)document_->edit(QStringLiteral("重置标尺原点"),[](Snapshot &state){guideCommand(state,s("resetRulerOrigin"));});notify();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}}
void CanvasView::contextMenuEvent(QContextMenuEvent *event){
    if(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool()||tool==s("selectionBrush")){QMenu menu(this);auto *body=new QWidget;auto *layout=new QFormLayout(body);auto *entry=new QWidgetAction(&menu);entry->setDefaultWidget(body);menu.addAction(entry);const bool selecting=tool==s("selectionBrush");const auto field=[&](const QString &label,double value,double minimum,double maximum,std::function<void(double)> changed){auto *box=new QDoubleSpinBox;box->setRange(minimum,maximum);box->setDecimals(1);box->setValue(value);box->setMaximumWidth(100);layout->addRow(label,box);connect(box,&QDoubleSpinBox::valueChanged,body,[changed](double v){changed(v);});};field(QStringLiteral("大小"),selecting?selectionDiameter:diameter,1,selecting?500:tool==s("spotHeal")?512:1000,[&](double v){if(selecting)selectionDiameter=qRound(v);else diameter=v;update();});field(QStringLiteral("硬度 %"),(selecting?selectionHardness:hardness)*100,0,100,[&](double v){if(selecting)selectionHardness=v/100;else hardness=v/100;});field(QStringLiteral("不透明度 %"),(selecting?selectionOpacity:opacity)*100,1,100,[&](double v){if(selecting)selectionOpacity=v/100;else opacity=v/100;});menu.exec(event->globalPos());notify();event->accept();return;}

    if(tool==s("move")&&event->pos().x()>=24&&event->pos().y()>=24){
        const auto frame=deformationFrame_?deformationFrame_:transformFrame(document_->snapshot(),maskTarget);if(!frame)return;QMenu menu(this);menu.setToolTipsVisible(true);
        for(const auto &[id,label]:std::vector<std::pair<QString,QString>>{{s("free"),QStringLiteral("自由变换")},{s("scale"),QStringLiteral("缩放")},{s("rotateMode"),QStringLiteral("旋转")},{s("skewMode"),QStringLiteral("斜切")},{s("distort"),QStringLiteral("扭曲")},{s("perspective"),QStringLiteral("透视")},{s("warp"),QStringLiteral("网格变形")},{s("rotate"),QStringLiteral("旋转角度…")},{s("skew"),QStringLiteral("斜切角度…")},{s("rotate180"),QStringLiteral("旋转 180°")},{s("cw"),QStringLiteral("顺时针旋转 90°")},{s("ccw"),QStringLiteral("逆时针旋转 90°")},{s("flipX"),QStringLiteral("水平翻转")},{s("flipY"),QStringLiteral("垂直翻转")}}){auto *entry=menu.addAction(label);entry->setData(id);if(id==s("distort")||id==s("perspective")||id==s("warp")){bool supported=transformSelectionOnly_;if(!supported){supported=true;for(const auto &item:frame->items){const auto *layer=document_->snapshot().find(item.owner);supported&=layer&&!layerLocked(document_->snapshot(),*layer)&&(item.mask||(layer->type()==s("raster")&&!layer->properties.contains(s("smartObject"))));}}entry->setEnabled(supported);if(!supported)entry->setToolTip(QStringLiteral("适用于像素图层或蒙版；文字和形状可使用缩放、旋转、斜切。"));}}
        if(auto *choice=menu.exec(event->globalPos())){const auto id=choice->data().toString();if(QStringList{s("free"),s("scale"),s("rotateMode"),s("skewMode"),s("distort"),s("perspective"),s("warp")}.contains(id)){setTransformMode(id==s("rotateMode")?s("rotate"):id==s("skewMode")?s("skew"):id);return;}bool ok=true;double angle=id==s("rotate180")?180:id==s("cw")?90:id==s("ccw")?-90:0;if(id==s("rotate")||id==s("skew"))angle=QInputDialog::getDouble(this,choice->text(),QStringLiteral("角度"),0,id==s("skew")?-85:-360,id==s("skew")?85:360,2,&ok);if(!ok)return;
            try{const auto pivot=frame->transform.map(QPointF(frame->size.width()/2,frame->size.height()/2));QTransform delta;if(id==s("flipX"))delta.scale(-1,1);else if(id==s("flipY"))delta.scale(1,-1);else if(id==s("skew"))delta.shear(std::tan(angle*3.141592653589793/180),0);else delta.rotate(angle);const auto world=QTransform::fromTranslate(-pivot.x(),-pivot.y())*delta*QTransform::fromTranslate(pivot.x(),pivot.y());if(!deformationControls_.isEmpty()){for(auto &point:deformationControls_)point=world.map(point);previewDeformation();notify();return;}auto operation=[&](Snapshot &state){for(const auto &item:frame->items){auto *layer=state.find(item.owner);if(!layer||layerLocked(state,*layer))throw std::runtime_error("Unlock selected layers first");if(item.mask){auto mask=layer->properties.value(s("mask")).toObject();const auto values=decomposeTransform(layerTransform(mask)*world);for(auto it=values.begin();it!=values.end();++it)mask[it.key()]=it.value();layer->properties[s("mask")]=mask;}else transformLayerProperties(*layer,decomposeTransform(layerTransform(layer->properties)*world));}validateMetadata(ProjectStore::metadata(state));};if(transformSession_)document_->preview(operation);else document_->edit(choice->text(),operation);notify();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}}
        event->accept();return;
    }
if(!rulerSettings(document_->snapshot()).value(s("visible")).toBool()||(event->pos().x()>=24&&event->pos().y()>=24)){QWidget::contextMenuEvent(event);return;}cancelGesture();QMenu menu(this);for(const auto &[unit,label]:std::vector<std::pair<QString,QString>>{{s("px"),QStringLiteral("像素")},{s("in"),QStringLiteral("英寸")},{s("cm"),QStringLiteral("厘米")},{s("mm"),QStringLiteral("毫米")},{s("pt"),QStringLiteral("点")}}){auto *action=menu.addAction(label);action->setData(unit);action->setCheckable(true);action->setChecked(rulerSettings(document_->snapshot()).value(s("unit"))==unit);}if(auto *choice=menu.exec(event->globalPos())){try{document_->edit(QStringLiteral("标尺单位"),[&](Snapshot &state){guideCommand(state,s("rulerUnit"),choice->data().toString());});notify();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}}}
QPointF CanvasView::activeSymmetryCenter()const{
    const auto sz=document_->snapshot().size();
    return symmetryCenter.value_or(QPointF(sz.width()/2.,sz.height()/2.));
}
void CanvasView::paintTo(QPointF point,quint64 timestamp) {
    // A cold source tile needs no eviction or promotion just to blend a dab.
    const PixelReadScope brushReads;
    if(!stroke_){const auto &snapshot=document_->snapshot();const auto *layer=snapshot.find(snapshot.activeId());if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Show and unlock the layer and its parent groups before painting");if(!maskTarget&&(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))))throw std::runtime_error("Rasterize this layer before painting");const auto &target=maskTarget?layer->mask:layer->pixels;if(target.isNull())throw std::runtime_error("Choose a pixel layer or an existing mask");BrushSettings settings;settings.profile=brushInputPen_?brushPenProfile_:brushProfile;settings.diameter=diameter;settings.hardness=hardness;settings.opacity=opacity;settings.color=color;settings.mask=maskTarget;settings.erase=tool==s("eraser");settings.selection=selection;settings.localToDocument=layerTransform(maskTarget?layer->properties.value(s("mask")).toObject():layer->properties);settings.symmetryTransforms=buildSymmetryTransforms(symmetryMode,activeSymmetryCenter(),symmetrySegments);stroke_=std::make_unique<BrushStroke>(target,settings);strokeLayer_=layer->id();strokeMask_=maskTarget;brushLastTimestamp_=0;brushSampleClock_.start();if(brushProfile.spray)brushSprayTimer_.start();}
    document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(strokeLayer_);if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Brush layer became unavailable");const double seconds=timestamp&&brushLastTimestamp_&&timestamp>brushLastTimestamp_?(timestamp-brushLastTimestamp_)/1000.:brushSampleClock_.isValid()?brushSampleClock_.nsecsElapsed()/1e9:.016;brushLastTimestamp_=timestamp;brushSampleClock_.restart();stroke_->append(strokeMask_?layer->mask:layer->pixels,point,brushPressure_,seconds,brushTilt_,brushInputPen_);});last_=point;notify();
}
void CanvasView::toneBrushTo(QPointF point){
    if(!toneStroke_){
        const auto &snapshot=document_->snapshot();const auto *layer=snapshot.find(snapshot.activeId());
        if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Show and unlock the layer and its parent groups before retouching");
        if(maskTarget)throw std::runtime_error("Choose the pixel layer instead of its mask");
        if(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layer->pixels.isNull())throw std::runtime_error("Rasterize this layer before using dodge, burn, or sponge");
        ToneBrushSettings settings;settings.kind=tool;settings.range=toneRange;settings.spongeMode=spongeMode;settings.diameter=diameter;settings.hardness=hardness;settings.exposure=toneExposure;settings.selection=selection;settings.localToDocument=layerTransform(layer->properties);
        toneStroke_=std::make_unique<ToneBrushStroke>(layer->pixels,std::move(settings));
        strokeLayer_=layer->id();strokeMask_=false;
    }
    document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(strokeLayer_);if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Target pixel layer became unavailable");toneStroke_->append(layer->pixels,point,brushPressure_);});
    last_=point;notify();
}
void CanvasView::smudgeTo(QPointF point){
    if(!smudgeStroke_){
        const auto &snapshot=document_->snapshot();const auto *layer=snapshot.find(snapshot.activeId());
        if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Show and unlock the layer and its parent groups before smudging");
        if(maskTarget)throw std::runtime_error("Choose the pixel layer instead of its mask");
        if(layer->type()!=s("raster")||layer->properties.contains(s("smartObject"))||layer->pixels.isNull())throw std::runtime_error("Rasterize this layer before using smudge or local blur");
        SmudgeSettings settings;settings.mode=smudgeMode;settings.diameter=diameter;settings.hardness=hardness;settings.strength=smudgeStrength;settings.selection=selection;settings.localToDocument=layerTransform(layer->properties);
        smudgeStroke_=std::make_unique<SmudgeStroke>(layer->pixels,std::move(settings));
        strokeLayer_=layer->id();strokeMask_=false;
    }
    document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(strokeLayer_);if(!layer||!editable(snapshot,*layer))throw std::runtime_error("Target pixel layer became unavailable");smudgeStroke_->append(layer->pixels,point,brushPressure_);});
    last_=point;notify();
}
void CanvasView::textAt(QPointF point,const QString &existing,QSizeF box) {
    finishText(true);textCreated_=existing.isEmpty();textLayer_=existing;
    if(textCreated_){auto properties=baseLayer(s("text"),QStringLiteral("文字"));properties[s("x")]=point.x();properties[s("y")]=point.y();properties[s("text")]=QString();properties[s("font")]=s("Microsoft YaHei");properties[s("fontSize")]=64;properties[s("color")]=color.name();properties[s("bold")]=false;properties[s("textMode")]=box.isEmpty()?s("point"):s("paragraph");if(!box.isEmpty()){properties[s("boxWidth")]=std::max(64.,box.width());properties[s("boxHeight")]=std::max(64.*1.35,box.height());}const auto *active=document_->snapshot().find(document_->snapshot().activeId());if(active){if(!editable(document_->snapshot(),*active))throw std::runtime_error("Show and unlock the active layer before creating text");properties[s("parentId")]=active->type()==s("group")?active->id():active->properties.value(s("parentId"));}if(prepareLayer)properties=prepareLayer(std::move(properties));if(!box.isEmpty()){const auto fontSize=properties.value(s("fontSize")).toDouble(64);properties[s("boxWidth")]=std::max(fontSize,box.width());properties[s("boxHeight")]=std::max(fontSize*1.35,box.height());}textLayer_=properties.value(s("id")).toString();document_->begin(QStringLiteral("添加文字"));document_->preview([&](Snapshot &snapshot){snapshot.layers.push_back({properties,{}, {}});snapshot.properties[s("activeId")]=textLayer_;snapshot.selectedLayers={textLayer_};});}
    else{const auto *layer=document_->snapshot().find(existing);if(!layer||!editable(document_->snapshot(),*layer))throw std::runtime_error("Show and unlock this text layer first");document_->selectLayer(existing);document_->begin(QStringLiteral("编辑文字"));}
    textSurface_=new CanvasTextSurface(this);textSurface_->setGeometry(rect());textEditor_=textSurface_->editor;const auto properties=document_->snapshot().find(textLayer_)->properties;textEditor_->setPlainText(properties.value(s("text")).toString());textEditor_->setToolTip(QStringLiteral("直接输入文字；Enter 换行，Ctrl+Enter 或 Esc 完成，点击取消撤回"));textEditor_->installEventFilter(this);textSurface_->outside=[this](QPointF point,Qt::MouseButton button,Qt::KeyboardModifiers modifiers){finishText(true);QMouseEvent event(QEvent::MouseButtonPress,point,mapToGlobal(point.toPoint()),button,button,modifiers);QCoreApplication::sendEvent(this,&event);};syncTextEditor();textSurface_->show();textSurface_->raise();textSurface_->focusEditor();
    if(textCreated_)textEditor_->selectAll();else{const auto screen=pan_+point*zoom_;const auto local=textSurface_->editorTransform().inverted().map(screen);textEditor_->setTextCursor(textEditor_->cursorForPosition(local.toPoint()));}
    textComposing_=false;
    const auto resizeBaseline=std::make_shared<QJsonObject>();textSurface_->resizeStarted=[this,resizeBaseline]{if(const auto *layer=document_->snapshot().find(textLayer_))*resizeBaseline=layer->properties;};
    textSurface_->resizing=[this,resizeBaseline](const QString &key,QPointF screen){try{const auto p=*resizeBaseline;if(p.isEmpty())return;const auto transform=layerTransform(p);const auto point=transform.inverted().map(documentPoint(screen));const double minimum=std::max(24.,p.value(s("fontSize")).toDouble()),width=p.value(s("boxWidth")).toDouble(),height=p.value(s("boxHeight")).toDouble(),left=key.contains(QLatin1Char('w'))?std::min(point.x(),width-minimum):0,top=key.contains(QLatin1Char('n'))?std::min(point.y(),height-minimum):0,right=key.contains(QLatin1Char('e'))?std::max(minimum,point.x()):width,bottom=key.contains(QLatin1Char('s'))?std::max(minimum,point.y()):height;const auto origin=transform.map(QPointF(left,top));document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(textLayer_);if(!layer)throw std::runtime_error("Text layer disappeared during resizing");layer->properties[s("x")]=origin.x();layer->properties[s("y")]=origin.y();layer->properties[s("boxWidth")]=std::min(16384.,right-left);layer->properties[s("boxHeight")]=std::min(16384.,bottom-top);});notify();}catch(const std::exception &exception){finishText(false);if(error)error(QString::fromUtf8(exception.what()));}};
    textActions_=new QWidget(this);textActions_->setObjectName(s("text-actions"));auto *buttons=new QHBoxLayout(textActions_);buttons->setContentsMargins(0,0,0,0);for(bool commit:{true,false}){auto *button=new QPushButton(commit?QStringLiteral("完成"):QStringLiteral("取消"),textActions_);button->setObjectName(commit?s("text-commit"):s("text-cancel"));buttons->addWidget(button);connect(button,&QPushButton::clicked,this,[this,commit]{finishText(commit);});}textActions_->adjustSize();syncTextEditor();textActions_->show();textActions_->raise();
    connect(textEditor_,&QPlainTextEdit::textChanged,this,[this]{if(!textEditor_)return;const auto text=textEditor_->toPlainText();if(text.size()>10000){QSignalBlocker blocker(textEditor_);if(const auto *existing=document_->snapshot().find(textLayer_))textEditor_->setPlainText(existing->properties.value(s("text")).toString());if(error)error(QStringLiteral("每个文字图层最多 10000 个字符。"));return;}try{document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(textLayer_);if(!layer)throw std::runtime_error("Text layer disappeared during editing");if(layer->properties.value(s("text")).toString()!=text){clearTextCache(*layer);
        const auto old=layer->properties.value(s("text")).toString();
        auto runs=layer->properties.value(s("textRuns")).toArray();
        if(!runs.isEmpty()){
            int prefix=0,suffix=0;
            const int common=int(std::min(old.size(),text.size()));
            while(prefix<common&&old[prefix]==text[prefix])++prefix;
            while(suffix<common-prefix&&old[old.size()-1-suffix]==text[text.size()-1-suffix])++suffix;
            const int shift=int(text.size()-old.size());
            QJsonArray changed;
            for(auto v:runs){
                auto r=v.toObject();int a=r.value(s("start")).toInt(),b=a+r.value(s("length")).toInt();
                if(a>=old.size()-suffix)a+=shift;else if(a>prefix)a=prefix;
                if(b>prefix)b=b>=old.size()-suffix?b+shift:int(text.size())-suffix;
                if(!changed.isEmpty()){auto prev=changed.last().toObject();a=std::max(a,prev.value(s("start")).toInt()+prev.value(s("length")).toInt());}
                if(b>a){r[s("start")]=a;r[s("length")]=b-a;changed.append(r);}
            }
            if(changed.isEmpty())layer->properties.remove(s("textRuns"));else layer->properties[s("textRuns")]=changed;
        }
        layer->properties[s("text")]=text;}});notify();}catch(const std::exception &e){finishText(false);if(error)error(QString::fromUtf8(e.what()));}});notify();
}
void CanvasView::finishText(bool commit) {
    const auto restore=qScopeGuard([self=QPointer<CanvasView>(this)]{if(self)self->completeToolShortcut();});
    if(!textEditor_||finishingText_)return;finishingText_=true;if(commit)QGuiApplication::inputMethod()->commit();else QGuiApplication::inputMethod()->reset();const bool empty=textEditor_->toPlainText().trimmed().isEmpty();textEditor_->removeEventFilter(this);textEditor_=nullptr;if(textSurface_){textSurface_->hide();textSurface_->deleteLater();textSurface_=nullptr;}if(textActions_){textActions_->deleteLater();textActions_=nullptr;}textComposing_=false;
    if(commit&&(!textCreated_||!empty)){document_->preview([&](Snapshot &snapshot){auto *layer=snapshot.find(textLayer_);if(layer&&(textCreated_||layer->properties.value(s("name"))==QStringLiteral("文字"))){const auto name=layer->properties.value(s("text")).toString().section(QLatin1Char('\n'),0,0).left(40);layer->properties[s("name")]=name.isEmpty()?QStringLiteral("文字"):name;}});document_->commit();}else document_->cancel();textLayer_.clear();finishingText_=false;setFocus();notify();
}
void CanvasView::syncTextEditor(){
    if(!textSurface_||!textEditor_)return;const auto *layer=document_->snapshot().find(textLayer_);if(!layer)return;const auto properties=layer->properties;auto extent=layerSize(*layer);const double line=properties.value(s("fontSize")).toDouble(64)*properties.value(s("lineHeight")).toDouble(1.35);extent.setWidth(std::max(24.,extent.width()));extent.setHeight(std::max(line,extent.height()));if(textCreated_&&properties.value(s("textMode"))!=s("paragraph"))extent.setWidth(std::max(extent.width(),360./zoom_));
    const auto transform=layerTransform(properties)*QTransform(zoom_,0,0,zoom_,pan_.x(),pan_.y())*viewTransform();textSurface_->place(properties,transform,extent);
    if(textActions_){const auto bounds=transform.mapRect(QRectF({},extent));textActions_->move(std::clamp(qRound(bounds.left()),0,std::max(0,width()-textActions_->width())),std::clamp(qRound(bounds.top())-textActions_->height(),0,std::max(0,height()-textActions_->height())));textActions_->raise();}
}
QTransform CanvasView::textEditorTransform()const{return textSurface_?textSurface_->editorTransform():QTransform();}
bool CanvasView::eventFilter(QObject *object, QEvent *event) {
    if(object==textEditor_&&event->type()==QEvent::InputMethod)textComposing_=!static_cast<QInputMethodEvent *>(event)->preeditString().isEmpty();
    if (object == textEditor_ && event->type() == QEvent::KeyPress&&!textComposing_) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) { finishText(true); return true; }
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && key->modifiers().testFlag(Qt::ControlModifier)) { finishText(true); return true; }
    } return QWidget::eventFilter(object,event);
}
void CanvasView::replayPendingMove(){
    if(!pendingMove_||cameraTarget_)return;const auto pending=*pendingMove_;pendingMove_.reset();if(tool!=s("move"))return;
    QMouseEvent press(QEvent::MouseButtonPress,pending.start,mapToGlobal(pending.start.toPoint()),Qt::LeftButton,Qt::LeftButton,pending.modifiers);mousePressEvent(&press);
    QMouseEvent move(QEvent::MouseMove,pending.last,mapToGlobal(pending.last.toPoint()),Qt::NoButton,Qt::LeftButton,pending.modifiers);mouseMoveEvent(&move);
    if(pending.released){QMouseEvent release(QEvent::MouseButtonRelease,pending.last,mapToGlobal(pending.last.toPoint()),Qt::LeftButton,Qt::NoButton,pending.modifiers);mouseReleaseEvent(&release);}
}
void CanvasView::mousePressEvent(QMouseEvent *event) {
    if(!brushTabletDispatch_&&(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool())){if(brushPenDown_||event->source()!=Qt::MouseEventNotSynthesized){event->accept();return;}brushInputPen_=false;brushPressure_=1;brushTilt_={};}
    brushHover_=event->position();brushHoverVisible_=true;
    if(rotateKeyHeld_&&event->button()==Qt::LeftButton){
        pendingMove_.reset();cancelMoveScene();setFocus();
        viewRotating_=true;viewRotateStartAngle_=viewRotation_;
        const QPointF c(width()/2.,height()/2.);
        viewRotateStartPointer_=std::atan2(event->position().y()-c.y(),event->position().x()-c.x())*180./3.14159265358979323846;
        setCursor(Qt::ClosedHandCursor);event->accept();return;
    }
    if(event->button()==Qt::MiddleButton||(event->button()==Qt::LeftButton&&(tool==s("hand")||spacePanning_))){pendingMove_.reset();cancelMoveScene();setFocus();panning_=true;last_=event->position();setCursor(Qt::ClosedHandCursor);return;}
    if(tool==s("move")&&event->button()==Qt::LeftButton&&cameraTarget_&&!dragging_){pendingMove_=PendingMove{event->position(),event->position(),event->modifiers(),false};return;}
    if(tool!=s("move")||!moveSceneValid())cancelMoveScene();moveTranslation_.reset();cancelSharpCamera();
    setFocus(); const auto point = documentPoint(event->position()); start_ = last_ = point;
    if(event->button()==Qt::RightButton&&curveDraft_){try{finishCurve();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}return;}
    if (event->button() != Qt::LeftButton) return;
    if(tool==s("measure")){measureStart=measureEnd=point;measureActive=true;measureDragging_=true;dragging_=true;update();if(changed)changed();return;}
    if(tool==s("eyedropper")&&event->modifiers().testFlag(Qt::ShiftModifier)){
        if(event->modifiers().testFlag(Qt::AltModifier)){
            const double hitDist=14./std::max(0.05,zoom_);
            for(int i=0;i<colorSamplers.size();++i){if(QLineF(colorSamplers[i],point).length()<=hitDist){colorSamplers.removeAt(i);update();if(changed)changed();return;}}
            return;
        }
        addColorSampler(point);
        return;
    }
    if(tool==s("eyedropper")||colorPicking()||((tool==s("brush")||tool==s("eraser"))&&event->modifiers().testFlag(Qt::AltModifier))){startColorSample(point,event->modifiers().testFlag(Qt::AltModifier)&&tool==s("eyedropper"));return;}
    try {
        cancelSelection();
        finishText(true);
        const auto ruler=rulerSettings(document_->snapshot());const bool rulers=ruler.value(s("visible")).toBool();const bool corner=rulers&&event->position().x()<24&&event->position().y()<24;const QString existing=guideAt(event->position());
        if(corner||(rulers&&(event->position().x()<24||event->position().y()<24))||!existing.isEmpty()){
            if(ruler.value(s("locked")).toBool())return;document_->begin(QStringLiteral("调整参考线 / 标尺原点"));originDragging_=corner;
            if(!corner){if(!existing.isEmpty()){guideDragId_=existing;for(const auto &v:document_->snapshot().properties.value(s("guides")).toArray()){const auto guide=v.toObject();if(guide.value(s("id"))==existing)guideDragAxis_=guide.value(s("axis")).toString();}}else{guideDragAxis_=event->position().y()<24?s("y"):s("x");document_->preview([&](Snapshot &state){guideDragId_=addGuide(state,guideDragAxis_,guideDragAxis_==s("x")?point.x():point.y());});}}
            dragging_=true;moveGuideGesture(event->position(),event->modifiers().testFlag(Qt::ShiftModifier));return;
        }
        const auto boardHit=artboardHit(event->position());if(tool==s("artboard")&&!boardHit.first.isEmpty()){
            if(boardHit.second.startsWith(s("plus-"))){newArtboard(boardHit.second.mid(5),event->modifiers().testFlag(Qt::AltModifier));return;}const auto *board=document_->snapshot().find(boardHit.first);if(!board||layerLocked(document_->snapshot(),*board))return;document_->selectLayer(board->id());boardDragId_=board->id();boardDragKey_=boardHit.second;moveBaseline_=document_->snapshot();moveMaskOnly_=false;moveCopy_=boardDragKey_==s("move")&&event->modifiers().testFlag(Qt::AltModifier);moveCopied_=false;moveChanged_=false;moveSnapPlan_=snappingEnabled?planSnapping(*moveBaseline_):SnapPlan{};smartSnap_.reset();document_->begin(QStringLiteral("调整画板"));dragging_=true;notify();return;
        }
        if(deformationPress(event->position()))return;
        if(!deformationControls_.isEmpty())return;
        if(tool==s("move")&&transformHit(event->position()).isEmpty()){
            bool paper=QRectF({},document_->snapshot().size()).contains(point);bool boards=false;for(const auto &item:document_->snapshot().layers)if(isArtboard(item)){if(!boards){paper=false;boards=true;}const auto a=item.properties.value(s("artboard")).toObject();paper|=item.properties.value(s("visible")).toBool(true)&&QRectF(item.properties.value(s("x")).toDouble(),item.properties.value(s("y")).toDouble(),a.value(s("width")).toDouble(),a.value(s("height")).toDouble()).contains(point);}
            if(!paper){transformDismissed_=true;hiddenTransformId_=document_->snapshot().activeId();hiddenTransformSelection_=document_->selectionRevision();update();return;}
            transformDismissed_=false;
        }
        if(gradientPress(point))return;
        if(curvePress(point,event->modifiers()))return;
        const int cornerIndex=shapeCornerHit(event->position());if(cornerIndex>=0){radiusCorner_=cornerIndex;radiusBaseline_=document_->snapshot();document_->begin(document_->snapshot().find(document_->snapshot().activeId())->type()==s("raster")?QStringLiteral("调整图片圆角"):QStringLiteral("调整形状圆角"));dragging_=true;return;}
        if(shapeTool(tool)){shapeCreating_=dragging_=true;last_=start_;update();return;}
        const auto handle=transformHit(event->position());if(!handle.isEmpty()){
            transformGesture_=visibleTransform();transformBaseline_=document_->snapshot();transformKey_=transformMode==s("rotate")?s("rotate"):handle;if(!transformSession_)document_->begin(QStringLiteral("自由变换"));dragging_=true;notify();return;
        }
        if(tool==s("artboard")){boardCreating_=dragging_=true;last_=start_;update();return;}
        if(tool==s("text")){QString hit;for(auto it=document_->snapshot().layers.rbegin();it!=document_->snapshot().layers.rend();++it)if(it->type()==s("text")&&layerVisible(document_->snapshot(),*it)&&QRectF({},layerSize(*it)).contains(layerTransform(it->properties).inverted().map(point))){hit=it->id();break;}if(!hit.isEmpty())textAt(point,hit);else{textCreating_=true;dragging_=true;update();}return;}
        if(retouchPress(point,event->modifiers()))return;
        if(selectionPress(point,event->modifiers()))return;
        if (tool == s("select")||tool==s("objectSelect")) { dragging_ = true;selectionBaseline_=selection;selectionGestureMode_=event->modifiers().testFlag(Qt::AltModifier)&&event->modifiers().testFlag(Qt::ShiftModifier)?s("intersect"):event->modifiers().testFlag(Qt::AltModifier)?s("subtract"):event->modifiers().testFlag(Qt::ShiftModifier)?s("add"):selectionMode;return; }
        if(tool==s("crop")){
            if(cropMode==s("straighten")){straightenDragging_=true;straightenStart_=straightenEnd_=point;dragging_=true;update();return;}
            if(cropMode==s("perspective")){
                if(!perspectiveActive)setCropMode(s("perspective"));
                perspectiveHandle_=-1;
                double bestD=16./std::max(0.05,zoom_);
                for(int i=0;i<4;++i){
                    const double d=QLineF(point,perspectiveQuad[size_t(i)]).length();
                    if(d<bestD){bestD=d;perspectiveHandle_=i;}
                }
                if(perspectiveHandle_>=0){dragging_=true;return;}
                return;
            }
            dragging_=true;cropBaseline_=cropRectangle;return;
        }
        if(tool==s("wand")||tool==s("quickSelect")){selectionGestureMode_=event->modifiers().testFlag(Qt::AltModifier)&&event->modifiers().testFlag(Qt::ShiftModifier)?s("intersect"):event->modifiers().testFlag(Qt::AltModifier)?s("subtract"):event->modifiers().testFlag(Qt::ShiftModifier)?s("add"):selectionMode;selectionSeeds_={point};if(tool==s("wand"))finishColorSelection();else dragging_=true;return;}
        if (tool == s("move")) {
            if(autoSelect&&QRectF({},document_->snapshot().size()).contains(point)){const auto original=document_->snapshot();QString found=layerAt(point);if(!found.isEmpty()&&autoSelectMode==s("group")){const auto *candidate=original.find(found);for(int depth=0;candidate&&depth<64;++depth){const auto parent=candidate->properties.value(s("parentId")).toString();if(parent.isEmpty())break;candidate=original.find(parent);if(candidate&&isArtboard(*candidate))break;if(candidate)found=parent;}}if(!found.isEmpty()){bool selected=original.selectedLayers.contains(found);const auto *candidate=original.find(found);for(int depth=0;candidate&&depth<64;++depth){const auto parent=candidate->properties.value(s("parentId")).toString();if(parent.isEmpty())break;selected|=original.selectedLayers.contains(parent);candidate=original.find(parent);}if(!selected){document_->selectLayer(found);setMaskTarget(false,false);notify();}}}
            const auto *layer = document_->snapshot().find(document_->snapshot().activeId()); if (!layer || !editable(document_->snapshot(),*layer)||isArtboard(*layer)) return;
            for(const auto &item:document_->snapshot().layers)if(isArtboard(item)&&document_->snapshot().selectedLayers.contains(item.id()))return;
            startProperties_ = layer->properties;moveBaseline_=document_->snapshot();moveMaskOnly_=maskTarget&&!layer->mask.isNull()&&!layer->properties.value(s("mask")).toObject().value(s("linked")).toBool()&&!event->modifiers().testFlag(Qt::AltModifier);moveCopy_=event->modifiers().testFlag(Qt::AltModifier);moveCopied_=false;moveChanged_=false;moveSnapPlan_=snappingEnabled?planSnapping(*moveBaseline_,moveMaskOnly_):SnapPlan{};smartSnap_.reset();
        } else if (tool == s("brush") || tool == s("eraser")) {
            if(symmetryMode!=s("off")&&QLineF(viewTransform().map(pan_+activeSymmetryCenter()*zoom_),event->position()).length()<=10.){symmetryDragging_=true;dragging_=true;setCursor(Qt::SizeAllCursor);return;}
            document_->begin(tool == s("brush") ? QStringLiteral("画笔") : QStringLiteral("橡皮擦")); paintTo(point,event->timestamp());
        }
        else if (toneBrushTool()) { document_->begin(tool==s("dodge")?QStringLiteral("减淡"):tool==s("burn")?QStringLiteral("加深"):QStringLiteral("海绵")); toneBrushTo(point); }
        else if (smudgeTool()) { document_->begin(smudgeMode==s("blur")?QStringLiteral("局部模糊"):QStringLiteral("涂抹")); smudgeTo(point); }
        else return;
        dragging_ = true;if(tool==s("move")&&moveBaseline_){moveTranslation_=std::make_unique<TranslationPlan>(*moveBaseline_,moveMaskOnly_);prepareMoveScene();}
    } catch (const std::exception &e) { cancelRetouch();document_->cancel();dragging_=false;boardCreating_=false;boardDragId_.clear();boardDragKey_.clear();guideDragId_.clear();guideDragAxis_.clear();originDragging_=false;stroke_.reset();toneStroke_.reset();smudgeStroke_.reset();strokeLayer_.clear(); if (error) error(QString::fromUtf8(e.what())); }
}
void CanvasView::mouseMoveEvent(QMouseEvent *event) {
    if(!brushTabletDispatch_&&(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool())){if(brushPenDown_||event->source()!=Qt::MouseEventNotSynthesized){event->accept();return;}brushInputPen_=false;brushPressure_=1;brushTilt_={};}
    brushHover_=event->position();brushHoverVisible_=true;
    if(pendingMove_){pendingMove_->last=event->position();return;}
    if(viewRotating_){
        const QPointF c(width()/2.,height()/2.);
        const double current=std::atan2(event->position().y()-c.y(),event->position().x()-c.x())*180./3.14159265358979323846;
        double angle=viewRotateStartAngle_+(current-viewRotateStartPointer_);
        if(event->modifiers().testFlag(Qt::ShiftModifier))angle=std::round(angle/15.)*15.;
        setViewRotation(angle);event->accept();return;
    }
    if (panning_) {const auto delta=event->position()-last_;last_=event->position();translateCamera(delta);return;}
    if(colorSampleDragging()||colorPicking()||tool==s("eyedropper")||((tool==s("brush")||tool==s("eraser"))&&event->modifiers().testFlag(Qt::AltModifier))){requestColorSample(documentPoint(event->position()),colorSampleDragging());return;}
    if(!dragging_&&curveDraft_&&(tool==s("penControl")||tool==s("penInterpolate"))){updateCurveHover(documentPoint(event->position()),event->modifiers());return;}
    if(polygonSelecting_&&!dragging_){updateManualSelection(documentPoint(event->position()));return;}
    if (!dragging_) {if(retouchTool())try{updateRetouchPreview(documentPoint(event->position()));}catch(...){retouchPreview_=QImage();}updateCurveNodeHover(event->position());update();if(!spacePanning_){if(shapeCornerHit(event->position())>=0)setCursor(Qt::PointingHandCursor);else if(tool==s("move")||tool==s("text"))updateTransformCursor(event->position());else if(cursor().shape()==Qt::PointingHandCursor)unsetCursor();}return;}
    const auto point = documentPoint(event->position());
    try {
        if(deformationDragging_||pivotDragging_){deformationMove(point);}
        else if(guideDragging()){moveGuideGesture(event->position(),event->modifiers().testFlag(Qt::ShiftModifier));}
        else if(gradientDragging_){moveGradient(point,event->modifiers().testFlag(Qt::ShiftModifier));}
        else if(curveBoxSelecting_){last_=point;update();}
        else if(curveNodeDragging_){try{moveCurveNodes(snapCurvePoint(point,event->modifiers(),start_));}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}}
        else if(shapeCreating_){last_=point;update();}
        else if(radiusCorner_>=0){moveShapeRadius(point);}
        else if(transformGesture_){
            try{const auto candidate=freeTransform(*transformBaseline_,*transformGesture_,transformKey_,start_,point,event->modifiers().testFlag(Qt::AltModifier),event->modifiers().testFlag(Qt::ShiftModifier),(transformKey_==s("rotate")||event->modifiers().testFlag(Qt::AltModifier))?transformPivot_:std::optional<QPointF>{},transformMode);document_->preview([&](Snapshot &state){state=candidate;});notify();}
            catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}
        }
        else if(boardCreating_){last_=point;update();}
        else if(!boardDragKey_.isEmpty()&&boardDragKey_!=s("move")){
            const auto *source=moveBaseline_->find(boardDragId_);const auto p=source->properties,a=p.value(s("artboard")).toObject();const double x=p.value(s("x")).toDouble(),y=p.value(s("y")).toDouble(),w=a.value(s("width")).toDouble(),h=a.value(s("height")).toDouble(),dx=std::floor(point.x()-start_.x()+.5),dy=std::floor(point.y()-start_.y()+.5);double left=boardDragKey_.contains(QLatin1Char('w'))?std::min(x+dx,x+w-1):x,top=boardDragKey_.contains(QLatin1Char('n'))?std::min(y+dy,y+h-1):y,right=boardDragKey_.contains(QLatin1Char('e'))?std::max(x+1,x+w+dx):x+w,bottom=boardDragKey_.contains(QLatin1Char('s'))?std::max(y+1,y+h+dy):y+h;double width=std::min(16384.,right-left),height=std::min(16384.,bottom-top);if(event->modifiers().testFlag(Qt::ShiftModifier)){if(boardDragKey_==s("n")||boardDragKey_==s("s"))width=std::clamp(std::floor(height*w/h+.5),1.,16384.);else height=std::clamp(std::floor(width*h/w+.5),1.,16384.);if(boardDragKey_.contains(QLatin1Char('w')))left=x+w-width;if(boardDragKey_.contains(QLatin1Char('n')))top=y+h-height;}
            document_->preview([&](Snapshot &state){state=*moveBaseline_;auto *board=state.find(boardDragId_);board->properties[s("x")]=left;board->properties[s("y")]=top;auto size=a;size[s("width")]=width;size[s("height")]=height;board->properties[s("artboard")]=size;auto check=state;normalizeArtboards(check);});notify();
        }
        else if(textCreating_){last_=point;update();}
        else if(retouchTool()){retouchTo(point);}
        else if(manualSelectionTool()){updateManualSelection(point);}
        else if(tool==s("quickSelect")){if(selectionSeeds_.empty()||QLineF(selectionSeeds_.back(),point).length()>=std::max(2.,selectionDiameter/3.))selectionSeeds_.push_back(point);}
        else if(symmetryDragging_){symmetryCenter=point;update();}
        else if (tool == s("brush") || tool == s("eraser")) paintTo(point,event->timestamp());
        else if (toneBrushTool()) toneBrushTo(point);
        else if (smudgeTool()) smudgeTo(point);
        else if (tool == s("select")||tool==s("objectSelect")) { const auto &snap=document_->snapshot();auto pool=!snap.layers.empty()&&!snap.layers.front().pixels.isNull()?snap.layers.front().pixels.pool():std::make_shared<PagePool>();selection = selectionBaseline_.combined(Selection(QRectF(start_,selectionRatio>0?QPointF(point.x(),start_.y()+(point.y()<start_.y()?-1:1)*std::abs(point.x()-start_.x())/selectionRatio):point).normalized().toAlignedRect()),selectionGestureMode_,snap.size(),pool);update(); }
        else if(tool==s("measure")&&measureDragging_){
            QPointF endPt=point;
            if(event->modifiers().testFlag(Qt::ShiftModifier)){
                const double dx=point.x()-measureStart.x(),dy=point.y()-measureStart.y();
                const double len=std::hypot(dx,dy);
                const double snapped=std::round(std::atan2(dy,dx)/(3.14159265358979323846/4.))*(3.14159265358979323846/4.);
                endPt=QPointF(measureStart.x()+std::cos(snapped)*len,measureStart.y()+std::sin(snapped)*len);
            }
            measureEnd=endPt;update();if(changed)changed();
        }
        else if(tool==s("crop")){
            if(cropMode==s("straighten")&&straightenDragging_){straightenEnd_=point;update();}
            else if(cropMode==s("perspective")&&perspectiveHandle_>=0){perspectiveQuad[size_t(perspectiveHandle_)]=point;update();}
            else{cropRectangle=QRectF(start_,point).normalized().toAlignedRect();update();}
        }
        else if (tool == s("move")||boardDragKey_==s("move")) {
            if(boardDragKey_.isEmpty()&&!document_->inTransaction()){if(QLineF(start_,point).length()*zoom_<QApplication::startDragDistance())return;document_->begin(QStringLiteral("移动图层"));if(!moveScene_&&!moveSceneJob_)prepareMoveScene();}
            QPointF delta(std::floor(point.x()-start_.x()+.5),std::floor(point.y()-start_.y()+.5));if(moveCopy_&&!moveCopied_&&!delta.isNull()){Document copy(*moveBaseline_);applyLayerCommand(copy,s("duplicate"));*moveBaseline_=copy.snapshot();moveCopied_=true;moveTranslation_=std::make_unique<TranslationPlan>(*moveBaseline_,moveMaskOnly_);}
            if(snappingEnabled&&boardDragKey_.isEmpty()&&!event->modifiers().testFlag(Qt::ControlModifier)&&moveSnapPlan_.box){smartSnap_=snapBox(*moveSnapPlan_.box,moveSnapPlan_.targets,delta,6/zoom_,smartSnap_?&*smartSnap_:nullptr);delta=smartSnap_->delta;}else smartSnap_.reset();moveChanged_|=!delta.isNull();if(!moveTranslation_)moveTranslation_=std::make_unique<TranslationPlan>(*moveBaseline_,moveMaskOnly_);document_->preview([&](Snapshot &snapshot){snapshot=moveTranslation_->translated(delta);}); notify();
        }
    } catch (const std::exception &e) { cancelGesture(); if (error) error(QString::fromUtf8(e.what())); }
}
void CanvasView::mouseReleaseEvent(QMouseEvent *event) {
    if(!brushTabletDispatch_&&(tool==s("brush")||tool==s("eraser")||retouchTool()||toneBrushTool()||smudgeTool())){if(brushPenDown_||event->source()!=Qt::MouseEventNotSynthesized){event->accept();return;}brushInputPen_=false;brushPressure_=1;brushTilt_={};}
    brushHover_=event->position();brushHoverVisible_=true;
    if(pendingMove_&&event->button()==Qt::LeftButton){pendingMove_->last=event->position();pendingMove_->released=true;return;}
    const auto restore=qScopeGuard([self=QPointer<CanvasView>(this)]{if(self)self->completeToolShortcut();});
    if(colorSampleDragging()&&event->button()==Qt::LeftButton){requestColorSample(documentPoint(event->position()),true,true);return;}
    if(viewRotating_&&event->button()==Qt::LeftButton){viewRotating_=false;if(rotateKeyHeld_)setCursor(Qt::OpenHandCursor);else unsetCursor();event->accept();return;}
    if (panning_) {translateCamera(event->position()-last_);last_=event->position();panning_=false;if(spacePanning_||tool==s("hand"))setCursor(Qt::OpenHandCursor);else unsetCursor();refreshPreview();return;}
    if (!dragging_ || event->button() != Qt::LeftButton) return;
    if(!brushTabletDispatch_||brushReleaseSample_)mouseMoveEvent(event);
    const auto finishPoint=brushTabletDispatch_&&!brushReleaseSample_?last_:documentPoint(event->position());
    if(stroke_)try{document_->preview([&](Snapshot &snapshot){if(auto *layer=snapshot.find(strokeLayer_))stroke_->finish(strokeMask_?layer->mask:layer->pixels,finishPoint,brushPressure_,brushInputPen_);});}catch(const std::exception &e){cancelGesture();if(error)error(QString::fromUtf8(e.what()));return;}
    dragging_ = false;brushSprayTimer_.stop();
    if(symmetryDragging_){symmetryDragging_=false;dragging_=false;unsetCursor();notify();return;}
    if(straightenDragging_){
        straightenDragging_=false;
        const double len=QLineF(straightenStart_,straightenEnd_).length();
        const double deg=computeStraightenAngle(straightenStart_,straightenEnd_);
        update();
        if(len>=8.&&std::abs(deg)>=0.05&&straightenRequested)straightenRequested(deg);
        return;
    }
    if(perspectiveHandle_>=0){perspectiveHandle_=-1;update();return;}
    if(measureDragging_){measureDragging_=false;update();if(changed)changed();return;}
    if(deformationDragging_||pivotDragging_){deformationDragging_=pivotDragging_=false;notify();return;}
    if(retouchTool()){finishRetouch();notify();return;}
    if(manualSelectionTool()){if(!polygonSelecting_)finishManualSelection();return;}
    if(tool==s("select")){finishPixelSelection();return;}
    if(tool==s("objectSelect")){const auto area=QRectF(start_,documentPoint(event->position())).normalized().toAlignedRect();selection=selectionBaseline_;notify();if(area.width()>1&&area.height()>1&&objectSelectionRequested)objectSelectionRequested(area,selectionGestureMode_);return;}
    if(gradientDragging_){try{finishGradient();}catch(const std::exception &e){cancelGesture();if(error)error(QString::fromUtf8(e.what()));}return;}
    if(curveBoxSelecting_){curveBoxSelecting_=false;const auto *layer=document_->snapshot().find(document_->snapshot().activeId());if(layer){const auto area=QRectF(start_,last_).normalized();const auto points=layer->properties.value(s("shape")).toObject().value(s("points")).toArray();for(int i=0;i<points.size();++i){const auto p=points[i].toObject();if(area.contains(layerTransform(layer->properties).map(QPointF(p.value(s("x")).toDouble(),p.value(s("y")).toDouble()))))curveSelected_.insert(i);}}notify();return;}
    if(curveNodeDragging_){document_->commit();curveNodeDragging_=false;curveBaseline_.reset();notify();return;}
    if(shapeCreating_){shapeCreating_=false;try{if(QLineF(start_,last_).length()>1){if(maskTarget)finishShapeMask();else{document_->edit(QStringLiteral("绘制形状"),[&](Snapshot &state){const auto id=createShape(state,tool,start_,last_,color.name(),opacity);auto *layer=state.find(id);if(prepareLayer)layer->properties=prepareLayer(layer->properties);if(foregroundRevision_>shapeForegroundRevision_){auto shape=layer->properties.value(s("shape")).toObject();if(tool==s("line"))shape[s("stroke")]=color.name();else if(shape.value(s("fill"))!=s("none")&&!shape.contains(s("paint")))shape[s("fill")]=color.name();layer->properties[s("shape")]=shape;}validateMetadata(ProjectStore::metadata(state));});shapeForegroundRevision_=foregroundRevision_;}}}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}notify();return;}
    if(radiusCorner_>=0){document_->commit();radiusCorner_=-1;radiusBaseline_.reset();notify();return;}
    if(transformGesture_){if(!transformSession_)document_->commit();transformGesture_.reset();transformBaseline_.reset();transformKey_.clear();notify();return;}
    if(guideDragging()){try{if(!originDragging_&&!rect().contains(event->position().toPoint()))document_->preview([&](Snapshot &state){deleteGuide(state,guideDragId_);});document_->commit();}catch(const std::exception &e){document_->cancel();if(error)error(QString::fromUtf8(e.what()));}guideDragId_.clear();guideDragAxis_.clear();originDragging_=false;notify();return;}
    if(boardCreating_){boardCreating_=false;const auto area=QRectF(start_,documentPoint(event->position())).normalized().toAlignedRect();try{if(area.width()>=2&&area.height()>=2)createBoard(area,artboardBackground);}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}notify();return;}
    if(tool==s("quickSelect")){try{finishColorSelection();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}return;}
    if(textCreating_){textCreating_=false;const auto area=QRectF(start_,documentPoint(event->position())).normalized();try{textAt(area.topLeft(),{},area.width()>=5&&area.height()>=5?area.size():QSizeF());}catch(const std::exception &e){document_->cancel();if(error)error(QString::fromUtf8(e.what()));}return;}
    try{if(document_->inTransaction()&&!transformSession_){QPointF shifted;if(moveBaseline_&&!moveMaskOnly_){auto selected=moveBaseline_->selectedLayers;if(!selected.contains(moveBaseline_->activeId()))selected={moveBaseline_->activeId()};const bool movingBoard=std::any_of(moveBaseline_->layers.begin(),moveBaseline_->layers.end(),[&](const Layer &layer){return isArtboard(layer)&&selected.contains(layer.id());});if((moveChanged_&&movingBoard)||(!boardDragKey_.isEmpty()&&boardDragKey_!=s("move")))document_->preview([&](Snapshot &state){shifted=normalizeArtboards(state);});}document_->commit();shiftDocumentCoordinates(shifted);}}catch(const std::exception &e){document_->cancel();if(error)error(QString::fromUtf8(e.what()));}finishMoveScene();stroke_.reset();toneStroke_.reset();smudgeStroke_.reset();strokeLayer_.clear();moveBaseline_.reset();moveTranslation_.reset();boardDragId_.clear();boardDragKey_.clear();smartSnap_.reset();sourceSettleTimer_.start();notify();
}
void CanvasView::tabletEvent(QTabletEvent *event){
    if(tool!=s("brush")&&tool!=s("eraser")&&!retouchTool()&&!toneBrushTool()&&!smudgeTool()){QWidget::tabletEvent(event);return;}
    if((event->type()==QEvent::TabletPress||event->type()==QEvent::TabletRelease)&&event->button()!=Qt::LeftButton){event->ignore();return;}
    if(event->type()==QEvent::TabletMove&&!brushPenDown_){brushHover_=event->position();brushHoverVisible_=true;update();event->accept();return;}
    if(event->type()==QEvent::TabletPress)brushPenProfile_=calibratedBrush?calibratedBrush(brushProfile,event->pointingDevice()):brushProfile;
    brushReleaseSample_=event->type()==QEvent::TabletRelease&&event->pressure()>0;
    brushTabletDispatch_=true;brushInputPen_=true;brushTilt_={event->xTilt()/90.,event->yTilt()/90.};if(event->type()!=QEvent::TabletRelease||event->pressure()>0)brushPressure_=event->pressure();
    const auto type=event->type()==QEvent::TabletPress?QEvent::MouseButtonPress:event->type()==QEvent::TabletRelease?QEvent::MouseButtonRelease:QEvent::MouseMove;
    QMouseEvent mouse(type,event->position(),event->globalPosition(),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,event->modifiers());mouse.setTimestamp(event->timestamp());
    if(type==QEvent::MouseButtonPress){brushPenDown_=true;mousePressEvent(&mouse);}else if(type==QEvent::MouseButtonRelease){mouseReleaseEvent(&mouse);brushPenDown_=false;}else mouseMoveEvent(&mouse);brushTabletDispatch_=false;event->accept();
}
void CanvasView::wheelEvent(QWheelEvent *event) {
    sourceSettleTimer_.start();interactionSettleTimer_.start();
    if(event->modifiers().testFlag(Qt::AltModifier)){
        // Windows can report Alt + vertical wheel on the horizontal axis.
        const auto movement=event->pixelDelta().isNull()?event->angleDelta():event->pixelDelta();
        const double delta=movement.y()!=0?movement.y():movement.x();
        setZoom((cameraTarget_?cameraTarget_->zoom:zoom_)*std::pow(wheelZoomStep,delta/120.),event->position());
    }else{
        QPointF distance=event->pixelDelta().isNull()?QPointF(event->angleDelta())/120.*60.:QPointF(event->pixelDelta());
        if(event->modifiers().testFlag(Qt::ShiftModifier)&&distance.x()==0)distance={distance.y(),0};
        translateCamera(distance);
    }
    if(curveDraft_)updateCurveHover(documentPoint(event->position()),event->modifiers());
    event->accept();
}
void CanvasView::setZoom(double scale,QPointF anchor){
    if(viewTransformed())anchor=viewTransform().inverted().map(anchor);
    sourceSettleTimer_.start();interactionSettleTimer_.start();const auto base=cameraTarget_.value_or(CameraTarget{zoom_,pan_});const auto point=(anchor-base.pan)/base.zoom;scale=std::clamp(scale,.01,32.);const auto pan=anchor-point*scale;
    if((scheduler&&managedPreviewNeeded()&&!zoomPresentation_)||(zoomPresentation_&&(!effectsVisual_||*effectsVisual_!=document_->visualRevision()))){requestSharpCamera(scale,pan);update();return;}
    cancelSharpCamera();zoom_=scale;pan_=pan;syncTextEditor();refreshPreview();if(viewportChanged)viewportChanged();
}

void CanvasView::cancelGesture() { transformSession_=false;transformSelectionOnly_=false;deformationDragging_=pivotDragging_=false;deformationControls_.clear();deformationSource_.reset();deformationFrame_.reset();transformPivot_.reset();transformMode=s("free"); cancelRetouch(); if(selectionCommitPending_||(dragging_&&manualSelectionTool())||polygonSelecting_)selection=selectionBaseline_;polygonSelecting_=false;selectionVertices_.clear();selectionPaint_=QPainterPath(); brushSprayTimer_.stop();brushPenDown_=false; propertyInteraction_=false;cancelMoveScene();cancelSharpCamera();cancelColorSample(); gradientDragging_=false;gradientBaseline_.reset(); curveBoxSelecting_=false;curveNodeHover_=-1;curveInsert=false;curveHover_.reset();curveHoverClosing_=false;curveDraft_.reset();curveExisting_.clear();curveNodeDragging_=false;curveBaseline_.reset();shapeCreating_=false;radiusCorner_=-1;radiusBaseline_.reset();transformGesture_.reset();transformBaseline_.reset();transformKey_.clear();boardCreating_=false;boardDragId_.clear();boardDragKey_.clear();guideDragId_.clear();guideDragAxis_.clear();originDragging_=false;cancelSelection();if(dragging_&&(tool==s("select")||tool==s("objectSelect")))selection=selectionBaseline_;if(dragging_&&tool==s("crop"))cropRectangle=cropBaseline_;straightenDragging_=false;perspectiveHandle_=-1;perspectiveActive=false;dragging_ = panning_ = textCreating_ = symmetryDragging_ = false;stroke_.reset();toneStroke_.reset();smudgeStroke_.reset();strokeLayer_.clear();moveBaseline_.reset();moveTranslation_.reset();smartSnap_.reset(); document_->cancel(); finishText(false); completeToolShortcut();notify(); }
static QString shortcutTool(const QKeyEvent *event){
    if(event->modifiers()==Qt::ShiftModifier){if(event->key()==Qt::Key_P)return s("penInterpolate");if(event->key()==Qt::Key_V)return s("move");if(event->key()==Qt::Key_U)return s("rect");if(event->key()==Qt::Key_M)return s("select");if(event->key()==Qt::Key_L)return s("lasso");if(event->key()==Qt::Key_W)return s("objectSelect");if(event->key()==Qt::Key_J)return s("spotHeal");if(event->key()==Qt::Key_K)return s("dodge");return {};}
    if(event->modifiers()!=Qt::NoModifier)return {};
    switch(event->key()){case Qt::Key_L:return s("lasso");case Qt::Key_J:return s("spotHeal");case Qt::Key_K:return s("dodge");case Qt::Key_N:return s("smudge");case Qt::Key_S:return s("clone");case Qt::Key_V:return s("move");case Qt::Key_B:return s("brush");case Qt::Key_E:return s("eraser");case Qt::Key_T:return s("text");case Qt::Key_U:return s("rect");case Qt::Key_O:return s("ellipse");case Qt::Key_M:return s("select");case Qt::Key_C:return s("crop");case Qt::Key_G:return s("gradient");case Qt::Key_P:return s("penInterpolate");case Qt::Key_W:return s("objectSelect");case Qt::Key_I:return s("eyedropper");case Qt::Key_H:return s("hand");default:return {};}
}
QString CanvasView::toolShortcutTarget(int key,bool cycle)const{
    const QHash<int,QStringList> groups{{Qt::Key_M,{s("select"),s("ellipseSelect")}},{Qt::Key_L,{s("lasso"),s("polygonLasso"),s("selectionBrush")}},{Qt::Key_W,{s("objectSelect"),s("quickSelect"),s("wand")}},{Qt::Key_J,{s("spotHeal"),s("heal")}},{Qt::Key_K,{s("dodge"),s("burn"),s("sponge")}},{Qt::Key_I,{s("eyedropper"),s("measure")}}};if(groups.contains(key)){const auto list=groups.value(key);return cycle?list[(list.indexOf(tool)+1)%list.size()]:preferredToolGroups.value(key,list.first());}

    if(key==Qt::Key_P)return cycle?(tool==s("penControl")?s("penInterpolate"):s("penControl")):preferredPenTool;
    if(key==Qt::Key_V)return cycle?(tool==s("artboard")?s("move"):s("artboard")):s("move");
    if(key==Qt::Key_U){if(!cycle)return s("rect");const QStringList shapes{s("rect"),s("ellipse"),s("triangle"),s("polygon"),s("line")};return shapes[(shapes.indexOf(tool)+1)%shapes.size()];}return {};
}
bool CanvasView::event(QEvent *event){
    if(event->type()==QEvent::Leave){brushHoverVisible_=false;update();}
    if(event->type()==QEvent::Leave&&curveNodeHover_>=0){curveNodeHover_=-1;update();}if(event->type()==QEvent::Leave&&curveHover_){curveHover_.reset();curveHoverClosing_=false;update();}
    if(event->type()==QEvent::ShortcutOverride&&!textEditor_){const auto *key=static_cast<QKeyEvent *>(event);if(!shortcutTool(key).isEmpty()||(key->modifiers()==Qt::NoModifier&&(key->key()==Qt::Key_X||key->key()==Qt::Key_D||key->key()==Qt::Key_R||((polygonSelecting_||curveDraft_)&&key->key()==Qt::Key_Backspace)))){event->accept();return true;}}return QWidget::event(event);
}
void CanvasView::releaseToolShortcut(bool force){
    if(!toolShortcut_)return;const auto press=*toolShortcut_;toolShortcut_.reset();if((force||press.elapsed.elapsed()>=250)&&tool==press.target){pendingToolRestore_=qMakePair(press.previous,press.target);completeToolShortcut();}
}
void CanvasView::completeToolShortcut(){
    if(!pendingToolRestore_||dragging_||panning_||textEditor_||colorSampleDragging())return;const auto restore=*pendingToolRestore_;pendingToolRestore_.reset();if(tool==restore.second)changeTool(restore.first);
}
void CanvasView::keyPressEvent(QKeyEvent *event) {
    if(transformSession_&&event->key()==Qt::Key_Escape){cancelGesture();notify();return;}
    if(transformSession_&&(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter)){finishTransformSession();return;}

    if(polygonSelecting_){if(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter){finishManualSelection();return;}if(event->key()==Qt::Key_Backspace){if(selectionVertices_.size()>1)selectionVertices_.removeLast();updateManualSelection(selectionVertices_.last());return;}}
    if(event->key()==Qt::Key_Escape&&(polygonSelecting_||(dragging_&&manualSelectionTool()))){cancelGesture();return;}

    if(event->key()==Qt::Key_Q&&event->modifiers()==Qt::NoModifier){toggleQuickMask();return;}
    if(event->key()==Qt::Key_R&&event->modifiers()==Qt::NoModifier&&!textEditor_&&!dragging_&&!panning_){if(!event->isAutoRepeat()){rotateKeyHeld_=true;setCursor(Qt::OpenHandCursor);}event->accept();return;}
    if(event->key()==Qt::Key_Space){spacePanning_=true;setCursor(Qt::OpenHandCursor);event->accept();return;}
    if (event->key() == Qt::Key_Escape) {if(colorSampleDragging()||colorPicking()){cancelColorSample();return;}if(selectionBusy()){cancelGesture();return;}if(!dragging_&&selection.isEmpty()&&viewTransformed()){resetViewOrientation();return;}cancelGesture();setSelection({});return; }
    if(tool==s("penControl")||tool==s("penInterpolate")){try{if(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter){finishCurve();return;}if(event->key()==Qt::Key_Backspace){if(curveDraft_)undoCurvePoint();else deleteCurvePoints();return;}if(event->key()==Qt::Key_Delete){deleteCurvePoints();return;}}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));return;}}
    if(dragging_||panning_){event->accept();return;}
    if(event->modifiers()==Qt::NoModifier&&(event->key()==Qt::Key_X||event->key()==Qt::Key_D)){if(event->key()==Qt::Key_X)setToolColors(backgroundColor,color);else setToolColors(Qt::black,Qt::white);event->accept();return;}
    if(auto target=shortcutTool(event);!target.isEmpty()){
        if(event->key()==Qt::Key_P||event->key()==Qt::Key_V||event->key()==Qt::Key_U||event->key()==Qt::Key_M||event->key()==Qt::Key_L||event->key()==Qt::Key_W||event->key()==Qt::Key_J||event->key()==Qt::Key_K){const bool cycle=event->modifiers()==Qt::ShiftModifier;target=toolShortcutTarget(event->key(),cycle);if(cycle){if(!event->isAutoRepeat())changeTool(target);event->accept();return;}}
        if(!event->isAutoRepeat()){releaseToolShortcut();if(target!=tool){ToolShortcutPress press{event->key(),tool,target,{}};changeTool(target);press.elapsed.start();toolShortcut_=std::move(press);}}event->accept();return;
    }
    if(event->modifiers().testFlag(Qt::ControlModifier)||event->modifiers().testFlag(Qt::AltModifier)||event->modifiers().testFlag(Qt::MetaModifier)){QWidget::keyPressEvent(event);return;}
    if(tool==s("crop")&&(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter)){commitCropTool();return;}
    if((QStringList{s("brush"),s("eraser")}.contains(tool)||retouchTool()||toneBrushTool()||smudgeTool())&&(event->key()==Qt::Key_BracketLeft||event->key()==Qt::Key_BracketRight||event->text()==QStringLiteral("【")||event->text()==QStringLiteral("】"))){const double step=diameter<10?1:diameter<100?5:diameter<200?10:25;const bool decrease=event->key()==Qt::Key_BracketLeft||event->text()==QStringLiteral("【");diameter=std::clamp(diameter+(decrease?-step:step),1.,tool==s("spotHeal")?512.:1000.);notify();update();event->accept();return;}
    if((tool==s("penControl")||tool==s("penInterpolate"))&&!curveSelected_.isEmpty()&&(event->key()==Qt::Key_Left||event->key()==Qt::Key_Right||event->key()==Qt::Key_Up||event->key()==Qt::Key_Down)){const double step=event->modifiers().testFlag(Qt::ShiftModifier)?10:1;try{moveSelectedCurvePoints({event->key()==Qt::Key_Left?-step:event->key()==Qt::Key_Right?step:0,event->key()==Qt::Key_Up?-step:event->key()==Qt::Key_Down?step:0});}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}event->accept();return;}
    if(event->key()==Qt::Key_Left||event->key()==Qt::Key_Right||event->key()==Qt::Key_Up||event->key()==Qt::Key_Down){const double step=event->modifiers().testFlag(Qt::ShiftModifier)?10:1;const QPointF delta(event->key()==Qt::Key_Left?-step:event->key()==Qt::Key_Right?step:0,event->key()==Qt::Key_Up?-step:event->key()==Qt::Key_Down?step:0);try{const auto *layer=document_->snapshot().find(document_->snapshot().activeId());const bool maskOnly=maskTarget&&layer&&!layer->mask.isNull()&&!layer->properties.value(s("mask")).toObject().value(s("linked")).toBool(true);document_->edit(QStringLiteral("微调图层位置"),[&](Snapshot &state){translateSelection(state,delta,maskOnly);});notify();}catch(const std::exception &e){if(error)error(QString::fromUtf8(e.what()));}event->accept();return;}
    QWidget::keyPressEvent(event);
}
void CanvasView::keyReleaseEvent(QKeyEvent *event){if(toolShortcut_&&toolShortcut_->key==event->key()){if(!event->isAutoRepeat())releaseToolShortcut();event->accept();return;}if(event->key()==Qt::Key_R){if(!event->isAutoRepeat()){rotateKeyHeld_=false;if(!viewRotating_)unsetCursor();}event->accept();return;}if(event->key()==Qt::Key_Space){if(!event->isAutoRepeat()){spacePanning_=false;unsetCursor();}event->accept();return;}QWidget::keyReleaseEvent(event);}
void CanvasView::focusOutEvent(QFocusEvent *event) {
    if(colorSampleDragging()||colorPicking())cancelColorSample();
    pendingMove_.reset();spacePanning_=false;rotateKeyHeld_=false;viewRotating_=false;unsetCursor();if ((dragging_||panning_) && !textEditor_) cancelGesture();releaseToolShortcut(event->reason()==Qt::ActiveWindowFocusReason);completeToolShortcut();QWidget::focusOutEvent(event);
}
}
