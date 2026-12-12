"""Prepare isolated region-return experiments and measure fixed first-pass bulk workloads."""
import argparse
import difflib
import hashlib
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess


def prepare(baseline, work):
    """Copy the baseline bundle and replace only its layer-three plate return policy."""
    work.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((baseline / 'builds.json').read_text())
    compiler = Path(manifest['qxc'])
    assert hashlib.sha256(compiler.read_bytes()).hexdigest() == manifest['qxc_sha256']
    relative = Path('modules/runtime/sources/allocation_regions.qxs')
    original = (baseline / 'bundle' / relative).read_text()
    old = """  IF (cache.region_changes_exceed(@limit (count / 16) + 1)) { cache.group_regions(); }
  LOOP WHILE (cache.used > 0) DO { layer3_region_return_batch#(@count count, @block_size block_size)(@cache cache); }"""
    assert original.count(old) == 1
    variants = {}
    experiment = Path(__file__).parent / 'experiments/region_accumulators.qxs'
    for name in ('no_prescan', 'slots_1', 'slots_2', 'slots_4'):
        bundle = work / name / 'bundle'
        shutil.copytree(baseline / 'bundle', bundle)
        if name == 'no_prescan':
            replacement = old[old.index('  LOOP WHILE'):]
        else:
            slots = int(name[-1])
            replacement = f'  layer3_region_return_accumulated#(@count count, @block_size block_size, @slots {slots})(@cache cache);'
            shutil.copyfile(experiment, bundle / 'modules/runtime/sources/region_accumulators.qxs')
        changed = original.replace(old, replacement)
        (bundle / relative).write_text(changed)
        (work / name / 'experiment.patch').write_text(''.join(difflib.unified_diff(original.splitlines(True), changed.splitlines(True))))
        variants[name] = str(work / name / 'output/output/allocations')
    binaries = {'baseline': manifest['executables']['quxlang'], **variants,
                'mimalloc': manifest['executables']['mimalloc_default']}
    (work / 'experiment.json').write_text(json.dumps({'compiler': str(compiler), 'baseline': str(baseline), 'binaries': binaries}, indent=2))


def measure(work):
    """Interleave three first-pass measurements per variant, validating every result."""
    manifest = json.loads((work / 'experiment.json').read_text())
    binaries = manifest['binaries']
    rows = []
    hashes = {name: hashlib.sha256(Path(path).read_bytes()).hexdigest() for name, path in binaries.items()}
    (work / 'binary-hashes.json').write_text(json.dumps(hashes, indent=2))
    environment = {key: value for key, value in os.environ.items() if not key.startswith(('Malloc', '_Malloc', 'MIMALLOC_'))}
    for order in range(2):
        for repetition in range(3):
            names = list(binaries)
            names = names[repetition:] + names[:repetition]
            for name in names:
                arguments = ['1', '2147483648', str(order)] if name == 'mimalloc' else ['--n=1', '--memory=2147483648', f'--order={order}']
                command = [binaries[name], *arguments]
                result = subprocess.run(command, env=environment, text=True, capture_output=True, check=True)
                values = list(map(int, result.stdout.split()))
                assert len(values) == 15 and values[4] == values[5] == 43296041
                assert values[6] == 2147483648 and values[3] == values[5] * (values[5] + 1) // 2
                assert values[0] == values[8] and values[1] == values[9]
                assert values[7] == 17872997042411985342
                assert values[10:] == [8659208, 8659208, 8659208, 8659209, 8659208]
                row = {'name': name, 'order': order, 'repetition': repetition, 'command': command, 'values': values,
                       'allocation_ns': values[0] / values[2] * 1e9 / values[4], 'free_ns': values[1] / values[2] * 1e9 / values[4]}
                rows.append(row)
                (work / 'timings.json').write_text(json.dumps(rows, indent=2))
                print(name, order, repetition, f"alloc {row['allocation_ns']:.3f}, free {row['free_ns']:.3f}", flush=True)
    for order in range(2):
        for name in binaries:
            samples = [row for row in rows if row['name'] == name and row['order'] == order]
            print(order, name, *[round(statistics.mean(row[key] for row in samples), 3) for key in ('allocation_ns', 'free_ns')])


def report(work):
    """Plot average deallocation time with the observed range of three samples."""
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    rows = json.loads((work / 'timings.json').read_text())
    labels = {'baseline': 'Current scan + conditional grouping', 'no_prescan': 'Direct runs: no scan or grouping',
              'slots_1': '1 region accumulator', 'slots_2': '2 region accumulators',
              'slots_4': '4 region accumulators', 'mimalloc': 'mimalloc'}
    figure, axes = plt.subplots(1, 2, figsize=(13, 5), sharey=True)
    summary = []
    for order, axis in enumerate(axes):
        for position, (name, label) in enumerate(labels.items()):
            samples = [row for row in rows if row['name'] == name and row['order'] == order]
            values = [row['free_ns'] for row in samples]
            mean = statistics.mean(values)
            allocation = statistics.mean(row['allocation_ns'] for row in samples)
            summary.append({'order': order, 'variant': label, 'allocation_ns': allocation, 'free_ns': mean,
                            'free_min': min(values), 'free_max': max(values)})
            axis.barh(position, mean, xerr=[[mean-min(values)], [max(values)-mean]],
                      color='#b86829' if name == 'mimalloc' else '#286d9c', capsize=3)
            axis.text(max(values)+0.025, position, f'{mean:.3f}', va='center')
        axis.set_yticks(range(len(labels)), labels.values())
        axis.set_xlabel('Average ns per deallocation')
        axis.set_title(('FIFO', 'LIFO')[order])
        axis.grid(axis='x', alpha=0.2)
    axes[0].invert_yaxis()
    limit = max(item['free_max'] for item in summary) * 1.2
    for axis in axes:
        axis.set_xlim(0, limit)
    figure.suptitle('Region batching: fixed 2 GiB, mixed 8–128 B allocations')
    figure.tight_layout(rect=(0, .05, 1, .93))
    figure.text(.02, .015, 'Release · first pass included · 3 fresh processes per variant/order · whiskers show sample range')
    figure.savefig(work / 'deallocation.png', dpi=160)
    plt.close(figure)
    (work / 'summary.json').write_text(json.dumps(summary, indent=2))
    lines = ['# Region batching benchmark', '',
             'The fixed sequence allocates exactly 2 GiB in 43,296,041 objects of 8, 16, 32, 64, and 128 bytes before freeing them. Each fresh process executes one pass; the first pass is included. Three samples are interleaved per variant and free order. Times cover whole phases, including benchmark pointer-array and payload operations.', '',
             '| Order | Variant | Allocation ns | Free ns | Free range ns |',
             '|---|---|---:|---:|---:|']
    for item in summary:
        lines.append(f"| {('FIFO', 'LIFO')[item['order']]} | {item['variant']} | {item['allocation_ns']:.3f} | {item['free_ns']:.3f} | {item['free_min']:.3f}–{item['free_max']:.3f} |")
    lines += ['', 'The accumulator variants use one, two, or four fixed slots, a most-recent-region lookup, round-robin replacement, and a register accumulator for consecutive bits in one bitmap word. Flushes use the existing region locking, availability publication, and retirement protocol. Runtime source files are changed only in the copied experiment bundles.', '',
              'All variants use the prior sized-mask Release source snapshot and compiler. The live checkout has an additional UNLIKELY annotation on thread-cache initialization that is absent from every experiment variant. No profiling frame-pointer changes are enabled.', '',
              'The benchmark exercises ordered bulk lifetimes. It does not establish performance for random region order, concurrent frees, or frequent allocation/free alternation. No broad test suite was run.']
    (work / 'REPORT.md').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', choices=('prepare', 'measure', 'report'))
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--work', type=Path, required=True)
    args = parser.parse_args()
    if args.stage == 'prepare':
        prepare(args.baseline.resolve(), args.work.resolve())
    elif args.stage == 'measure':
        measure(args.work.resolve())
    else:
        report(args.work.resolve())
