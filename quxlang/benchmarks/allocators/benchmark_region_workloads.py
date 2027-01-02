"""Compare region-drain policies on randomized frees and existing allocator workloads."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess

from benchmark_region_batching import prepare as prepare_policies
from run import prepare_executables

VARIANTS = ('baseline', 'no_prescan', 'slots_1', 'slots_2', 'slots_4', 'mimalloc')
LABELS = ('Current grouping', 'No scan/grouping', '1 accumulator', '2 accumulators', '4 accumulators', 'mimalloc')


def prepare(baseline, work):
    """Copy matched source snapshots and emit three benchmark executables per policy."""
    prepare_policies(baseline, work)
    shutil.copytree(baseline / 'bundle', work / 'baseline/bundle')
    source = Path(__file__).parent
    target = (baseline / 'bundle/qxcbuild.yml').read_text().partition('outputs:')[0]
    config = ''.join(line for line in target.splitlines(keepends=True) if not line.startswith('    build_type:'))
    config += '    build_type: Release\noutputs:\n'
    for output, benchmark in (('bulk', 'mixed_bulk'), ('lifetimes', 'lifetimes'), ('mixed', 'mixed_allocations')):
        config += f'  {output}:\n    target: native\n    type: benchmark_executable\n    benchmark: "::{benchmark}"\n'
    for name in VARIANTS[:-1]:
        bundle = work / name / 'bundle'
        shutil.copyfile(source / 'modules/main/sources/mixed_bulk.qxs', bundle / 'modules/main/sources/mixed_bulk.qxs')
        (bundle / 'qxcbuild.yml').write_text(config)
    (work / 'cpp').mkdir()
    for name in ('mixed_bulk.cpp', 'mixed_bulk.hpp', 'lifetimes.cpp', 'mixed_allocations.cpp', 'barriers.h', 'barriers.S'):
        shutil.copyfile(source / name, work / 'cpp' / name)
    manifest_path = work / 'experiment.json'
    manifest = json.loads(manifest_path.read_text())
    manifest['binaries'] = {name: {program: str(work / 'cpp' / program if name == 'mimalloc' else work / name / 'output/output' / program)
                                  for program in ('bulk', 'lifetimes', 'mixed')} for name in VARIANTS}
    manifest['benchmark_sources'] = {str(path.relative_to(source)): hashlib.sha256(path.read_bytes()).hexdigest()
                                     for path in (source / 'mixed_bulk.cpp', source / 'mixed_bulk.hpp', source / 'modules/main/sources/mixed_bulk.qxs', source / 'experiments/region_accumulators.qxs')}
    manifest_path.write_text(json.dumps(manifest, indent=2))


def build_cpp(baseline, work):
    """Reuse the recorded mimalloc object and its exact Release link configuration."""
    manifest = json.loads((baseline / 'builds.json').read_text())
    original = next(command for command in manifest['commands'] if command[0] == 'clang++' and command[-1] == manifest['executables']['mimalloc_default'])
    commands = []
    binaries = {}
    for name, source in (('bulk', 'mixed_bulk.cpp'), ('lifetimes', 'lifetimes.cpp'), ('mixed', 'mixed_allocations.cpp')):
        command = [str(work / 'cpp' / source) if Path(part).name == 'mixed_bulk.cpp' else
                   str(work / 'cpp/barriers.S') if Path(part).name == 'barriers.S' else part for part in original]
        command[-1] = str(work / 'cpp' / name)
        if name == 'lifetimes':
            command.insert(1, '-DUSE_MIMALLOC')
        commands.append(command)
        subprocess.run(command, check=True)
        binaries[name] = work / 'cpp' / name
    def execute(command):
        commands.append(list(map(str, command)))
        subprocess.run(commands[-1], check=True)
    prepare_executables(binaries, execute)
    (work / 'cpp-builds.json').write_text(json.dumps(commands, indent=2))
    with (work / 'sequence.bin').open('wb') as output:
        subprocess.run([str(binaries['mixed']), '8000000', '0', '1'], stdout=output, check=True)
    assert (work / 'sequence.bin').stat().st_size == 8000000 * 4


def measure(work, suite):
    """Measure whole workloads once per process, preserving all three repetitions."""
    environment = {key: value for key, value in os.environ.items() if not key.startswith(('Malloc', '_Malloc', 'MIMALLOC_'))}
    if suite == 'random':
        cases = [('Randomized 2 GiB', 'bulk', ['--n=1', '--memory=2147483648', '--order=2'], ['1', '2147483648', '2'], 43296041)]
    else:
        cases = [
            ('Immediate pairs 16 B', 'lifetimes', ['--n=16000000', '--size=16', '--batch=1', '--threads=1', '--pattern=2'], ['16000000','16','1','1','2'],32000000),
            ('Rolling 4096 live, 64 B', 'lifetimes', ['--n=16000000', '--size=64', '--batch=4096', '--threads=1', '--pattern=2'], ['16000000','64','4096','1','2'],32000000),
            ('FIFO batches of 4096, 64 B', 'lifetimes', ['--n=16000000', '--size=64', '--batch=4096', '--threads=1', '--pattern=0'], ['16000000','64','4096','1','0'],32000000),
            ('Mixed toggle, 4096 slots/class', 'mixed', ['--n=8000000','--slots=4096','--threads=1','--passes=1'], ['8000000','4096','1','1'],8000000),
            ('Mixed toggle, 65536 slots/class', 'mixed', ['--n=8000000','--slots=65536','--threads=1','--passes=1'], ['8000000','65536','1','1'],8000000),
        ]
    if suite == 'immediate':
        cases = [cases[0]]
        case, program, quxlang_args, cpp_args, operations = cases[0]
        quxlang_args[0] = '--n=128000000'
        cpp_args[0] = '128000000'
        cases = [(case, program, quxlang_args, cpp_args, 256000000)]
    rows = []
    references = {}
    hashes = {}
    for case, program, quxlang_args, cpp_args, operations in cases:
        for repetition in range(3):
            names = VARIANTS[repetition:] + VARIANTS[:repetition]
            for name in names:
                binary = work / 'cpp' / program if name == 'mimalloc' else work / name / 'output/output' / program
                hashes[str(binary)] = hashlib.sha256(binary.read_bytes()).hexdigest()
                command = [str(binary), *(cpp_args if name == 'mimalloc' else quxlang_args)]
                with (work / 'sequence.bin').open('rb') as sequence:
                    result = subprocess.run(command, stdin=sequence if program == 'mixed' else subprocess.DEVNULL,
                                            env=environment, text=True, capture_output=True, check=True, timeout=180)
                values = list(map(int, result.stdout.split()))
                row = {'case': case, 'variant': name, 'repetition': repetition, 'command': command, 'values': values, 'operations': operations}
                if program == 'bulk':
                    assert len(values) == 15 and values[4] == values[5] == operations
                    assert values[6] == 2147483648 and values[3] == operations * (operations + 1) // 2
                    assert values[0] == values[8] and values[1] == values[9]
                    assert values[10:] == [8659208,8659208,8659208,8659209,8659208]
                    reference = values[3:8] + values[10:]
                    row['allocation_ns'] = values[0] / values[2] * 1e9 / operations
                    row['ns'] = values[1] / values[2] * 1e9 / operations
                else:
                    assert len(values) == (3 if program == 'lifetimes' else 5)
                    if program == 'lifetimes':
                        count = operations // 2
                        assert values[2] == count * (count + 1) // 2
                    reference = values[2:]
                    row['ns'] = values[0] / values[1] * 1e9 / operations
                assert reference == references.setdefault(case, reference), (case, name, reference, references[case])
                rows.append(row)
                (work / (suite + '-timings.json')).write_text(json.dumps(rows, indent=2))
                print(case, name, repetition, f"{row['ns']:.3f} ns", flush=True)
    (work / (suite + '-hashes.json')).write_text(json.dumps(hashes, indent=2))


def report(work):
    """Render separate randomized-free and nonbulk comparisons with sample ranges."""
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    summaries = []
    for suite in ('random', 'other'):
        rows = json.loads((work / (suite + '-timings.json')).read_text())
        if suite == 'other' and (work / 'immediate-timings.json').exists():
            rows = [row for row in rows if row['case'] != 'Immediate pairs 16 B']
            rows = json.loads((work / 'immediate-timings.json').read_text()) + rows
        cases = list(dict.fromkeys(row['case'] for row in rows))
        figure, axes = plt.subplots(len(cases), 1, figsize=(12, 4 * len(cases)), squeeze=False)
        for case, axis in zip(cases, axes[:, 0]):
            largest = 0
            for position, (name, label) in enumerate(zip(VARIANTS, LABELS)):
                samples = [row['ns'] for row in rows if row['case'] == case and row['variant'] == name]
                mean = statistics.mean(samples)
                summaries.append({'case': case, 'variant': name, 'mean_ns': mean, 'min_ns': min(samples), 'max_ns': max(samples)})
                axis.barh(position, mean, xerr=[[mean - min(samples)], [max(samples) - mean]], capsize=3,
                          color='#b86829' if name == 'mimalloc' else '#286d9c')
                axis.text(max(samples), position, f'  {mean:.2f}', va='center')
                largest = max(largest, max(samples))
            axis.set_yticks(range(len(LABELS)), LABELS)
            axis.invert_yaxis()
            axis.set_xlim(0, largest * 1.15)
            axis.set_title(case)
            axis.set_xlabel('ns per free' if suite == 'random' else 'ns per allocation or free (whole-workload average)')
            axis.grid(axis='x', alpha=.2)
        figure.suptitle('Region-drain policies: Release, first pass included; 3 samples, whiskers show range')
        figure.tight_layout(rect=(0, 0, 1, .97 if suite == 'other' else .90))
        figure.savefig(work / (suite + '.png'), dpi=150)
        plt.close(figure)
    (work / 'summary.json').write_text(json.dumps(summaries, indent=2))
    lines = ['# Region-drain workloads', '', '| Workload | ' + ' | '.join(LABELS) + ' |', '|---|' + '---:|' * len(LABELS)]
    for case in dict.fromkeys(row['case'] for row in summaries):
        values = [next(row['mean_ns'] for row in summaries if row['case'] == case and row['variant'] == name) for name in VARIANTS]
        lines.append('| ' + case + ' | ' + ' | '.join(f'{value:.3f}' for value in values) + ' |')
    lines += ['', 'The randomized bulk row reports ns/free. Other rows report elapsed workload time divided by total allocation-plus-free operations. Rolling and FIFO workloads each allocate and free 16 million objects. The immediate-pair follow-up uses 128 million objects; its original 16-million-object results are retained in other-timings.json. Mixed toggles execute 8 million operations using the same pregenerated MT19937 sequence; sizes are 8, 16, 24, 32, 48, 64, 128, and 256 bytes.', '',
              'Bulk allocation order and fixed-size free call sequence are preserved. Each size class pointer array is independently Fisher-Yates shuffled with one shared xorshift64 stream seeded with 20261211. Preparation occurs between the allocation timer and a separate free timer. All implementations must agree on the shuffle fingerprint, payload checksum, object counts, and byte total.', '',
              'All measurements use one thread and three fresh processes. No calibration or discarded warmup runs are used. The lifetime workloads time their whole loop; mixed toggles include worker startup and thread-local teardown, and exclude input loading and final live-object cleanup. Randomized bulk timings include pointer-array traversal and payload reads as well as allocator work.', '',
              'All policies use the same frozen runtime snapshot as the previous region-batching comparison. The current checkout has an additional thread-cache UNLIKELY annotation not included in these comparisons. Region policy changes are confined to copied benchmark bundles. No broad test suite was run.']
    (work / 'REPORT.md').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', choices=('prepare','cpp','random','other','immediate','report'))
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--work', type=Path, required=True)
    args = parser.parse_args()
    work = args.work.resolve()
    if args.stage == 'prepare':
        prepare(args.baseline.resolve(), work)
    elif args.stage == 'cpp':
        build_cpp(args.baseline.resolve(), work)
    elif args.stage in ('random', 'other', 'immediate'):
        measure(work, args.stage)
    else:
        report(work)
