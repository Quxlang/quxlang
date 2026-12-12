#!/usr/bin/env python3
"""Prepare and measure controlled variants of an existing mixed bulk benchmark build."""

import argparse
import difflib
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess

from run import digest, prepare_executables


def replace_once(path, original, replacement):
    """Apply one explicit experimental change and reject a mismatched source snapshot."""
    text = path.read_text()
    if text.count(original) != 1:
        raise ValueError(f'Expected one occurrence in {path}: {original}')
    path.write_text(text.replace(original, replacement))


def prepare(baseline, work):
    """Copy recorded sources and produce independent experiments without editing the runtime."""
    manifest = json.loads((baseline / 'builds.json').read_text())
    for name, expected in manifest['source_sha256'].items():
        assert digest(baseline / 'bundle' / name) == expected
    for name, expected in manifest['driver_sha256'].items():
        assert digest(baseline / name) == expected
    variants = ('no_payload_read', 'no_region_prescan', 'larger_transfer_budget', 'diagnostic')
    for variant in variants:
        target = work / variant
        shutil.copytree(baseline / 'bundle', target / 'bundle')
        main = target / 'bundle/modules/main/sources/mixed_bulk.qxs'
        runtime = target / 'bundle/modules/runtime/sources'
        if variant == 'no_payload_read':
            for name in ('mixed_bulk.cpp', 'mixed_bulk.hpp', 'barriers.h', 'barriers.S'):
                shutil.copyfile(baseline / name, target / name)
            for source, statement in (
                (main, 'checksum += IBC_LOAD#U64(@ADDR IBC_GETADDR(@PTR pointer));'),
                (target / 'mixed_bulk.hpp', 'checksum += pointer[0];'),
            ):
                text = source.read_text()
                if statement not in text:
                    raise ValueError(f'Missing checksum statement in {source}')
                source.write_text(text.replace(statement, ''))
        elif variant == 'no_region_prescan':
            replace_once(runtime / 'allocation_regions.qxs',
                '  IF (cache.region_changes_exceed(@limit (count / 16) + 1)) { cache.group_regions(); }', '')
        elif variant == 'larger_transfer_budget':
            replace_once(runtime / 'allocator_budget.qxs',
                'allocator_payload_budget_per_shard := allocator_payload_budget(\n'
                '    @memory_bytes allocator_host_memory_bytes, @shards allocator_transfer_shard_count);',
                'allocator_payload_budget_per_shard := 2147483648;')
            replace_once(runtime / 'layer2_growing.qxs',
                'allocator_transfer_queue_maximum_capacity OPTION NUMBER DEFAULT_VALUE(256);',
                'allocator_transfer_queue_maximum_capacity OPTION NUMBER DEFAULT_VALUE(32768);')
        else:
            regions = runtime / 'allocation_regions.qxs'
            replace_once(regions,
                '  IF (cache.region_changes_exceed(@limit (count / 16) + 1)) { cache.group_regions(); }',
                '  allocator_profile_plates++;\n'
                '  allocator_profile_entries += cache.used;\n'
                '  IF (cache.region_changes_exceed(@limit (count / 16) + 1)) {\n'
                '    allocator_profile_grouped++;\n'
                '    cache.group_regions();\n'
                '  }')
            with regions.open('a') as output:
                output.write('''
PRIVATE(MODULE) ::allocator_profile_plates VAR U64;
PRIVATE(MODULE) ::allocator_profile_entries VAR U64;
PRIVATE(MODULE) ::allocator_profile_grouped VAR U64;

DOC <$ Reports allocator configuration and plate-return counts for a single-threaded diagnostic run. $>
::allocator_profile_snapshot FUNCTION(): [7]U64
{
  VAR result [7]U64;
  result[0] := allocator_host_memory_bytes;
  result[1] := allocator_host_core_count AS U64;
  result[2] := allocator_transfer_shard_count AS U64;
  result[3] := allocator_payload_budget_per_shard AS U64;
  result[4] := allocator_profile_plates;
  result[5] := allocator_profile_entries;
  result[6] := allocator_profile_grouped;
  RETURN result;
}
''')
            replace_once(main, '    output.write_byte(10);',
                '    VAR diagnostics [7]U64 := RUNTIME_MODULE::allocator_profile_snapshot();\n'
                '    LOOP VALUE(index) FROM(0 AS SZ) UNTIL(7 AS SZ) DO { output.write_byte(32); output.write_unsigned(diagnostics[index]); }\n'
                '    output.write_byte(10);')
        changes = []
        for path in sorted((target / 'bundle').rglob('*.qxs')):
            relative = path.relative_to(target / 'bundle')
            original = baseline / 'bundle' / relative
            if path.read_bytes() != original.read_bytes():
                changes.extend(difflib.unified_diff(original.read_text().splitlines(True),
                    path.read_text().splitlines(True), fromfile=str(relative), tofile=str(relative)))
        (target / 'experiment.patch').write_text(''.join(changes))
    (work / 'baseline.json').write_text(json.dumps({'path': str(baseline),
        'manifest_sha256': digest(baseline / 'builds.json')}, indent=2) + '\n')


def measure(baseline, work, cycles, repetitions, orders, implementations):
    """Interleave fresh processes and retain whole-phase timings with workload validation."""
    manifest = json.loads((baseline / 'builds.json').read_text())
    provenance = json.loads((work / 'baseline.json').read_text())
    assert provenance['manifest_sha256'] == digest(baseline / 'builds.json')
    schedule = json.loads((baseline / 'schedules.json').read_text())['2147483648']
    binaries = {'quxlang': Path(manifest['executables']['quxlang']),
                'mimalloc': Path(manifest['executables']['mimalloc_default'])}
    assert digest(binaries['quxlang']) == manifest['binary_sha256']['quxlang']
    assert digest(binaries['mimalloc']) == manifest['binary_sha256']['mimalloc_default']
    for name in ('no_payload_read', 'no_region_prescan', 'larger_transfer_budget'):
        binaries[name] = work / name / 'quxlang/output/allocations'
    binaries['mimalloc_no_payload_read'] = work / 'no_payload_read/mimalloc'
    if implementations:
        binaries = {name: binaries[name] for name in implementations}
    environment = {key: value for key, value in os.environ.items()
                   if not key.startswith(('Malloc', '_Malloc', 'MIMALLOC_'))}
    results = {'cycles': cycles, 'repetitions': repetitions, 'schedule': schedule,
               'baseline': provenance, 'binary_sha256': {name: digest(path) for name, path in binaries.items()},
               'source_sha256': {str(path.relative_to(work)): digest(path)
                   for path in sorted(work.rglob('*')) if path.suffix in ('.qxs', '.cpp', '.hpp', '.yml')},
               'samples': []}
    for order in orders:
        for repetition in range(repetitions):
            names = list(binaries)
            names = names[repetition:] + names[:repetition]
            for name in names:
                arguments = ([str(cycles), '2147483648', str(order)] if name.startswith('mimalloc') else
                             [f'--n={cycles}', '--memory=2147483648', f'--order={order}'])
                command = [str(binaries[name]), *arguments]
                values = list(map(int, subprocess.check_output(command, env=environment, text=True).split()))
                allocation, release, frequency, checksum, operations, count, memory, fingerprint = values[:8]
                assert count == schedule['count'] and memory == 2147483648
                assert fingerprint == schedule['fingerprint'] and values[10:] == schedule['class_counts']
                assert operations == cycles * count
                expected = 0 if 'no_payload_read' in name else count * (count + 1) // 2 * cycles
                assert checksum == expected & ((1 << 64) - 1)
                assert min(allocation, release) / frequency >= 3
                row = {'name': name, 'order': order, 'repetition': repetition, 'command': command,
                       'values': values, 'allocation_ns': allocation / frequency * 1e9 / operations,
                       'free_ns': release / frequency * 1e9 / operations}
                results['samples'].append(row)
                print(name, order, repetition, f'alloc={row["allocation_ns"]:.3f} free={row["free_ns"]:.3f}', flush=True)
                (work / 'controls.json').write_text(json.dumps(results, indent=2) + '\n')
    for order in orders:
        for name in binaries:
            rows = [row for row in results['samples'] if row['name'] == name and row['order'] == order]
            print(order, name, 'median free ns', statistics.median(row['free_ns'] for row in rows), flush=True)


def build(baseline, work):
    """Compile prepared experiments with the baseline compiler and C++ configuration."""
    manifest = json.loads((baseline / 'builds.json').read_text())
    assert digest(Path(manifest['qxc'])) == manifest['qxc_sha256']
    commands = []

    def execute(command):
        commands.append(list(map(str, command)))
        subprocess.run(commands[-1], check=True)

    binaries = {}
    for name in ('diagnostic', 'no_payload_read', 'no_region_prescan', 'larger_transfer_budget'):
        target = work / name
        execute([manifest['qxc'], 'build', target / 'bundle', target / 'quxlang', 'native'])
        binaries[name] = target / 'quxlang/output/allocations'
    target = work / 'no_payload_read'
    command = next(command for command in manifest['commands']
                   if command[0] == 'clang++' and command[-1] == manifest['executables']['mimalloc_default'])
    command = [str(target / Path(value).name) if Path(value).name in ('mixed_bulk.cpp', 'barriers.S')
               else value for value in command]
    command[-1] = str(target / 'mimalloc')
    execute(command)
    binaries['mimalloc_no_payload_read'] = target / 'mimalloc'
    prepare_executables(binaries, execute)
    (work / 'builds.json').write_text(json.dumps({'commands': commands,
        'binary_sha256': {name: digest(path) for name, path in binaries.items()}}, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', choices=('prepare', 'build', 'measure'))
    parser.add_argument('--baseline', required=True, type=Path)
    parser.add_argument('--work-dir', required=True, type=Path)
    parser.add_argument('--cycles', type=int, default=80)
    parser.add_argument('--repetitions', type=int, default=3)
    parser.add_argument('--orders', nargs='+', type=int, choices=(0, 1), default=[0, 1])
    parser.add_argument('--implementations', nargs='+', choices=('quxlang', 'mimalloc',
                        'no_payload_read', 'mimalloc_no_payload_read', 'no_region_prescan', 'larger_transfer_budget'))
    arguments = parser.parse_args()
    if arguments.cycles < 1 or arguments.repetitions < 1:
        parser.error('cycles and repetitions must be positive')
    arguments.work_dir.mkdir(parents=True, exist_ok=True)
    if arguments.stage == 'prepare':
        prepare(arguments.baseline.resolve(), arguments.work_dir.resolve())
    elif arguments.stage == 'build':
        build(arguments.baseline.resolve(), arguments.work_dir.resolve())
    else:
        measure(arguments.baseline.resolve(), arguments.work_dir.resolve(), arguments.cycles,
                arguments.repetitions, arguments.orders, arguments.implementations)
