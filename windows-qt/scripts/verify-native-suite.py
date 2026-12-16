"""Run every native Qt test executable serially with isolated lifecycle data."""
import argparse
import datetime
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--configuration', choices=('Debug', 'Release'), default='Release')
parser.add_argument('--output', type=Path)
parser.add_argument('--suite', action='append', help='Run only the named executable (without .exe)')
parser.add_argument('--ai-root', type=Path, help='Use already installed local AI models; tests never install or download components')
parser.add_argument('--psd', type=Path, help='Optional PSD fixture for the real-file benchmarks')
args = parser.parse_args()
expected_suites = {
    'alpha_blur_tests',
    'adjustment_panel_tests', 'advanced_psd_tests', 'ai_gui_tests', 'brush_tests',
    'cloud_ai_tests',
    'core_tests', 'curve_properties_tests', 'diagnostics_gui_tests', 'diagnostics_tests',
    'gpu_gui_tests', 'gui_tests', 'home_performance_tests', 'lifecycle_gui_tests',
    'panel_workspace_tests', 'psd_open_tests', 'scheduler_reentrancy_tests',
    'soft_selection_tests', 'text_color_interaction_tests', 'zoom_presentation_tests',
    'project_stream_tests',
    'storage_fault_tests',
    'psd_roundtrip_tests',
}
if args.suite and set(args.suite) - expected_suites:
    parser.error('Unknown suite: ' + ', '.join(sorted(set(args.suite) - expected_suites)))
planned = sorted(set(args.suite) if args.suite else expected_suites)
out = (args.output or root / 'validation' / ('native-suite-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f'))).resolve()
out.mkdir(parents=True, exist_ok=True)
binary = root / 'build' / args.configuration / args.configuration
# Child-only controls from an earlier run must not enable a session writer,
# automation endpoint, capture-only mode, or an unrelated evidence directory.
env = {key: value for key, value in os.environ.items() if not key.upper().startswith('COMPOSITOR_')}
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env.get('PATH', ''), QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1')
if args.ai_root:
    env['COMPOSITOR_AI_ROOT'] = str(args.ai_root.resolve())
if args.psd:
    env['COMPOSITOR_ZOOM_PSD'] = env['COMPOSITOR_PERF_PSD'] = str(args.psd.resolve())
results = []

def write_summary(completed=False):
    passed = completed and len(results) == len(planned) and all(row['passed'] for row in results)
    summary = {'passed': passed, 'completed': completed, 'plannedSuites': planned, 'suites': results}
    temporary = out / 'summary.json.tmp'
    temporary.write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding='utf-8')
    temporary.replace(out / 'summary.json')
    return passed

write_summary()
for name in planned:
    executable = binary / (name + '.exe')
    print('Running ' + name, flush=True)
    child_env = env.copy()
    evidence = out / name / 'evidence'
    evidence.mkdir(parents=True, exist_ok=True)
    child_env.update(COMPOSITOR_TEST_EVIDENCE=str(evidence), COMPOSITOR_PERF_OUTPUT=str(evidence), COMPOSITOR_ZOOM_EVIDENCE=str(evidence))
    result = {'name': name, 'passed': False}
    try:
        xml = out / (name + '.xml')
        # A stale result from an earlier run must never count as current evidence.
        xml.unlink(missing_ok=True)
        if not executable.is_file():
            raise FileNotFoundError('Expected test executable is missing: ' + str(executable))
        if name == 'lifecycle_gui_tests':
            data = out / ('lifecycle-data-' + datetime.datetime.now().strftime('%H%M%S%f'))
            child_env['COMPOSITOR_LIFECYCLE_DATA'] = str(data.resolve())
            with (out / 'lifecycle-prepare.txt').open('wb') as log:
                subprocess.run([str(executable), '--prepare', str(data.resolve())], env=child_env, stdout=log, stderr=subprocess.STDOUT, timeout=180, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        with (out / (name + '.txt')).open('wb') as log:
            run = subprocess.run([str(executable), '-v1', '-o', str((out / (name + '-qt.txt')).resolve()) + ',txt', '-o', str(xml.resolve()) + ',junitxml'], env=child_env, stdout=log, stderr=subprocess.STDOUT, timeout=1800 if name in ('lifecycle_gui_tests','gui_tests') else 600, creationflags=subprocess.CREATE_NO_WINDOW)
        result['exitCode'] = run.returncode
        test = ET.parse(xml).getroot()
        if test.tag != 'testsuite':
            raise ValueError('Expected a Qt JUnit testsuite result')
        result.update({key: int(test.get(key, '0')) for key in ('tests', 'failures', 'errors', 'skipped')})
        for case in test.iter('testcase'):
            for problem in (*case.findall('failure'), *case.findall('error')):
                print(name, case.get('name'), problem.get('message', '')[:500], flush=True)
        result['skips'] = [{'name': case.get('name'), 'reason': case.find('skipped').get('message')} for case in test.iter('testcase') if case.find('skipped') is not None]
        result['passed'] = run.returncode == 0 and result['tests'] > 0 and result['failures'] == result['errors'] == 0
    except Exception as error:
        result.update(passed=False, error=str(error))
    results.append(result)
    write_summary()
    print(json.dumps(result, ensure_ascii=False), flush=True)
raise SystemExit(0 if write_summary(completed=True) else 1)
