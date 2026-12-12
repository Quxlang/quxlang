#!/usr/bin/env python3
"""Compare Quxlang and mimalloc on complete, fixed-sequence bulk allocation passes."""

import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time

from run import (ROOT, REPOSITORY, add_cpp_build_arguments, cpp_build_flags, digest,
                 host_configuration,
                 mimalloc_documented_interface_flags, prepare_executables)
from mixed_bulk_report import write_report

MASK = (1 << 64) - 1


def build(work, args):
    """Build the current runtime and both mimalloc configurations with recorded provenance."""
    bundle = work / 'bundle'
    standard = REPOSITORY / 'quxlang/tests/testdata/testbundle/modules'
    for name in ('std', 'runtime', 'syscall', 'posix', 'io'):
        shutil.copytree(standard / name, bundle / 'modules' / name, dirs_exist_ok=True)
    shutil.copytree(ROOT / 'modules/main', bundle / 'modules/main', dirs_exist_ok=True)
    config = (ROOT / 'qxcbuild.yml').read_text().replace('benchmark: "::allocations"', 'benchmark: "::mixed_bulk"')
    (bundle / 'qxcbuild.yml').write_text(host_configuration(config))
    for name in ('barriers.h', 'barriers.S', 'mixed_bulk.cpp', 'mixed_bulk.hpp'):
        shutil.copyfile(ROOT / name, work / name)
    commands = []

    def execute(command):
        command = list(map(str, command))
        commands.append(command)
        subprocess.run(command, check=True)

    qxc = args.qxc.resolve()
    with (work / 'qxc-build.log').open('w') as log:
        commands.append([str(qxc), 'build', str(bundle), str(work / 'quxlang'), 'native'])
        subprocess.run(commands[-1], check=True, stdout=log, stderr=subprocess.STDOUT)
    mimalloc = args.mimalloc_source.resolve()
    flags, linker = cpp_build_flags(args)
    binaries = {'quxlang': work / 'quxlang/output/allocations'}
    for name, configuration in [('mimalloc_default', []),
                                ('mimalloc_documented_tls', mimalloc_documented_interface_flags())]:
        object_file = work / (name + '.o')
        execute(['clang', '-std=c17', '-O3', *flags, '-DNDEBUG', '-DMI_STATIC_LIB', *configuration,
                 '-I' + str(mimalloc / 'include'), '-c', mimalloc / 'src/static.c', '-o', object_file])
        binaries[name] = work / name
        execute(['clang++', '-std=c++17', '-O3', *flags, *linker, '-fsized-deallocation', '-DNDEBUG',
                 '-DMI_STATIC_LIB', '-fno-builtin-malloc', '-fno-builtin-free', '-pthread',
                 '-I' + str(mimalloc / 'include'), work / 'mixed_bulk.cpp', work / 'barriers.S', object_file,
                 '-o', binaries[name]])
    sdk = prepare_executables(binaries, execute)
    manifest = {'platform': platform.platform(), 'build_type': 'Release', 'default_steppings': True,
        'revision': subprocess.check_output(['git', '-C', str(REPOSITORY), 'rev-parse', 'HEAD'], text=True).strip(),
        'qxc': str(qxc), 'qxc_sha256': digest(qxc), 'commands': commands, 'sdk': sdk,
        'clang': subprocess.check_output(['clang', '--version'], text=True),
        'cpp_target': args.cpp_target, 'cpp_lto': args.cpp_lto,
        'mimalloc_revision': subprocess.check_output(['git', '-C', str(mimalloc), 'rev-parse', 'HEAD'], text=True).strip(),
        'mimalloc_status': subprocess.check_output(['git', '-C', str(mimalloc), 'status', '--porcelain'], text=True),
        'mimalloc_source': str(mimalloc),
        'mimalloc_source_sha256': {str(path.relative_to(mimalloc)): digest(path)
            for directory in ('include', 'src') for path in sorted((mimalloc / directory).rglob('*')) if path.is_file()},
        'executables': {name: str(path) for name, path in binaries.items()},
        'binary_sha256': {name: digest(path) for name, path in binaries.items()},
        'source_sha256': {str(path.relative_to(bundle)): digest(path) for path in sorted(bundle.rglob('*')) if path.is_file()},
        'driver_sha256': {name: digest(work / name) for name in ('mixed_bulk.cpp', 'mixed_bulk.hpp', 'barriers.S', 'barriers.h')}}
    (work / 'builds.json').write_text(json.dumps(manifest, indent=2) + '\n')


def reference(memory):
    """Independently calculate the fixed sequence counts and exact live-byte total."""
    groups, remainder = divmod(memory, 248)
    counts = [groups + bool(remainder & (8 << level)) for level in range(5)]
    fingerprint = 14695981039346656037
    for count in counts:
        fingerprint = ((fingerprint ^ count) * 1099511628211) & MASK
    assert sum(count * (8 << level) for level, count in enumerate(counts)) == memory
    return {'count': sum(counts), 'bytes': memory, 'class_counts': counts,
            'fingerprint': fingerprint, 'sequence_bytes': [8, 16, 32, 64, 128]}


def measure(work, args):
    """Validate complete schedules and time allocation and release at whole-pass boundaries."""
    memory_bytes = args.memory_mib * 1024 * 1024
    builds = json.loads((work / 'builds.json').read_text())
    for name, binary in builds['executables'].items():
        assert digest(Path(binary)) == builds['binary_sha256'][name]
    for name, expected in builds['source_sha256'].items():
        assert digest(work / 'bundle' / name) == expected
    assert digest(args.qxc.resolve()) == builds['qxc_sha256']
    for name, expected in builds['driver_sha256'].items():
        assert digest(ROOT / name) == expected
    assert digest(ROOT / 'modules/main/sources/mixed_bulk.qxs') == builds['source_sha256']['modules/main/sources/mixed_bulk.qxs']
    environment = {key: value for key, value in os.environ.items()
                   if not key.startswith(('Malloc', '_Malloc', 'MIMALLOC_'))}
    frequencies = {}
    budgets = (8, 16, 24, 248, 256, 504, 1048576, memory_bytes)
    expected = {}
    for budget in budgets:
        print(f'Building independent schedule reference for {budget} bytes', flush=True)
        expected[budget] = reference(budget)
    (work / 'schedules.json').write_text(json.dumps(expected, indent=2) + '\n')

    def sample(name, order, cycles, budget, timed):
        options = [f'--n={cycles}', f'--memory={budget}', f'--order={order}'] if name == 'quxlang' else [str(cycles), str(budget), str(order)]
        command = [builds['executables'][name], *options]
        started = time.monotonic()
        output = subprocess.check_output(command, text=True, env=environment)
        values = list(map(int, output.split()))
        allocation, release, frequency, checksum, freed, count, live_bytes, fingerprint, first_allocation, first_release = values[:10]
        plan = expected[budget]
        assert count == plan['count'] and live_bytes == budget
        assert values[10:] == plan['class_counts'] and fingerprint == plan['fingerprint']
        assert freed == count * cycles
        assert checksum == (count * (count + 1) // 2 * cycles) & MASK
        assert 0 <= first_allocation <= allocation and 0 <= first_release <= release and frequency > 0
        if timed:
            assert first_allocation > 0 and first_release > 0
        assert frequencies.setdefault(name, frequency) == frequency
        assert len(set(frequencies.values())) == 1
        result = {'seconds': min(allocation, release) / frequency,
                  'allocation_seconds': allocation / frequency, 'free_seconds': release / frequency,
                  'allocation_ns': allocation / frequency * 1e9 / freed,
                  'free_ns': release / frequency * 1e9 / freed,
                  'pair_ns': (allocation + release) / frequency * 1e9 / freed,
                  'first_allocation_seconds': first_allocation / frequency,
                  'first_free_seconds': first_release / frequency,
                  'first_total_seconds': (first_allocation + first_release) / frequency,
                  'frequency_hz': frequency, 'checksum': checksum, 'freed': freed,
                  'count': count, 'live_bytes': live_bytes, 'fingerprint': fingerprint,
                  'class_counts': values[10:],
                  'wall_seconds': time.monotonic() - started,
                  'utc': datetime.datetime.now(datetime.timezone.utc).isoformat()}
        if timed:
            print(f'order={order} {name} cycles={cycles} alloc={result["allocation_seconds"]:.3f}s '
                  f'free={result["free_seconds"]:.3f}s first_alloc={result["first_allocation_seconds"]:.3f}s '
                  f'first_free={result["first_free_seconds"]:.3f}s', flush=True)
        return result

    verification = []
    for order in (0, 1):
        for budget in budgets[:-1]:
            for name in builds['executables']:
                value = sample(name, order, 2, budget, False)
                verification.append({'implementation': name, 'order': order, 'memory_bytes': budget,
                                     'count': value['count'], 'checksum': value['checksum']})
    (work / 'verification.json').write_text(json.dumps({'passed': True, 'cases': verification}, indent=2) + '\n')
    print(f'PASS {len(verification)} schedule, payload, and count checks', flush=True)
    report = {'memory_bytes': memory_bytes, 'schedule': expected[memory_bytes],
              'repetitions': args.repetitions, 'includes_first_pass': True,
              'manifest_sha256': digest(work / 'builds.json'), 'runner_sha256': digest(Path(__file__)),
              'measurement_sha256': digest(REPOSITORY / 'quxlang/benchmarks/measurement.py'), 'results': []}
    for order in args.orders:
        print(f'TIMING mixed {args.memory_mib} MiB order={order}', flush=True)
        names = list(builds['executables'])
        samples = {name: [] for name in names}
        run_order = []
        for repetition in range(args.repetitions):
            for name in names[repetition % len(names):] + names[:repetition % len(names)]:
                samples[name].append(sample(name, order, args.cycles, memory_bytes, True))
                run_order.append(name)
        result = {'work': args.cycles, 'samples': samples, 'run_order': run_order}
        summary = {}
        for name, samples in result['samples'].items():
            summary[name] = {}
            metrics = ['allocation_ns', 'free_ns', 'pair_ns',
                       'first_allocation_seconds', 'first_free_seconds', 'first_total_seconds']
            for metric in metrics:
                values = [value[metric] for value in samples]
                summary[name][metric] = {'median': statistics.median(values), 'min': min(values), 'max': max(values)}
        report['results'].append({'order': 'FIFO' if order == 0 else 'LIFO',
                                  'objects_per_pass': expected[memory_bytes]['count'], **result, 'summary': summary})
        temporary = work / 'results.pending'
        temporary.write_text(json.dumps(report, indent=2) + '\n')
        temporary.replace(work / 'results.json')
        print(f'COMPLETE order={order} ' + json.dumps(summary), flush=True)


def main():
    """Build the matched drivers, verify their schedules, and measure complete passes."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work-dir', type=Path, default=REPOSITORY / 'tmp/allocator-comparison-out/mixed-bulk')
    parser.add_argument('--qxc', type=Path, default=REPOSITORY / 'misc/build/buildspaces/system-clang/quxlang/Release/qxc')
    parser.add_argument('--mimalloc-source', type=Path, required=True)
    parser.add_argument('--memory-mib', type=int, default=2048)
    parser.add_argument('--cycles', type=int, default=1)
    parser.add_argument('--orders', type=int, nargs='+', choices=(0, 1), default=[0, 1], help='0 is FIFO; 1 is LIFO.')
    parser.add_argument('--repetitions', type=int, default=3)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--build-only', action='store_true')
    mode.add_argument('--reuse-build', action='store_true')
    add_cpp_build_arguments(parser)
    args = parser.parse_args()
    if args.memory_mib < 1 or args.memory_mib * 1024 * 1024 > (1 << 63) - 1 or args.cycles < 1 or args.repetitions < 1:
        parser.error('memory, cycles, and repetitions must be positive and the byte budget must be below 2^63')
    if platform.architecture()[0] != '64bit':
        parser.error('mixed bulk allocation requires a 64-bit native host')
    work = args.work_dir.resolve()
    work.mkdir(parents=True, exist_ok=True)
    if not args.reuse_build:
        build(work, args)
    if not args.build_only:
        measure(work, args)
        write_report(work)


if __name__ == '__main__':
    main()
