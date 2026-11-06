"""One paired load/save measurement per synthetic 4K, 8K multilayer and 16K project."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import time
import uuid
import zlib

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--baseline', required=True, type=Path)
parser.add_argument('--candidate', required=True, type=Path)
parser.add_argument('--output', required=True, type=Path)
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
spec = importlib.util.spec_from_file_location('process_memory', root / 'scripts/windows-process-samples.py')
memory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(memory)


def digest(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


def create_project(path, size, layer_count):
    assets, layers, expected = [], [], []
    with path.open('xb') as file:
        file.write(b'CCOMP19\n')
        for layer in range(layer_count):
            offset = file.tell()
            encoded, pixels = hashlib.sha256(), hashlib.sha256()
            def write(data):
                file.write(data)
                encoded.update(data)
            def chunk(kind, data):
                write(struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data)))
            write(b'\x89PNG\r\n\x1a\n')
            chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
            compressor = zlib.compressobj(1)
            for y in range(size):
                # Repeat independent noisy 256-pixel rows to stay within the
                # format's 512 MiB encoded-asset limit even at 16K dimensions.
                seed = (0x6d2b79f5 + (y % 256) * 7919 + layer * 317) & 0xffffffff
                tile = bytearray()
                for x in range(256):
                    seed ^= (seed << 13) & 0xffffffff
                    seed ^= seed >> 17
                    seed ^= (seed << 5) & 0xffffffff
                    tile.extend((seed & 255, (seed >> 8) & 255, (seed >> 16) & 255, 255))
                row = bytes(tile) * (size // 256)
                pixels.update(row)
                compressed = compressor.compress(b'\0' + row)
                if compressed:
                    chunk(b'IDAT', compressed)
            chunk(b'IDAT', compressor.flush())
            chunk(b'IEND', b'')
            length = file.tell() - offset
            assert length <= 512 * 1024 * 1024
            asset = {'id': encoded.hexdigest(), 'width': size, 'height': size}
            assets.append(dict(asset, offset=offset, length=length))
            layers.append({'id': str(uuid.uuid4()), 'type': 'raster', 'name': 'Synthetic ' + str(layer), 'x': 0, 'y': 0, 'scale': 1, 'rotation': 0, 'opacity': 1 if layer == 0 else .7, 'visible': True, 'locked': False, 'blend': 'source-over', 'asset': asset})
            expected.append(pixels.hexdigest())
        project = {'format': 'com.compositor.windows', 'version': 19, 'width': size, 'height': size, 'resolution': 300, 'colorSpace': 'sRGB', 'colorMode': 'RGB', 'activeId': layers[-1]['id'], 'layers': layers}
        manifest = json.dumps({'format': 'com.compositor.container', 'version': 1, 'project': project, 'assets': assets}, separators=(',', ':')).encode()
        file.write(manifest)
        file.write(struct.pack('<Q', len(manifest)) + hashlib.sha256(manifest).digest() + b'CCEND19\n')
    return expected


def raw_hashes(path):
    with path.open('rb') as file:
        file.seek(-48, 2)
        footer = file.read(48)
        size = struct.unpack('<Q', footer[:8])[0]
        file.seek(-48 - size, 2)
        manifest = file.read(size)
        assert hashlib.sha256(manifest).digest() == footer[8:40]
        metadata = json.loads(manifest)
        assets = {entry['id']: entry for entry in metadata['assets']}
        hashes = []
        for layer in metadata['project']['layers']:
            asset = assets[layer['asset']['id']]
            file.seek(asset['offset'])
            assert file.read(8) == b'\x89PNG\r\n\x1a\n'
            decoder, pixels, pending, rows = zlib.decompressobj(), hashlib.sha256(), bytearray(), 0
            row_size = asset['width'] * 4
            while True:
                count, kind = struct.unpack('>I4s', file.read(8))
                data = file.read(count)
                assert struct.unpack('>I', file.read(4))[0] == zlib.crc32(kind + data)
                if kind == b'IDAT':
                    while data:
                        pending.extend(decoder.decompress(data, 65536))
                        data = decoder.unconsumed_tail
                        while len(pending) >= row_size + 1:
                            assert pending[0] == 0, 'Native writer is expected to use filter None'
                            pixels.update(memoryview(pending)[1:row_size + 1])
                            del pending[:row_size + 1]
                            rows += 1
                if kind == b'IEND':
                    assert decoder.eof and not pending and rows == asset['height']
                    break
            hashes.append(pixels.hexdigest())
        return hashes


env = {key: value for key, value in os.environ.items() if not key.startswith(('COMPOSITOR_', 'QT_'))}
env.update(PATH=str(root / '.tools/bin') + os.pathsep + env['PATH'], QT_QPA_PLATFORM='windows', QT_SCALE_FACTOR='1')
results = []
for size, count in ((4096, 1), (8192, 3), (16384, 1)):
    source = out / f'{size}-{count}.ccompx'
    expected = create_project(source, size, count)
    frozen = digest(source)
    row = {'size': size, 'layers': count, 'sourceBytes': source.stat().st_size, 'sourceSHA256': frozen, 'expectedPixelHashes': expected}
    print('Prepared ' + source.name, flush=True)
    for name, executable in (('baseline', args.baseline.resolve()), ('candidate', args.candidate.resolve())):
        destination = out / f'{size}-{count}-{name}'
        plan = out / f'{size}-{count}-{name}.json'
        plan.write_text(json.dumps({'schema': 1, 'outputRoot': str(destination), 'inputs': {'source': {'path': str(source), 'sha256': frozen}}, 'steps': [{'op': 'startup'}, {'op': 'open', 'input': 'source'}, {'op': 'save', 'output': 'copy.ccompx'}]}), encoding='utf-8')
        started = time.monotonic()
        peaks = {'peakWorkingSet': 0, 'peakCommit': 0}
        with (out / f'{size}-{count}-{name}.stdout.txt').open('wb') as stdout, (out / f'{size}-{count}-{name}.stderr.txt').open('wb') as stderr:
            process = subprocess.Popen([str(executable), '--benchmark-plan', str(plan)], env=env, stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                while process.poll() is None:
                    sample = memory.sample(process.pid)
                    for entry in sample['processes']:
                        for key in peaks:
                            peaks[key] = max(peaks[key], entry[key])
                    if time.monotonic() - started > 360 or peaks['peakCommit'] > 4 * 1024 ** 3:
                        raise RuntimeError('Owned load benchmark exceeded its time or memory limit')
                    time.sleep(.03)
            finally:
                if process.poll() is None:
                    process.terminate()
                    process.wait(timeout=10)
        if process.returncode:
            raise RuntimeError(name + ' failed: ' + str(process.returncode))
        report = json.loads((destination / 'result.json').read_text(encoding='utf-8'))
        assert report['passed'] and report['complete']
        assert raw_hashes(destination / 'copy.ccompx') == expected
        opening = next(item for item in report['results'] if item['op'] == 'open')
        row[name] = dict(peaks, executableSHA256=digest(executable), openMs=opening['ms'], firstPaintMs=opening['firstPaintMs'], totalSeconds=time.monotonic() - started, pixelsVerified=True)
        print(size, name, row[name], flush=True)
    assert digest(source) == frozen
    row['peakCommitReduction'] = 1 - row['candidate']['peakCommit'] / row['baseline']['peakCommit']
    results.append(row)
    (out / 'summary.json').write_text(json.dumps({'complete': len(results) == 3, 'singlePairedRunPerCase': True, 'cases': results}, indent=2), encoding='utf-8')
