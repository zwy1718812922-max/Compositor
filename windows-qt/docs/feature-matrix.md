> 2026-10-27 用户反馈：旧0.12.0界面不符合使用习惯。以下verified为对应功能/证据时点，不等于用户通过UI体验验收。当前UI还原仍在进行，见UI-RESTORATION.md和最新DEVELOPMENT_CONTEXT.md。

# 原生迁移功能矩阵

状态只认本轮实际证据；任一域未覆盖完即未完整交付。

| ID | 子能力 | 旧依据 | 原生入口/验收 | 状态 | 证据/限制 |
| --- | --- | --- | --- | --- | --- |
| F01.01 | 新建预设/物理单位/DPI | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：newDocumentPhysicalUnitsPresetAndArtboard, guidesPhysicalUnitsLimitsAndRollback, nativeIccMatchesBaselineWasm；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F01.02 | 最近项目 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | recentProjectsReopenAndQtScreenPicker：native-screen-final-20261027-213617；实际打开记录、销毁窗口、同private profile新窗口最近菜单再次打开、像素/路径/dirty核对。 |
| F01.03 | 多文档/保存路径/关闭保护 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：closeSavesAsynchronouslyAndKeepsFailedDocument, transactionIdentityAndSave, obsoleteDestinationCannotReplaceNewerSave；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F01.04 | 工具默认值/面板布局 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：layerDefaultsFollowCommittedPropertiesRestartAndReset, preferencesPersistInIsolatedProfile, nativePanelsExposeAllSixAndRestoreTheirLayout；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F02.01 | 图层种类/排序/重命名/复制 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：layerTreesSelectionAndAtomicGuards, nativeDocumentAndControls, multiSelectGroupingUndoAndCopy；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F02.02 | 多选/分组/解组 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：layerTreesSelectionAndAtomicGuards, multiSelectGroupingUndoAndCopy；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F02.03 | 锁定/显隐/混合/填充透明度 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：baselineComposition, pagedCompositionPreviousPixels, layerTreesSelectionAndAtomicGuards；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F02.04 | 合并/栅格化/剪贴链/穿透 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：flattenLayersPixelsHiddenContentAndRollback, rasterizePreviousMetadata, rasterizeAndMergeMenuUndo；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F03.01 | 平移缩放/取色坐标 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：canvasKeyboardDeleteNudgeAndTemporaryHand, toolShortcutsSupportHeldGesturesAndFocusCancellation, nativeColorPickerSamplingCancelAndSwatches；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F03.02 | 完整二维变换/整体多选 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：freeTransformPreviousReference, freeTransformHandlesHistoryAndCancellation, affineLinkedMasksAndGroupMovement；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F03.03 | 吸附/标尺/参考线 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：snappingPreviousReferenceAndPagedBounds, nativeRulerGuideGesturesHistoryAndLock, snappingControlBypassCopyAndCancelledGesture, preferencesPersistInIsolatedProfile；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F03.04 | 裁剪/图像大小/画布大小/画板 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：canvasGeometryPreservesSourcesAndCoordinates, nativeImageSizeUnitsPreviewUndoAndCancellation, artboardCreationHandlesCopyPropertiesAndUndo, artboardExportsUseIndependentFilesAndPreserveDocument；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F04.01 | 矩形/主体/快速选择真实入口 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：selectionWidgetsCombinationAndAsyncGuards, subjectCombinedMaskPreviousPixels, subjectRefinementPreviousPixels；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F04.02 | 选区组合/全选/取消 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：selectionReferenceAndSparseCombinations, selectionWidgetsCombinationAndAsyncGuards；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F04.03 | 填充/清除/剪贴板 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：asynchronousFillMasksUndoAndCancelledDelivery, imageClipboardPendingCopyPasteAndQueuedImports, mergedClipboardRejectsOversizedOutputAndCopiesSmallStyledSelection；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F04.04 | 选区约束变换像素编辑 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：selectedPixelCommandsMasksAndBytePreservation, shapeMaskSelectionAndAtomicCancellation, freeTransformPreviousReference；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F05.01 | 添加/删除/应用/反相 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：selectedPixelCommandsMasksAndBytePreservation, styledMaskApplicationIsPagedAndPreservesUndoCancellation, asynchronousFillMasksUndoAndCancelledDelivery；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F05.02 | 浓度/羽化/启停/链接 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：maskDensityRoundingMatchesPreviousMaskSurface, affineLinkedMasksAndGroupMovement；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F05.03 | 黑白绘画/蒙版扩展/外部默认色 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：brushStrokeOpacityMaskAndLargeSelection, maskTargetRestoresColorsAcrossCommandsAndSavedDefaults, shapeMaskUiStaysOnMaskAndUndo；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F05.04 | 组蒙版/独立变换 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：affineLinkedMasksAndGroupMovement, pagedCompositionPreviousPixels；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F06.01 | 大小/硬度/不透明度/预设 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：brushPresetsOpacityAndParentGuard, brushStrokeOpacityMaskAndLargeSelection；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F06.02 | 软硬圆笔/橡皮/快捷键 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：brushPresetsOpacityAndParentGuard, gestureAndCancel, toolShortcutsSupportHeldGesturesAndFocusCancellation；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F06.03 | 跨页单笔历史/取消/失焦 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：crossPageCopyOnWrite, gestureAndCancel, toolShortcutsSupportHeldGesturesAndFocusCancellation；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F06.04 | 像素/选区/蒙版/变换图层 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：brushStrokeOpacityMaskAndLargeSelection, shapeMaskUiStaysOnMaskAndUndo；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F07.01 | 点文字/段落/中文输入 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：textInputConfirmAndCancel, paragraphDragImeAndExistingEdit, transformedTextEditingPreservesImeAndTransaction；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 真实Windows Qt DPR1/1.5与中文preedit/commit经过；未验证OS实际候选窗/混合多屏。 |
| F07.02 | 字体/样式/字符间距 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：fractionalTextSizeChangesGlyphMetricsAndRendering, fractionalTextInspectorAndInlineEditing, textParagraphsAndCachedAffineEditing；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F07.03 | 段落对齐/列表/方向/缩进 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：textParagraphsAndCachedAffineEditing, transformedParagraphHandlesResizeWithinOneEdit, paragraphDragImeAndExistingEdit；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F07.04 | PSD 简单编辑/复杂文字缓存 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：psdUsesBackgroundOpenAndKeepsSource, textParagraphsAndCachedAffineEditing, transformedTextEditingPreservesImeAndTransaction；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F08.01 | 五类基础形状/圆角/独立顶点 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：shapeGeometryPreviousReference, drawShapesAndRadiusUndo, shapeInspectorIndependentCornersAndNoPaint；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F08.02 | 描边位置/端点/拐角/虚线 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：shapeToolbarDefaultsMultiSelectionFillCancelAndLockAreAtomic, curveToolbarEditsDraftsExistingPathsDefaultsAndNestedCancel, fillAndShapeActualLayerBoundsMatchOldUi；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F08.03 | 控制点/内插点/阶数/周期曲线 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：curveParametersPreviousReference, curveOperationsPreviousReference, curveCoordinatesSnappingDistanceAndDraftUndo, curveInsertionBoxSelectionAndDelete；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F08.04 | 节点编辑/形状填充/保存重开 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：curveDrawingNodesExtendAndCancel, curveConnectPreviewCancelAndApply, curveRebuildPreviewApplyAndUndo, shapeToolbarDefaultsMultiSelectionFillCancelAndLockAreAtomic；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F09.01 | 纯色/渐变/图案填充 | gradient-tool.js / gradient-model.mjs / shape-paint.mjs | 原生fill-dialog、gradient-view和mask分页 | verified | 实测映射：fillPixelsPreviousReference, fillAndShapeActualLayerBoundsMatchOldUi, selectedFillLayerPreviewPixelsDefaultsUndoAndFreshReopen, fillPatternImportLimitsOpacityAndCancel；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F09.02 | 渐变类型/色标/透明度/反转 | gradient-model.mjs冻结40组 | fill-dialog / paintFill | verified | 实测映射：fillDialogGradientStopsCancelAndUndo, fillLivePreviewMultiShapeRampNestedCancelAndPersistence, affineGradientProjectsOpenSaveAndReopenThroughRealWindow；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F09.03 | 多处拾色/嵌套取消 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：gradientCanvasHandlesSelectionMaskAndCancellation, gradientMaskRespectsPartialAndZeroOpacity, fillAndShapeActualLayerBoundsMatchOldUi；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F09.04 | 全部调整层种类/可编辑参数 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：selectedFillLayerPreviewPixelsDefaultsUndoAndFreshReopen, fillLivePreviewMultiShapeRampNestedCancelAndPersistence；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F10.01 | 斜面浮雕 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：preservedPsdEffectsMatchOriginalAdapter, effectAlphaPreviousSampling, styleFieldsDefaultsNestedColorAndCancel；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F10.02 | 描边/内阴影/内发光 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：preservedPsdEffectsMatchOriginalAdapter, maskedShadowIntermediateReference, effectAlphaPreviousSampling；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F10.03 | 光泽/外发光/投影 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：preservedPsdEffectsMatchOriginalAdapter, effectAlphaPreviousSampling, effectsViewportCachePreservesOriginsPixelsAndCancelledPreviews；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F10.04 | 颜色/渐变/图案叠加/边界 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：tiledEffectsKeepGlobalGradientTextureAndCancel, styleMenuGradientPresetsPreviewSaveUndoAndPersistence, styledPngExportAndMergeKeepGlobalCoordinates；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F11.01 | 高斯/方框/表面/动感/径向/平均 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：baselineFilterAndAdjustmentOracles, filterViewportMatchesOldSoftwareTileStore, filterStackMenuDetailsPresetsCancelAndFreshReopen；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F11.02 | USM/高反差/中值 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：baselineFilterAndAdjustmentOracles, filterViewportMatchesOldSoftwareTileStore, filterKernelsCancelInsideTheirWork；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F11.03 | 曲线/LUT/全部图像调整 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：quickAdjustmentMatchesPreviousWorker, adjustmentColorRangeCubeAndChannelOracles, lookupLutControlRejectsBadCubeAndPersistsValidCube, editableAdjustmentControlsPersistAndReopen；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F11.04 | AI 滤镜/栈/强度/预览取消/保存 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：actualBeautyCachesMatchPreviousEditableRendering, filterStackMenuDetailsPresetsCancelAndFreshReopen, filterStackRejectsForeignTransactionsOwnerDestructionAndLockedParent；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F12.01 | RGB/ICC CMYK 语义 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：nativeIccMatchesBaselineWasm, containerAndLegacyRoundtrip；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F12.02 | ICC 归属/显示/输出 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：nativeIccMatchesBaselineWasm, jpegMatchesPreviousExport, containerAndLegacyRoundtrip；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F12.03 | premultiplied/透明边缘/精确取色 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：pagedCompositionPreviousPixels, effectAlphaPreviousSampling, nativeColorPickerSamplingCancelAndSwatches；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F12.04 | 系统取色/文档颜色缓存生命周期 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | native-screen-final213617：真实Windows Qt屏幕抓取和内建取色在自造96×96色块上确认返回#195bad；Qt定向事件、未移动全局鼠标。213353/213459原失败为脚本清理guard在accept后reject，保留；修正后通过。非HDR/混合多屏。 |
| F13.01 | v16 校验/资产/原子替换 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：containerAndLegacyRoundtrip, streamedPngAndCrc, atomicCancelAndCorruption；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F13.02 | v1–v15 逐版/另存保留原件 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：containerAndLegacyRoundtrip, atomicCancelAndCorruption；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F13.03 | PNG/JPEG 元数据/画板输出 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：jpegMatchesPreviousExport, jpegMetadataCancellationAndWriteFailure, jpegExportDialogQualityCancellationAndPersistence, artboardExportsUseIndependentFilesAndPreserveDocument；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F13.04 | PSD 图层/蒙版/FX/文字/形状/ICC | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：preservedPsdEffectsMatchOriginalAdapter, psdAtomicFailureAndMalformedInput, psdUsesBackgroundOpenAndKeepsSource；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F14.01 | 事务/无变化/失败回滚 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：transactionSerialDistinguishesCancelledAndNoOpEdits, cancelAndFailureRollback；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F14.02 | 历史/保存点/并发保存 token | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：boundedHistoryRetainsDirtyState, transactionIdentityAndSave, obsoleteDestinationCannotReplaceNewerSave；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F14.03 | 异步取消/迟到/关闭/切换 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：cancellationBeforeCompletedResultDelivery, boundedJobsCancellationAndFailure, propertyCallbacksAndJobsRespectDocumentAndWindowLifetime, rasterAdjustmentRejectsStaleTransactionAndDestroyedOwner；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F14.04 | 多图层原子批次/忙碌保护 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：layerTreesSelectionAndAtomicGuards, parameterLayerMaskPreparationRejectsChangedSelectionAndCancelsQueue, filterStackRejectsForeignTransactionsOwnerDestructionAndLockedParent；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F15.01 | 瓦片/COW/分页/资源准入 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：productionPoolsShareProcessBudgetAndKeepOwnership, pageQuotaRefusalKeepsEveryExistingSourceReadable, pendingDeletionConsumesQuotaWithoutBlockingExistingReads, failedPageDeletionKeepsPhysicalQuotaAndRetries；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F15.02 | 96MP 高熵完整链路 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：filteredProjectPngAndPsdExportsPreserveEditableSources, filterWorkspaceRejectsHaloBeforeAllocatingAndPreservesSource；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F15.03 | 独立多大源/长期生命周期 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：closingFinalDocumentReleasesInspectorPixelsAndUndo, productionPoolsShareProcessBudgetAndKeepOwnership；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F15.04 | 双代恢复/日志/归属/真实崩溃 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：crashedProcessRecoveryFallbackAndClaim, recoveryEpochAndActiveSessionProtection；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F16.01 | 文件对话框/拖入/剪贴板 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 实测映射：localFileDropImportsAtomicallyWithoutChangingSources, imageClipboardPendingCopyPasteAndQueuedImports, closeSavesAsynchronouslyAndKeepsFailedDocument；路径/通过记录见 evidence-map-20261027.json，独立参考及容量见下方精确子行。 |
| F16.02 | 字体/取色/原有 AI 进程 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | Windows文字141643 DPR1/1.5、颜色GUI212408/213617、ai190410真实CPU、ai-npu191232、ai-fresh-beauty190107和孙进程取消191052；OS真实候选窗口不冒称覆盖。 |
| F16.03 | 九工具 MCP/Revision/去重/事务 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | automation155106及包内package050314/mcp-results.json：全部九工具、revision拒绝、幂等/批次回滚/undo-redo，最终包另核对。 |
| F16.04 | opt-in/ACL/token/消息边界 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | automation155106/package050314 unauthorizedRejected及协议/opt-in/本用户命名管道验证；最终包隔离实例重新验证九工具，代码auth不因颜色改变。 |
| F17.01 | Debug/Release 可复现构建 | 任务书/对应模型与 baseline-inventory.json | 当前两配置实际构建/测试 | verified | 当前Release/Debug主程序21:38增量编译实际退出0，版本0.12.0；源码和EXE摘要见validation/final-build-20261027.json，不重跑Debug全套。 |
| F17.02 | 核心/UI/独立对照/故障测试 | 任务书/对应模型与 baseline-inventory.json | 当前各专项真实证据 | verified | Core190532中1405通过、唯一失败191052定向修复5通过，GUI191052118通过；颜色Windows2124089、2136175、菜单2140483通过。新增颜色Core2120273通过。原失败保留，按影响复用既有全部独立对照/故障/容量结果，未冒称最终全套重跑。 |
| F17.03 | ZIP/Setup/依赖/许可证/SHA | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | 最终candidate215028：ZIP/Setup生成并校验SHA，package215238实际核验4209文件/35个x64 PE、Qt中文翻译/Skia/许可及源码、Setup仅解包未安装；包EXE和150源码与当前Release摘要一致。 |
| F17.04 | 隔离包运行/性能对比/交接 | 任务书/对应模型与 baseline-inventory.json | UI/模型/往返/故障，按子能力细化 | verified | package215238：仅包内依赖的原生Qt启动/旧项目往返/渲染/9MCP/拒绝未授权，loaded modules无浏览器或CLR；公平性能192648及启动/交互证据按影响复用，最终交付报告DELIVERY-0.12.0.md。 |

## 全部现有菜单入口

以下逐命令登记，不以 F01–F17 总表代替入口验收。

| 命令 | 界面名称 | 旧来源 | 状态 | 原生证据 |
| --- | --- | --- | --- | --- |
| `new` | 新建… | windows/src/ui-shell.js | verified | newDocumentPhysicalUnitsPresetAndArtboard（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `open` | 打开项目或 PSD… | windows/src/ui-shell.js | verified | affineGradientProjectsOpenSaveAndReopenThroughRealWindow / ui-performance192648（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `import` | 导入图片… | windows/src/ui-shell.js | verified | localFileDropImportsAtomicallyWithoutChangingSources / ui-performance192648（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `save` | 保存项目 | windows/src/ui-shell.js | verified | ui-performance192648真实96MP保存及独立全部输出像素（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `saveAs` | 项目另存为… | windows/src/ui-shell.js | verified | affineGradientProjectsOpenSaveAndReopenThroughRealWindow（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `export` | 导出 PNG / JPEG / PSD… | windows/src/ui-shell.js | verified | jpegExportDialogQualityCancellationAndPersistence / styledPngExportAndMergeKeepGlobalCoordinates / 96MP044218与192648（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `closeDocument` | 关闭当前项目 | windows/src/ui-shell.js | verified | closeSavesAsynchronouslyAndKeepsFailedDocument：真实关闭菜单/异步保存成功后关页，目标为目录时失败保留dirty页 |
| `close` | 退出 | windows/src/ui-shell.js | verified | helpAndExitMenusPreserveCancelledDocuments：取消保留两文档/revision/dirty，逐个放弃关闭；原有异步保存/失败保护另有GUI测试；Release065647 |
| `undo` | 后退一步 | windows/src/ui-shell.js | verified | nativeDocumentAndControls：实际Qt菜单触发undo/redo，图层数1→2→1→2；Release182317 GUI118与release-followup191052 GUI118 |
| `redo` | 前进一步 | windows/src/ui-shell.js | verified | 同上，真实QAction与文档历史一致 |
| `copyMerged` | 复制可见画面 | windows/src/ui-shell.js | verified | mergedClipboardRejectsOversizedOutputAndCopiesSmallStyledSelection：真实菜单样式选区像素/预算拒绝；release-followup191052 |
| `pasteImage` | 粘贴图片为图层 | windows/src/ui-shell.js | verified | imageClipboardPendingCopyPasteAndQueuedImports：实际剪贴板/排队pasteImage与多源导入、原子归属；GUI118 |
| `fillSelection` | 前景色填充 | windows/src/ui-shell.js | verified | asynchronousFillMasksUndoAndCancelledDelivery：真实菜单，源图层绑定/切层/undo/redo和取消不改源 |
| `clearSelection` | 清除像素 | windows/src/ui-shell.js | verified | 同上，真实clearSelection清除蒙版选区，undo还原；全部像素/模型参考见核心用例 |
| `preferences` | 首选项… | windows/src/ui-shell.js | verified | preferencesPersistInIsolatedProfile（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `imageSize` | 图像大小… | windows/src/ui-shell.js | verified | nativeImageSizeUnitsPreviewUndoAndCancellation（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `canvasSize` | 画布大小… | windows/src/ui-shell.js | verified | cropAndPhysicalCanvasSizeDialogs（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `cropSelection` | 裁剪到选区 | windows/src/ui-shell.js | verified | cropAndPhysicalCanvasSizeDialogs（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `adjust` | 图像调整… | windows/src/ui-shell.js / operations.js::adjustRaster | verified | quickAdjustmentMenuPreviewResetCancelAndSingleUndo、CancelledQueueAndForeignTransaction、ParentDestruction、MenuRejectsMaskAndLockedAncestors；Release081008/Windows081034两DPI。96MP另项验证中 |
| `createFill` | 创建填充或调整图层… | windows/src/ui-shell.js | verified | 原生newFill/newGradientFill/newPatternFill，parameterLayerMenuEntriesHaveRealPreviews19行及填充事务GUI（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `addLayer` | 新建图层 | windows/src/ui-shell.js | verified | 原生QAction newLayer；nativeDocumentAndControls/multiSelectGroupingUndoAndCopy，release-followup191052 GUI118 |
| `duplicate` | 复制图层 | windows/src/ui-shell.js | verified | multiSelectGroupingUndoAndCopy：真实duplicate复制含两个子层的组，3→6层并undo |
| `deleteLayer` | 删除图层 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `raise` | 向上移动 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `lower` | 向下移动 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `group` | 创建图层组 | windows/src/ui-shell.js | verified | multiSelectGroupingUndoAndCopy：Qt多选、group菜单与树层级/子层数及undo |
| `ungroup` | 取消图层分组 | windows/src/ui-shell.js | verified | 同上实际ungroup，组移除且两子层仍选中 |
| `clipping` | 创建 / 释放剪贴蒙版 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `addMask` | 添加显示蒙版 | windows/src/ui-shell.js | verified | 同上，真实addMask，选内白/选外黑、目标切换与apply/undo |
| `hideMask` | 添加隐藏蒙版 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `toggleMask` | 启用 / 停用蒙版 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `linkMask` | 链接 / 取消链接蒙版 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `invertMask` | 蒙版反相 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `applyMask` | 应用蒙版 | windows/src/ui-shell.js / advanced.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `deleteMask` | 删除蒙版 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `rasterize` | 栅格化文字 | windows/src/ui-shell.js | verified | rasterizeAndMergeMenuUndo（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `mergeDown` | 向下合并 | windows/src/ui-shell.js | verified | rasterizeAndMergeMenuUndo（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `mergeVisible` | 合并可见图层 | windows/src/ui-shell.js | verified | rasterizeAndMergeMenuUndo（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `textTool` | 新建 / 编辑文字（T 工具） | windows/src/ui-shell.js | verified | 原生tool-text/T快捷键，textToolShortcutKeepsInlineInputAndRestoresAfterCommit、textInputConfirmAndCancel（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `selectSubject` | 选择主体 / 移除背景… | windows/src/ui-shell.js | verified | ai-gui003131 realSubjectMaskSelectionUndoAndCancel（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `selectAll` | 全选 | windows/src/ui-shell.js | verified | selectionWidgetsCombinationAndAsyncGuards：实际selectAll抢占未完成颜色选区，迟到结果不覆盖 |
| `deselect` | 取消选区 | windows/src/ui-shell.js | verified | selectionWidgetsCombinationAndAsyncGuards / selectionReferenceAndSparseCombinations（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filterStack` | 编辑滤镜栈… | windows/src/ui-shell.js | verified | filterStackMenuDetailsPresetsCancelAndFreshReopen：真实filterStack/gaussian菜单，独立预览、参数、预设、取消/undo/保存重开和锁保护；GUI118 |
| `filter:beauty` | AI 美颜… | windows/src/ui-shell.js | verified | ai-gui003131 realBeautyTwoFacesReopenAndNestedCancel及28旧beauty viewport参考（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:gaussian` | 高斯模糊… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:box` | 方框模糊… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:motion` | 动感模糊… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:radial` | 径向模糊… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:surface` | 表面模糊… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:average` | 平均… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:usm` | USM 锐化… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:highpass` | 高反差保留… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:median` | 中值去噪… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:curves` | 曲线… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `filter:lut` | 颜色查找 / LUT… | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel：menu-closure214048实际逐滤镜菜单对应项/参数界面/取消恢复，像素由110旧软件参考、LUT/曲线专项证明。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `removeBackground` | AI 移除背景… | windows/src/ui-shell.js | verified | ai-gui003131 realSubjectMaskSelectionUndoAndCancel（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `fit` | 适合窗口 | windows/src/ui-shell.js | verified | CanvasView fit，公平UI性能固定镜头流程及原生缩放/平移GUI（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `actual` | 实际像素 | windows/src/ui-shell.js | verified | CanvasView actualSize，Windows真实各工具GUI和同倍率性能镜头验证（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `toggleSnap` | 启用 / 关闭对齐吸附 | windows/src/ui-shell.js | verified | 原生snap，snappingControlBypassCopyAndCancelledGesture / preferencesPersistInIsolatedProfile（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `toggleRulers` | 显示 / 隐藏标尺 | windows/src/ui-shell.js | verified | nativeRulerGuideGesturesHistoryAndLock（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `toggleGuides` | 显示 / 隐藏参考线 | windows/src/ui-shell.js | verified | nativeRulerGuideGesturesHistoryAndLock（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `lockGuides` | 锁定 / 解锁参考线 | windows/src/ui-shell.js | verified | nativeRulerGuideGesturesHistoryAndLock（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `clearGuides` | 清除参考线 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `resetRulerOrigin` | 重置标尺原点 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `panelSwatches` | 色板 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `panelProperties` | 属性 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `panelMask` | 蒙版 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `panelBrush` | 画笔 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `panelLayers` | 图层 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `panelCanvas` | 画布 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `resetPanels` | 重置面板布局 | windows/src/ui-shell.js | verified | nativePanelsExposeAllSixAndRestoreTheirLayout：六dock浮动/显示/布局重启恢复、独立蒙版事务；Release071438及Windows071503 DPR1/1.5 |
| `help` | 使用说明与快捷键 | windows/src/ui-shell.js | verified | 同上真实Qt帮助菜单/动态快捷键/不改文档；native-help截图已检查；065647 |
| `freeTransform` | 自由变换 | windows/src/ui-shell.js | verified | freeTransformHandlesHistoryAndCancellation，实际8手柄/Alt/Shift/取消（共同基线GUI191052或相应独立证据，非本次重跑全套） |
| `layerStyles` | 图层样式… | windows/src/ui-shell.js / layer-styles.js | verified | GUI styleFieldsDefaultsNestedColorAndCancel、styleMenuGradientPresetsPreviewSaveUndoAndPersistence：十效果字段、混合选项、预览/取消、20个预设、色标、保存重开/undo；055812。样式完整导出边界另见F10/F13 |
| `clearStyles` | 清除图层样式 | windows/src/ui-shell.js | verified | remainingLayerAndFilterMenusPreserveUndoAndCancel，menu-closure214048实际菜单/任务结束/metadata改变/一次undo恢复。213958原失败为夹具mask密度100且缺变换字段；正确v16夹具后通过。（共同基线GUI191052或相应独立证据，非本次重跑全套） |

## 属性控件入口

全部控件 ID、提示、输入类型见 `baseline-inventory.json`；菜单、控件、工具组和持久化模型需要联合核对。未进入菜单的可用能力仍属必需项。

初次核心/UI测试只证明相应用例；不把整个功能域提前标记 verified。

### AI专项细分（2026-10-27，未代表整个功能域完成）

| ID | 验收范围 | 状态 | 证据 / 尚缺范围 |
| --- | --- | --- | --- |
| F11.AI.01 | 双人真实CPU计算、逐脸参数、原像素不改、缓存保存重开、嵌套取消 | verified | ai-gui-20261027-003131，测试名字与summary关联 |
| F11.AI.02 | 局部框选、四类拖动取消、逐脸关闭、0.5强度元数据保存重开 | verified | localBeautyRegionsCancelAndSave；全部强度像素组合不在此行范围 |
| F16.AI.01 | 实际本机CPU与NPU主体推理 | verified | ai-20261027-002746；ai-npu-20261027-002517；其它设备回退未验 |
| F16.AI.02 | 自建Windows进程树取消，包括实际孙进程退出 | verified | Core aiCancellationOwnsDescendantProcesses，003025 |
| F16.AI.03 | 已有组件准备不重装、本地固定归档bootstrap成功/错误摘要保护 | verified | ai-gui-003131；ai-bootstrap-003225；不冒称联网首次美颜转换 |
| F16.AI.04 | 新环境全部组件下载/转换、取消残留归属、资源边界 | verified | ai-fresh-beauty190107、ai190410、ai-bootstrap185920、release-followup191052；准备阶段/失败rollback/真实孙进程取消均过，raw weights按SHA只读复用，IR实际重新转换，未改正式AI |
| F04.AI.01 | 主体蒙版/选区/对象框自动推理、撤销/取消/保存重开 | verified | realSubjectMaskSelectionUndoAndCancel，ai-gui-003131 |
| F05.AI.01 | 边缘±20/±4/±1、羽化0/.5/2/7及跨512页 | verified | 独立旧cutout函数冻结56组，Core002205，RGBA<=2 |
| F05.AI.02 | 已有复杂变换蒙版相交与主体选区四种组合全路径 | verified | subjectCombinedMaskPreviousPixels/subjectRefinementPreviousPixels：190532/Core旧参考通过；ai-gui003131 realSubjectMaskSelectionUndoAndCancel四输出模式、对象选择、保存/undo/取消。组合算法和实际GUI分别证明范围；未额外排列每个变换×模型×输出的端到端组合。 |

| F05.AI.03 | 主体相交40组位置/缩放/旋转倾斜/浓度/羽化/外部灰度参考 | verified | subject-combine-oracles.json；ai-combined-transform-validation.log，RGBA<=2；不代表所有GPU/翻转/组合选区 |

## 2026-10-27 具体补验（不代替整域关闭）

| ID | 明确范围 | 状态 | 当前证据与限制 |
| --- | --- | --- | --- |
| F10.UI.01 | 十效果数字/枚举/布尔默认值与绑定、启停、颜色嵌套取消、祖先锁 | verified | styleFieldsDefaultsNestedColorAndCancel；Release055812/061130。默认值来自冻结旧effect-model；像素参考仍由独立Core用例验证 |
| F10.UI.02 | 混合选项、图层/填充透明度、预览关后确认、重置、一次undo与保存重开 | verified | styleMenuGradientPresetsPreviewSaveUndoAndPersistence；新旧参数没有格式版本变化 |
| F10.UI.03 | 本机20预设上限、同名覆盖、应用、跨窗口/profile持久化 | verified | 同上实际菜单与原子INI；不表示已自动迁移旧浏览器localStorage |
| F10.UI.04 | 样式内三色色标/透明度、嵌套取消、真实前景色、记住渐变工具默认值 | verified | 同上，fill-dialog受限为渐变编辑；没有无效的几何字段进入样式格式；真实截图已查看 |
| F07.FRAC.01 | 18.1→18.4字号真实改变布局/像素、保存精确、属性/内联编辑及undo | verified | fractionalTextSizeChangesGlyphMetricsAndRendering、fractionalTextInspectorAndInlineEditing；Windows文字055832 DPR1/1.5。字体AA/真实OS候选的环境覆盖独立记录 |
| F14.GUI.01 | 旧属性控件迟到信号不改新文档、聚焦控件销毁、后台任务取消与页面释放 | verified | propertyCallbacksAndJobsRespectDocumentAndWindowLifetime；055812/061130；原析构崩溃记录保留 |
| F15.MASK.01 | 真96MP样式应用蒙版、取消/undo/保存/全新重开/源不改、独立完整PNG | verified | 原生050346+独立050858，alpha/premul全图差0；关联两次验证，不冒充最终同源运行；全局池后062148完整重跑亦过 |
| F15.POOL.01 | 默认生产池共享192MiB驻留/2GiB配额、每池所有权、并发读取和清理隔离 | verified | Core061130与capacity-lifecycle-061629：三个池39独立4096²源，SHA读回/全局quota/COW保护/释放归零；96MP完整导入保存FX输出亦过。自定义低限额仅隔离故障测试；删除暂失败另项待补 |
| F17.CANDIDATE.01 | ZIP与Setup解包、4172哈希/34PE、实际Windows加载/旧工程/包内九MCP工具 | verified | candidate-050031 / package-050314。Setup未执行安装。包早于新样式/字号/缓存改动，仅证明该候选打包链；不作为最终发行验收 |

| F15.POOL.02 | Windows分页删除失败物理配额、跨池保持、重试清理、拒绝后的既有页读回 | verified | Release063615 Core699全过；真实读句柄阻止删除，旧失败page-delete-fault-before.xml保留，低配额高熵准入/全字节读回/释放0；源码checkpoint0639。不是整个资源域关闭 |

| F13.PSD.96MP | 真实96MP普通/可编辑样式PSD导出与导入、源/merged/PNG独立全部像素 | verified | psd-capacity-063937八步通过；旧ag-psd逐层、透明背景每字节0、FX参数/旧容器/整张PNG、输入SHA/临时清理；不是PSB或任意PSD保证 |

| F15.RENDER.01 | 隐藏层/opacity0层及对应父组不触发样式计算/错误准入 | verified | invisibleStyledSubtreesDoNotConsumeRenderBudget四行；旧3.34GB错误预算降至与无子树一致的约64MiB；全部/分页像素、源identity不变；Release065647 |
| F01.TOOL.01 | 短按/长按临时工具、重复键、单笔完成后恢复、失焦取消、手选保护 | verified | toolShortcutsSupportHeldGesturesAndFocusCancellation；250ms来自旧真实app逻辑，原失败保留；不是全部工具默认值验收 |
| F07.TOOL.01 | T短按/长按后内联输入、确认后恢复、一次undo与dirty保护 | verified | textToolShortcutKeepsInlineInputAndRestoresAfterCommit tap/hold；Release065647，真实OS候选仍另项 |

| F01.PANELS.01 | 六原生dock、窗口菜单显示/重置、浮动/停靠/跨重启布局 | verified | nativePanelsExposeAllSixAndRestoreTheirLayout，Release071438 / Windows071503 DPR1/1.5；真实截图已查看，工程revision/dirty不受布局影响 |
| F01.COLORS.01 | 三分类26色/搜索、前景背景、X/D、渐变中间色标保护/默认持久化 | verified | toolColorsSwapResetGradientAndPersist及pane用例，Release071438与Windows071503；蒙版进入/退出原颜色保存仍为下一项 |
| F16.QTDOCK.01 | 实际Windows画布六次float/dock呈现样本、浮动CtrlZ/O、GPU释放0 | verified | floatingCanvasKeepsPresentationShortcutsAndReleasesGpu；Windows071503 DPR1/1.5，FBO坐标由文档点求出，原RGB<=2；不是整图每像素采样替代 |

| F05.TARGET.01 | mask目标进入黑白/退出恢复，应用/undo/新层/重启普通默认保护，面板显示与手藏 | verified | maskTargetRestoresColorsAcrossCommandsAndSavedDefaults；Release072232 Core703/GUI61，Windows072321 DPR1/1.5各9行；原失败mask-target-colors-before保留，不代表全部F05域关闭 |

| F11.ADJUST.01 | 图像调整七参数、选择/仿射/洞/跨512页独立旧Worker像素 | verified | quickAdjustmentMatchesPreviousWorker 130组，081008；原alpha<=1/premul<=2不变，冻结4个旧OffscreenCanvas参考及源SHA |
| F11.ADJUST.02 | Qt真实菜单/七控件、预览/reset/cancel/apply、单undo/保存重开 | verified | quickAdjustmentMenuPreviewResetCancelAndSingleUndo，081008/Windows081034 DPR1与1.5；截图已查看 |
| F14.ADJUST.01 | 排队取消/预算归零、同revision替代事务、父窗口销毁/迟到保护、mask/锁祖先拒绝 | verified | 4个quickAdjustment GUI用例及transactionSerial Core，081008/Windows081034；080627测试漏关闭预期警告导致挂起的原始证据保留 |
| F15.ADJUST.96MP | 真96MP Qt调整部分预览取消、应用/undo/保存重开/独立全像素 | verified | quick-adjust-capacity-20261027-081904完整通过：实际Qt取消时1候选页/1任务；旧Worker LUT+pngjs整9600万像素差0，旧v16独立校验、输入不变、释放0。brightness137/contrast166/invert13，仅该容量参数组合；86.15秒/峰值1323720704字节，不是公平性能 |

| F01.TOOL.02 | 原生移动/曲线/形状组、箭头/右键/450ms长按菜单、松手不重复、Shift轮换、P模式记忆/跨文档/重启/草稿保护 | verified | nativeToolGroupsRememberPenCycleAndProtectDrafts，Release082415 Core835/GUI66，Windows082450两DPI各14行；不代表全部工具默认值完成 |

| F01.DEFAULTS.01 | 分类属性默认值、形状外观/尺寸位置保护、文字取消、mask仅浓度羽化、跨重启/重置/损坏设置回退 | verified | Core layerDefaultsPreservePlacementGeometryCategoriesAndMaskOwnership；GUI layerDefaultsFollowCommittedPropertiesRestartAndReset、textAndMaskDefaultsIgnoreCancelledInlinePreviews；Release083154 Core836/GUI68；Windows083247两DPI。曲线/形状新建工具栏全部设置与填充/调整新建完整路径仍另项待补 |

| F08.CURVE.UI.01 | 曲线顶部全风格字段、草稿/现有路径/默认分离、实际渲染与undo/重开/取消/锁/重启/重置 | verified | curveToolbarEditsDraftsExistingPathsDefaultsAndNestedCancel；Release083708 Core836/GUI69；Windows083854两DPI各17项；独立curve Core像素参考仍过，不能代表整个F08关闭 |

| F08.SHAPE.UI.01 | 五形状工具栏/默认、新建独立、混合值、比例/圆角/描边、整体多选/锁回滚、填充预览取消/色标和显式前景色 | verified | shapeToolbarDefaultsMultiSelectionFillCancelAndLockAreAtomic；Release084647 Core836/GUI70，Windows084759两DPI各18行，截图已查看；导出/旧渐变极端边缘另项不冒称闭合 |

| F09.CREATE.UI.01 | 三填充/16调整新建菜单、类别默认、真实预览/取消/一次提交，选区mask受管准备/默认、取消/迟到拒绝、像素/undo/重开 | verified | GUI parameterLayerMenuEntriesHaveRealPreviews19行、selectedFillLayerPreviewPixelsDefaultsUndoAndFreshReopen、parameterLayerMaskPreparationRejectsChangedSelectionAndCancelsQueue；Release090106 Core836/GUI91，Windows090142两DPI。父组、lastColor、曲线/LUT细UI及破坏性调整仍另项未闭合 |

| F12.COLOR.HISTORY.01 | last颜色/普通前景/文字专色分离、mask排除、内外取消、重置/profile持久与隔离 | verified | colorHistorySeparatesLastForegroundTextMaskAndNestedCancel；Release090903 Core836/GUI92，Windows090937两DPI各40行；CMYK/系统取色细UI、内层实时画布预览并未因此标完成 |

| F14.CLOSE.01 | 最后文档关闭清常规属性面板、源/undo/weak引用结束、无陈旧可编辑字段 | verified | closingFinalDocumentReleasesInspectorPixelsAndUndo；Release093258 Core836/GUI93、Windows093332两DPI各41行；首次lifecycle092336失败保留，产品清理修复 |
| F15.LIFECYCLE.30 | 固定8独立1920x1080源/4mask，30真实UI打开/画笔/单undo-redo/saveAs/全新重开/关闭，所有源/mask独立解码/保护/跟踪资源0 | verified | lifecycle-gui093411；native283.499秒/peak492404736，30输出原样旧v16/pngjs全像素通过；额外heap094415与stream095458各30也过。OS/heap小量增长原始数据保留、不保证所有潜在泄漏排除，不是公平性能 |

| F11.PARAMETER.01 | 16种破坏性调整受管/选区/单undo与取消归属 | verified | Release105841 Core837 GUI95、Windows105933 DPR1/1.5各43；实际brightness21跨512选区/取消/foreign事务/parent销毁/保存重开；16种全部参数细UI不在此行范围 |
| F17.BENCHMARK.01 | 真实Release测量入口与旧正式WebView2对照驱动 | implemented_unverified | native110939/webview111428小输入pilot exit0；7/30正式数据、启动相同终点与进程树统计未齐，不能称性能验收 |

| F11.PARAMETER.02 | 曲线四通道/17点初值、photo和gradientMap颜色、selective4范围、lookup导入cube及保存后重新编辑 | verified | Release112652 Core838 GUI101；Windows112802两DPI各49；13旧adjustPixels独立参考(0/1原容差)、4数据行及LUT错误/有效文件、已有层commit/cancel/owner/lock真实UI；截图已查看 |

| F10.PREVIEW.01 | 原生精度可见区域样式缓存、世界原点/查询/取消、立即排队 | verified | Release124453 Core838 GUI102；Windows123406两DPI50/GPU123500在立即排队前；实际主EXE124718各30effect P50约35ms，原64.9ms；数学容差未放宽，最终同源Windows专项待收口 |
| F17.PERFORMANCE.02 | 真实WebView2/Qt固定输入、7启动与4种30交互、96MP功能校准与全部像素独立验证 | verified | startup114541的7对、interactive124718的4类30事件及ui-performance192648的96MP文件3对（事前protocol允许/P95=null）；全部12工程+12PNG独立校验1152000000像素，无回归警告。颜色UI不改变文件管线，按影响复用。 |


## 2026-10-27 16:30 滤镜具体证据（总域仍未全部验收）

| ID | 范围 | 状态 | 证据与边界 |
| --- | --- | --- | --- |
| F11.STACK.01 | Qt真实滤镜菜单、独立fit/100%预览、坐标/原图比较、预设/reset、USM内置预设、栈排序/启停/强度与一次undo/保存重开 | verified | filterStackMenuDetailsPresetsCancelAndFreshReopen，Release154511/155446 GUI118；窗口100%局部与实际旧软件参考1/2，截图native-filter-stack.png已查看；跨窗口profile持久化 |
| F11.STACK.02 | 排队取消、父窗口销毁、外来事务和父组锁定保护 | verified | filterStackRejectsForeignTransactionsOwnerDestructionAndLockedParent，同上；不取消他人事务，jobs/reservations归零 |
| F11.PIXEL.01 | 六单/混合栈24软件参考及九单/混合栈54非零/越界视口、1/.5/.125/.02缩放和部分强度 | verified | filterViewportMatchesOldSoftwareTileStore78data，原alpha1/premul2，targeted155320和完整Release155446 Core1339；实际旧CPU Canvas与GPU差异分开保留。一般旋转/beauty不在此子行范围 |
| F11.BUDGET.01 | 累计halo分配前拒绝、取消后source/hash/pages保持、实际输出尺寸预留 | verified | filterWorkspaceRejectsHaloBeforeAllocatingAndPreservesSource、minifiedPreviewAdmissionUsesSourceFootprintAndPreservesDocument；Release153615/155446；不是512MiB全进程内存承诺 |
| F11.CAPACITY.01 | 真实96MP非纯色Gaussian2.7+USM.8/65/5/.73，UI部分页取消/提交、source全hash不变、一步undo、可编辑保存/fresh reopen、完整PNG和释放 | verified | filter-capacity-160622：峰值1346797568bytes，心跳最大93ms，最终所有page/disk/jobs0。旧软件全96000000像素对照filter-capacity-old-2026-10-27T08-26-33-888Z正常结束：alpha0/premulRGB1，0超容差，input988e72.../old386275.../native546930...；不是公平性能 |

| F11.PIXEL.02 | 四种滤镜栈×八种旋转/直角/镜像/斜切/各向异性/薄图/极缩小/非零视口，32旧软件独立像素参考 | verified | filter-skia-20261027-181831 Core112及filter-session-20261027-182212 Core114，合计110独立filterdata通过；alpha1/premul2不变。原生Skia C ABI仅瓦片采样，无浏览器/托管运行时；beauty不在本行范围 |
| F11.EXPORT.01 | 导出会话平均色扫描复用、源变更失效、取消重试、分条PNG与整图像素一致，缩小倍率halo保守预留 | verified | filterExportSessionReusesMeansAndRejectsChangedSource / filterWorkspaceRejectsHaloBeforeAllocatingAndPreservesSource，filter-session-20261027-182212 Core114全过；缓存上限64个参数键/键JSON16KiB，只保存均值，导出后释放 |

## 2026-10-27 滤镜输出和AI准备（精确已验范围）

| ID | 明确范围 | 状态 | 证据与限制 |
| --- | --- | --- | --- |
| F11.BEAUTY.PIXEL | 真AI缓存的auto/local/部分强度/双脸重叠、Gaussian前缀/曲线后缀、7缩放仿射，28独立旧软件参考 | verified | beauty-viewport-after184015、filter-complete184052 Core146；全部138滤镜data alpha1/premul2，源hash不改；原before25fail保留 |
| F11.EXPORT.02 | 七组合可编辑源/stack保存重开、PNG对实际旧export、PSD merged对PNG和独立旧解码 | verified | filter-exports185051/independent-filter-exports.json：旧reader verifyAll+pngjs+ag-psd7case通过。分块512x64+padding与实际旧PNG对齐；viewport和export各自对同操作参考，不将二者混作byte exact |
| F16.AI.PUBLISH | 全新ownedstage、整个进程树取消后的清理、有界重试、多目录发布失败/取消回滚、保留成功前旧组件 | verified | ai-bootstrap185920四case、ai-publication185920 Core4、release-followup191052 Core5（真实孙进程结束+staging0）。不移动外置正式AI；失败/暂时sharing记录保留 |
| F16.AI.FRESH | 私有fresh runtime缺失Torch依赖安装、4个FP32模型真实转换/发布及CPU实际推理 | verified | ai-fresh-beauty190107：49.97s准备、1.67sstatus/ready，verified raw weights只读复用而非IR；ai190410全部5case通过，正式目录不写 |
| F16.AI.NPU | 本机Intel AI Boost实际U2NetP分割并返回有效全尺寸蒙版 | verified | ai-npu191232：executionDevices=[NPU]，fallback=null，实际inference112ms；仅本机一次功能验证，不是公平性能或所有模型NPU保证 |
| F17.RELEASE.FOLLOWUP | 当前Release核心/GUI覆盖复用及关键修复定向复测 | verified | 190532 Core1406中1405过，唯一旧PID路径测试失败；改为progress消息+owned cleanup retry后191052 Core5/GUI118全过。保留原失败；没有宣称原全量命令exit0；对应source-manifest齐 |

## 2026-10-27 原生颜色与文件性能补齐

| ID | 明确范围 | 状态 | 证据与限制 |
| --- | --- | --- | --- |
| F12.PICKER.01 | Lab D50/CMYK字段、RGB/HSV/HEX、恢复原色、100自定义色板、持久化与画布回取 | verified | color-port212027 Core3/GUI4；color-native212408真实Windows Qt GUI9；color-followup212930 GUI5。CMYK采用已验LCMS原生转换；跨设备屏幕色彩不在此结论内 |
| F12.SAMPLE.01 | 1/3/5/11/31/51平均、visible/current/below、alpha加权、蒙版/隐藏/越界与透明拒绝、拖动Alt背景和Esc恢复 | verified | nativeColorValuesAndLayerSampling / nativeColorPickerSamplingCancelAndSwatches；current/below独立单色层、3像素半透明期望值170/0/85/43，非互相实现比对 |
| F12.PREVIEW.01 | 前背景/属性/形状和曲线描边/填充色标/调整/样式即时预览，取消恢复、已有图层一次undo | verified | colorPropertyAndStrokePreviewCommitSingleUndo及原有6个直接受影响GUI路径，Windows212408/212930；取消不提交外来文本/父对话框事务 |
| F17.PERFORMANCE.FILES | 同96MP/800x600/1倍/中心6000,4000，预先声明3对导入/保存/PNG及所有输出校验 | verified | ui-performance192648 formalAcceptance=true，无regressionWarnings，12工程+12PNG共1152000000像素独立验证。P95=null；中位旧/新52.707/8.904s，49.068/11.472s，81.816/12.435s。后续仅颜色UI/构建改动，按影响复用，未冒称所有样本来自最终EXE |

主表59个条目从过时状态更新为实测证据映射，完整testcase路径见evidence-map-20261027.json；不是新增59项测试。原失败和历史时点记录保留。受影响的颜色GUI已定向重验，不重复无关96MP/完整Core/Debug测试。

## 当前颜色和菜单补验结束

native-screen-final-20261027-213617 GUI5通过：真实Windows屏幕已知色块、内建取色、确认返回、最近菜单跨窗口重开、颜色/形状一次撤销。屏幕只采自造色块，Qt定向事件，未移动全局鼠标。

menu-closure-20261027-214048 GUI3通过：13个图层/蒙版/参考线菜单实际改变并完整undo、每个非美颜滤镜菜单出现正确名称/参数并取消无改动。没有重跑大容量或全部核心测试。原213958的非法mask夹具失败保留，不当产品故障。

Release和Debug主程序在当前源码均构建通过；开发版标题已移除，版本0.12.0。最终包核验完成后由包旁交付报告记录最终产物SHA与隔离运行证据；打包本身不等于验收完成。

| F12.CANCEL.DEFAULTS | 前景颜色预览取消恢复进入时颜色，并保持后续形状默认填充；确认才更新前景修订/历史 | verified | color-commit-final214941 Windows GUI9，真实绿色形状默认→红色前景预览取消→新画形状仍绿。214857原失败保留；initial引用别名已改入口副本，committedToolColors隔离预览 |

| F16.UI.HABITS | 旧布局/主要图标和入口恢复；属性/弹窗/文字选项等继续还原 | in_progress | E:/Compositor-qt/windows-qt/validation/workspace-ui-20261027-222453 当前GUI5过与实际截图，预览已部署；不是整套界面验收完成 |
