#pragma once
#include "domain/document.h"
#include "domain/snapping.h"
#include "domain/free-transform.h"
#include "raster/brush-stroke.h"
#include "raster/tone-brush.h"
#include "jobs/scheduler.h"
#include "render/color-sampler.h"
#include <QPointer>
#include <QPlainTextEdit>
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>
#include <array>
#include <QCache>

namespace compositor {
class TranslationPlan;
class CanvasSurface;
class CanvasTextSurface;
class RetouchSampler;
class CanvasView : public QWidget {
public:
    double wheelZoomStep=1.08;
    explicit CanvasView(std::shared_ptr<Document> document, QWidget *parent = nullptr);
    ~CanvasView() override;
    bool releaseGpuCache();
    void update();
    std::shared_ptr<Document> document() const { return document_; }
    QString tool = QStringLiteral("move");
    QString preferredPenTool=QStringLiteral("penInterpolate");
    QString toolShortcutTarget(int key,bool cycle=false)const;
    QColor color = Qt::black;
    QColor backgroundColor=Qt::white;
    void setToolColors(QColor foreground,QColor background,bool remember=true);
    int sampleSize=1;
    QString sampleScope=QStringLiteral("visible");
    bool sampleFeedback=true;
    ColorSample lastColorSample;
    std::function<void()> sampleChanged;
    void beginColorPick(std::function<void(QColor)> completion);
    void cancelColorSample(bool restore=true);
    bool colorSampleDragging()const;
    bool colorPicking()const;
    void requestColorSample(QPointF point,bool apply=false,bool finish=false);
    void startColorSample(QPointF point,bool background);
    double diameter = 20, hardness = 1, opacity = 1;
    QString toneRange=QStringLiteral("midtones");
    QString spongeMode=QStringLiteral("saturate");
    double toneExposure=0.5;
    bool toneBrushTool()const{return tool==QStringLiteral("dodge")||tool==QStringLiteral("burn")||tool==QStringLiteral("sponge");}
    QString smudgeMode=QStringLiteral("smudge");
    double smudgeStrength=0.5;
    bool smudgeTool()const{return tool==QStringLiteral("smudge");}
    QString symmetryMode=QStringLiteral("off"); // off, vertical, horizontal, dual, radial
    int symmetrySegments=6;
    std::optional<QPointF> symmetryCenter;
    QPointF activeSymmetryCenter()const;
    BrushProfile brushProfile;
    std::function<BrushProfile(const BrushProfile &,const QPointingDevice *)> calibratedBrush;
    bool maskTarget = false;
    bool setMaskTarget(bool enabled,bool notifyChange=true);
    void syncMaskTarget();
    QPair<QColor,QColor> persistentToolColors()const;
    bool snappingEnabled=true;
    bool showTransform=true;
    bool autoSelect=false;
    QString autoSelectMode=QStringLiteral("layer");
    QColor workspaceBackground=QColor(QStringLiteral("#262626"));
    int checkerSize=16;
    QSize artboardDraft{1280,800};
    QString artboardBackground=QStringLiteral("#ffffff");
    void newArtboard(const QString &direction={},bool copy=false);
    void resizeActiveArtboard(QSize size);
    void shiftDocumentCoordinates(QPointF delta);
    int curveDegree=3;
    QString curveStyle=QStringLiteral("solid");
    bool curveInsert=false;
    bool curveSnapping=true,curveReference=true;
    double curveDistance=0;
    bool curveDrawing()const{return curveDraft_.has_value();}
    void changeTool(const QString &next);
    std::optional<QPointF> selectedCurvePoint()const;
    void moveSelectedCurvePoints(QPointF delta);
    void addCurveCoordinate(QPointF point);
    void finishCurve(bool closed=false);
    QJsonObject curveToolSettings(bool fresh=false)const;
    void setCurveOption(const QString &key,const QJsonValue &value);
    std::function<void(const QJsonObject &)> curveDefaultsChanged;
    void undoCurvePoint();
    void deleteCurvePoints();
    void continueCurve(bool fromStart=false);
    QJsonObject gradientDefaults;
    QString gradientColorSource=QStringLiteral("custom");
    double gradientOpacity=1;
    bool gradientForceNew=false;
    QJsonObject currentGradient()const;
    double currentGradientOpacity()const;
    void applyGradientSettings(QJsonObject gradient,double alpha);
    void beginTransformSession();
    void setTransformMode(const QString &mode);
    void finishTransformSession();
    void beginSelectionTransform();
    void applyTransformValues(double x,double y,double width,double height,double angle);
    bool deformationPress(QPointF screen);
    void deformationMove(QPointF point);
    void previewDeformation(bool final=false);
    void paintDeformation(QPainter &painter);
    QString transformMode=QStringLiteral("free");
    bool transformSelectionOnly_=false,deformationDragging_=false,pivotDragging_=false,finalizingDeformation_=false;
    std::optional<QPointF> transformPivot_;
    int deformationHandle_=-1;
    QPolygonF deformationControls_,deformationDragControls_;
    std::optional<Snapshot> deformationSource_;
    std::optional<TransformFrame> deformationFrame_;
    Selection transformSelectionBaseline_;

    bool transformSession_=false;
    void pumpRetouch();
    void finishRetouch();
    struct RetouchEvent {int type;QPointF point;double pressure;Qt::KeyboardModifiers modifiers;};
    QList<RetouchEvent> retouchDeferredEvents_;
    bool retouchDeferred_=false;
    void cancelRetouch();
    quint64 retouchJob_=0,retouchSerial_=0,retouchHoverJob_=0,retouchHoverSerial_=0;
    bool retouchFinish_=false;
    QString deferredRetouchTool_;
    bool finishingRetouch()const{return retouchBaseline_.has_value()&&retouchFinish_;}
    QList<QPair<QPointF,double>> retouchQueue_;
    bool retouchTool()const;
    bool retouchPress(QPointF point,Qt::KeyboardModifiers modifiers);
    void retouchTo(QPointF point);
    QImage sampleRetouch(QRect bounds);
    void updateRetouchPreview(QPointF point);
    QImage retouchSampleCache_,retouchPreview_;
    QRect retouchSampleBounds_;
    QElapsedTimer retouchPreviewClock_;

    bool retouchAligned=true,retouchNewLayer=true;
    QString retouchScope=QStringLiteral("below");
    std::optional<QPointF> retouchSource_,retouchOffset_;
    std::optional<Snapshot> retouchBaseline_;
    std::shared_ptr<RetouchSampler> retouchSampler_;
    QString retouchLayer_;
    QPointF retouchLast_;
    bool manualSelectionTool()const;
    bool selectionPress(QPointF point,Qt::KeyboardModifiers modifiers);
    void updateManualSelection(QPointF point);
    void finishManualSelection();
    void modifySelection(const QString &operation,int radius=1,bool record=true);
    void loadLayerSelection(const QString &layerId,bool fromMask=false,const QString &mode=QStringLiteral("replace"));
    void selectColorRange(const ColorRangeOptions &options);
    QPolygonF selectionVertices_;
    QPainterPath selectionPaint_;
    bool polygonSelecting_=false;
    Selection &selection;
    double selectionRatio=0,selectionHardness=.8,selectionOpacity=1;
    QHash<int,QString> preferredToolGroups;
    int selectionFeather=0;
    bool quickMask=false;
    QString quickMaskTool;
    void toggleQuickMask();
    bool aiRegionOverlay=false;
    QString aiRegionPrevTool_,aiRegionPrevSelectionMode_;
    bool aiRegionPaintMode()const{return aiRegionOverlay;}
    void setAiRegionPaintMode(bool enabled);
    void finishPixelSelection();

    QString selectionMode=QStringLiteral("replace");
    QString cropMode=QStringLiteral("normal");
    QRect cropRectangle;
    std::array<QPointF,4> perspectiveQuad{};
    bool perspectiveActive=false;
    std::function<void(QRect)> cropRequested;
    std::function<void(double)> straightenRequested;
    std::function<void(std::array<QPointF,4>)> perspectiveCropRequested;
    void setCropMode(const QString &mode);
    void commitCropTool();
    bool measureActive=false;
    QPointF measureStart,measureEnd;
    void clearMeasurement();
    QList<QPointF> colorSamplers;
    QList<QPointF> sampledPins_;
    quint64 sampledVisual_=0,pinJob_=0,pinSerial_=0;
    int sampledSize_=0;
    QList<QColor> sampledColors_;
    bool addColorSampler(QPointF docPoint);
    void clearColorSamplers();
    std::function<void(QRect,QString)> objectSelectionRequested;
    int selectionTolerance=32,selectionDiameter=30;
    bool selectionContiguous=true,selectionAllLayers=false;
    QPointer<Scheduler> scheduler;
    bool selectionBusy()const{return selectionJob_!=0;}
    void cancelSelection();
    void setSelection(Selection next);
    quint64 selectionRevision()const{return selectionSerial_;}
    std::function<void()> changed;
    std::function<void()> viewportChanged;
    std::function<void(QColor)> colorChosen;
    std::function<void(QColor,QColor)> toolColorsCommitted;
    void restoreToolColors(QColor foreground,QColor background);
    void updateTransformCursor(QPointF screen);
    std::function<QJsonObject(QJsonObject)> prepareLayer,prepareCurve;
    std::function<void(const QString &)> error;
    void fit();
    void actualSize();
    void cancelGesture();
    void finishText(bool commit);
    QPlainTextEdit *textEditor()const{return textEditor_;}
    QTransform textEditorTransform()const;
    double zoom() const { return zoom_; }
    void primeViewport();
    void setZoom(double scale,QPointF anchor);
    QRectF visibleDocumentRectF()const;
    void centerDocumentPoint(QPointF documentPoint);
    bool gridVisible=false;
    int gridSpacing=64;
    int gridSubdivisions=4;
    double viewRotation()const{return viewRotation_;}
    bool viewFlipped()const{return viewFlipped_;}
    bool viewTransformed()const{return viewFlipped_||std::abs(viewRotation_)>1e-6;}
    QTransform viewTransform()const;
    void setViewRotation(double degrees);
    void setViewFlipped(bool flipped);
    void resetViewOrientation();
    QString renderBackend() const;
    bool effectsReady()const;
    bool interacting()const{return document_->inTransaction()||dragging_||panning_||interactionSettleTimer_.isActive()||cameraJob_||cameraTarget_.has_value();}
    bool transformControlsVisible()const;
    void refreshPreview();
    void setPropertyInteraction(bool active,const QString &path);
    QRect effectsCachedRegion()const{return effectsRegion_;}
    QImage contentPreview(QRect rectangle,double scale=1);
    QPointF documentPoint(QPointF screen) const;
protected:
    bool event(QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void tabletEvent(QTabletEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    struct ColorSampling;
    std::shared_ptr<ColorSampling> colorSampling_;
    void pumpColorSample();
    friend class CanvasSurface;
    CanvasSurface *surface_=nullptr;
    QTimer surfaceResizeTimer_,interactionSettleTimer_,sourceSettleTimer_;
    quint64 hiddenTransformSelection_=0;
    QString hiddenTransformId_;
    bool transformDismissed_=false;
    bool straightenDragging_=false;
    QPointF straightenStart_,straightenEnd_;
    int perspectiveHandle_=-1;
    bool measureDragging_=false;
    void paintCanvas(QPainter &painter,bool content=true,bool overlays=true);
    std::unique_ptr<TranslationPlan> moveTranslation_;
    struct MoveScene;
    std::shared_ptr<MoveScene> moveScene_;
    bool propertyInteraction_=false;
    quint64 moveSceneJob_=0,moveSceneSerial_=0;
    void prepareMoveScene();
    void cancelMoveScene(bool discard=true);
    void finishMoveScene();
    bool moveSceneValid()const;
    bool paintMoveScene(QPainter &painter);
    struct FramePreview;
    std::array<std::shared_ptr<FramePreview>,2> framePreviews_;
    QRect visibleDocumentRegion()const;
    void cancelFramePreviews();
    void requestFramePreview(int index,QRect rectangle,double scale);
    bool framePreviewReady(int index,QRect rectangle,double scale)const;
    bool managedPreviewNeeded()const;
    void requestEffects(QRect rectangle={},double scale=0);
    QRect requiredEffectsRegion(QRect rectangle={},double scale=0)const;
    bool effectsRegionReady(QRect rectangle,double scale=0)const;
    QImage cachedEffectsPreview(QRect rectangle,double scale)const;
    void cancelEffects();
    struct ZoomPresentation;
    std::shared_ptr<ZoomPresentation> zoomPresentation_;
    QCache<quint64,QImage> zoomTiles_{64*1024*1024};
    void paintZoomPresentation(QPainter &painter);
    void paintSharpCamera(QPainter &painter);
    struct PendingMove {QPointF start,last;Qt::KeyboardModifiers modifiers;bool released=false;};
    std::optional<PendingMove> pendingMove_;
    void replayPendingMove();
    bool beginCurveEdit(QPointF screen);
    void updateCurveNodeHover(QPointF screen);
    int curveNodeHover_=-1;
    struct CameraTarget {double zoom;QPointF pan;};
    std::optional<CameraTarget> cameraTarget_;
    std::optional<CameraTarget> retainedSharpCamera_;
    Scheduler cameraJobs_{nullptr,1};
    quint64 cameraJob_=0,cameraSerial_=0;
    void requestSharpCamera(double zoom,QPointF pan);
    void translateCamera(QPointF delta);
    void cancelSharpCamera(bool applyTarget=false);
    std::shared_ptr<struct ViewportRenderCache> viewportRenderCache_;
    QImage sharpCameraPixels_;
    QRect sharpCameraRectangle_;
    double sharpCameraScale_=0;
    std::optional<quint64> sharpCameraVisual_;
    struct SourceHistory {QByteArray key;Snapshot snapshot;TiledImage pixels;};
    std::vector<SourceHistory> sourceHistory_;
    std::optional<Snapshot> effectsSnapshot_;
    QHash<QString,QPair<TiledImage,QRect>> sourceLayerSurfaces_;
    TiledImage effectsCache_;
    QRect effectsRegion_,effectsRequestedRegion_;
    std::optional<quint64> effectsVisual_,effectsRequested_;
    quint64 effectsJob_=0,effectsSerial_=0;
    QString effectsError_;
    struct SelectionOverlay;
    std::shared_ptr<SelectionOverlay> selectionOverlay_;
    void paintSelectionOverlay(QPainter &painter);
    void paintOverlays(QPainter &painter);
    void paintRulers(QPainter &painter);
    QString guideAt(QPointF screen)const;
    QString guideDragId_,guideDragAxis_;
    bool originDragging_=false;
    bool guideDragging()const{return originDragging_||!guideDragId_.isEmpty();}
    void moveGuideGesture(QPointF screen,bool shift);
    std::shared_ptr<Document> document_;
    double zoom_ = 1;
    QPointF pan_{40,40}, last_, start_;
    double viewRotation_=0,viewRotateStartAngle_=0,viewRotateStartPointer_=0;
    bool viewFlipped_=false,rotateKeyHeld_=false,viewRotating_=false;
    bool dragging_ = false, panning_ = false,spacePanning_=false;
    std::optional<QPair<QColor,QColor>> imageToolColors_,committedToolColors_;
    quint64 foregroundRevision_=0,shapeForegroundRevision_=0;
    QString maskOwner_;
    struct ToolShortcutPress {int key;QString previous,target;QElapsedTimer elapsed;};
    std::optional<ToolShortcutPress> toolShortcut_;
    std::optional<QPair<QString,QString>> pendingToolRestore_;
    void releaseToolShortcut(bool force=false);
    void completeToolShortcut();
    QJsonObject startProperties_;
    std::optional<Snapshot> moveBaseline_;
    bool moveMaskOnly_=false,moveCopy_=false,moveCopied_=false,moveChanged_=false;
    SnapPlan moveSnapPlan_;
    std::optional<SnapResult> smartSnap_;
    void paintSmartGuides(QPainter &painter);
    void paintArtboards(QPainter &painter);
    void paintTransform(QPainter &painter);
    QString transformHit(QPointF screen)const;
    mutable std::optional<TransformFrame> transformFrameCache_;
    mutable std::optional<quint64> transformFrameVisual_,transformFrameSelection_;
    mutable bool transformFrameMask_=false;
    std::optional<TransformFrame> visibleTransform()const;
    std::optional<TransformFrame> transformGesture_;
    std::optional<Snapshot> transformBaseline_;
    QString transformKey_;
    bool gradientDragging_=false,gradientMoved_=false;
    QString gradientKey_,gradientLayerId_;
    QJsonObject gradientBase_,gradientCurrent_;
    QTransform gradientTransform_;
    std::optional<Snapshot> gradientBaseline_;
    bool gradientPress(QPointF point);
    void moveGradient(QPointF point,bool shift);
    void finishGradient();
    void finishGradientMask();
    void paintGradient(QPainter &painter);
    bool shapeCreating_=false;
    int radiusCorner_=-1;
    std::optional<Snapshot> radiusBaseline_;
    void paintShapeControls(QPainter &painter);
    int shapeCornerHit(QPointF screen)const;
    void moveShapeRadius(QPointF point);
    void finishShapeMask();
    std::optional<QJsonObject> curveDraft_;
    std::optional<QPointF> curveHover_;
    bool curveHoverClosing_=false;
    void updateCurveHover(QPointF point,Qt::KeyboardModifiers modifiers);
    QString curveExisting_,curveSelectionLayer_;
    QSet<int> curveSelected_;
    std::optional<Snapshot> curveBaseline_;
    quint64 curveRevision_=0;
    bool curveNodeDragging_=false;
    bool curveNodeMoved_=false;
    bool curveBoxSelecting_=false;
    bool curvePress(QPointF point,Qt::KeyboardModifiers modifiers);
    void moveCurveNodes(QPointF point);
    void paintCurves(QPainter &painter);
    QPointF snapCurvePoint(QPointF point,Qt::KeyboardModifiers modifiers,std::optional<QPointF> origin)const;
    QPair<QString,QString> artboardHit(QPointF screen)const;
    void createBoard(QRect rectangle,const QString &background,const QString &copySource={});
    QString boardDragId_,boardDragKey_;
    bool boardCreating_=false;
    Selection selectionBaseline_;
    QString selectionGestureMode_;
    QRect cropBaseline_;
    std::vector<QPointF> selectionSeeds_;
    quint64 selectionJob_=0,selectionSerial_=0;
    bool selectionCommitPending_=false;
    void computeSelection(std::function<Selection(const std::function<bool()> &)> work,bool commit);
    void finishColorSelection();
    QPlainTextEdit *textEditor_ = nullptr;
    CanvasTextSurface *textSurface_ = nullptr;
    void syncTextEditor();
    QWidget *textActions_=nullptr;
    bool textCreated_=false,textCreating_=false,textComposing_=false,finishingText_=false;
    QString textLayer_;
    std::unique_ptr<BrushStroke> stroke_;
    std::unique_ptr<ToneBrushStroke> toneStroke_;
    void toneBrushTo(QPointF point);
    std::unique_ptr<SmudgeStroke> smudgeStroke_;
    void smudgeTo(QPointF point);
    QTimer brushSprayTimer_;
    QElapsedTimer brushSampleClock_;
    quint64 brushLastTimestamp_=0;
    bool brushTabletDispatch_=false,brushPenDown_=false,brushInputPen_=false;
    bool symmetryDragging_=false;
    double brushPressure_=1;
    BrushProfile brushPenProfile_;
    bool brushReleaseSample_=false;
    QPointF brushTilt_,brushHover_;
    bool brushHoverVisible_=false;
    QString strokeLayer_;
    bool strokeMask_=false;
    void paintTo(QPointF point,quint64 timestamp=0);
    QString layerAt(QPointF point) const;
    void textAt(QPointF point,const QString &existing={},QSizeF box={});
    void notify();
};
}
