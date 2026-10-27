"""Real Windows dock/float, GL context, shortcuts, and tool color workflows."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
out = root / 'validation' / ('native-panels-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
out.mkdir()
env = os.environ.copy()
env['PATH'] = str(root / '.tools/bin') + os.pathsep + env['PATH']
env['COMPOSITOR_TEST_EVIDENCE'] = str(out)
env['QT_QPA_PLATFORM'] = 'windows'
env.pop('COMPOSITOR_DISABLE_GPU', None)
exe = root / 'build/Release/Release/gui_tests.exe'
cases = []
for scale in ('1', '1.5'):
    env['QT_SCALE_FACTOR'] = scale
    xml = out / ('windows-' + scale + '.xml')
    command = [str(exe), 'mergedClipboardRejectsOversizedOutputAndCopiesSmallStyledSelection', 'imageClipboardPendingCopyPasteAndQueuedImports', 'affineGradientProjectsOpenSaveAndReopenThroughRealWindow', 'minifiedPreviewAdmissionUsesSourceFootprintAndPreservesDocument', 'expensiveAppearancePreviewsWaitForManagedBudget', 'effectsViewportCachePreservesOriginsPixelsAndCancelledPreviews', 'reopenedAdjustmentCommitAndDialogOwnership', 'editableAdjustmentControlsPersistAndReopen', 'lookupLutControlRejectsBadCubeAndPersistsValidCube', 'rasterAdjustmentManagedSelectionCommitCancelAndSave', 'rasterAdjustmentRejectsStaleTransactionAndDestroyedOwner', 'closingFinalDocumentReleasesInspectorPixelsAndUndo', 'colorHistorySeparatesLastForegroundTextMaskAndNestedCancel', 'parameterLayerMenuEntriesHaveRealPreviews', 'selectedFillLayerPreviewPixelsDefaultsUndoAndFreshReopen', 'parameterLayerMaskPreparationRejectsChangedSelectionAndCancelsQueue', 'shapeToolbarDefaultsMultiSelectionFillCancelAndLockAreAtomic', 'curveToolbarEditsDraftsExistingPathsDefaultsAndNestedCancel', 'layerDefaultsFollowCommittedPropertiesRestartAndReset', 'textAndMaskDefaultsIgnoreCancelledInlinePreviews', 'nativeToolGroupsRememberPenCycleAndProtectDrafts', 'quickAdjustmentParentDestructionCancelsOwnedPreview', 'quickAdjustmentMenuRejectsMaskAndLockedAncestors', 'quickAdjustmentMenuPreviewResetCancelAndSingleUndo', 'quickAdjustmentCancelledQueueAndForeignTransactionAreProtected', 'maskTargetRestoresColorsAcrossCommandsAndSavedDefaults', 'nativePanelsExposeAllSixAndRestoreTheirLayout', 'floatingCanvasKeepsPresentationShortcutsAndReleasesGpu', 'toolColorsSwapResetGradientAndPersist', 'toolShortcutsSupportHeldGesturesAndFocusCancellation', 'textToolShortcutKeepsInlineInputAndRestoresAfterCommit', '-o', str(xml) + ',junitxml']
    result = subprocess.run(command, env=env, capture_output=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    (out / ('windows-' + scale + '.stdout.log')).write_bytes(result.stdout)
    (out / ('windows-' + scale + '.stderr.log')).write_bytes(result.stderr)
    values = ET.parse(xml).getroot().attrib
    cases.append({'scale': scale, 'exitCode': result.returncode, **values})
    if result.returncode or any(int(values.get(key, '0')) for key in ('failures', 'errors', 'skipped')):
        (out / 'summary.json').write_text(json.dumps({'passed': False, 'cases': cases}, indent=2), encoding='utf-8')
        raise SystemExit('Native panel workflow failed: ' + str(out))
identity = [{'path': str(file.relative_to(root)), 'sha256': hashlib.sha256(file.read_bytes()).hexdigest()} for directory in ('src', 'tests', 'scripts') for file in sorted((root / directory).rglob('*')) if file.is_file() and '__pycache__' not in file.parts]
(out / 'source-manifest.json').write_text(json.dumps({'executableSha256': hashlib.sha256(exe.read_bytes()).hexdigest(), 'files': identity}, indent=2), encoding='utf-8')
(out / 'summary.json').write_text(json.dumps({'passed': True, 'cases': cases, 'scope': 'Actual Windows Qt/GL dock/float, keyboard and colors at DPR1/1.5; no physical IME candidate coverage.'}, indent=2), encoding='utf-8')
print(out)
