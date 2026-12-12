#!/usr/bin/env python3
"""Render average phase times and sample-derived costs from mixed bulk profiles."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt


def render(baseline, profile):
    """Normalize sample counts by the corresponding profiled process's pair time."""
    output = profile / 'charts'
    output.mkdir(exist_ok=True)
    plt.rcParams.update({'font.size': 11, 'axes.spines.top': False,
        'axes.spines.right': False, 'axes.spines.left': False})
    results = json.loads((baseline / 'results.json').read_text())
    figure, axis = plt.subplots(figsize=(10, 4))
    labels = []
    for case in results['results']:
        for name, label in [('quxlang', 'Quxlang'), ('mimalloc_default', 'mimalloc')]:
            index = len(labels)
            labels.append(case['order'] + ' · ' + label)
            for offset, key, color in [(-0.18, 'allocation_ns', '#3178ad'), (0.18, 'free_ns', '#ce713b')]:
                value = case['summary'][name][key]['median']
                axis.barh(index + offset, value, height=0.32, color=color,
                    label=('Allocate' if offset < 0 else 'Free') if index == 0 else None)
                axis.text(value + 0.04, index + offset, f'{value:.3f}', va='center')
    axis.set_yticks(range(len(labels)), labels)
    axis.invert_yaxis()
    axis.set_xlim(0, 4)
    axis.set_xlabel('Average ns per allocation or per free (whole-phase timing)')
    axis.set_title('Mixed 2 GiB workload · directly timed phases', loc='left', fontweight='bold')
    axis.legend(frameon=False, loc='lower right')
    figure.tight_layout()
    figure.savefig(output / 'bulk-phase-ns.png', dpi=180, bbox_inches='tight')
    plt.close(figure)

    counts = Counter()
    for line in (profile / 'profile-quxlang.txt').read_text().splitlines():
        match = re.match(r'    \+ (\d+) (.*)', line)
        if not match:
            continue
        number, text = int(match[1]), match[2]
        if 'mixed_bulk::__BENCHMARK_STANDALONE' in text:
            label = 'Inlined allocator + benchmark loops [unresolved]'
        elif 'layer2_acquire_full_cache' in text:
            label = 'Allocator: plate refill / region allocation'
        elif 'layer3_region_return_plate' in text and 'qxs:550' in text:
            label = 'Allocator: scan plate for region changes'
        elif 'layer3_region_return_plate' in text and 'qxs:551' in text:
            label = 'Allocator: return batches / bitmap updates'
        elif '+ 0x1402fc ' in text:
            label = 'Benchmark: opaque payload write'
        else:
            label = 'Other / unresolved'
        counts[label] += number
    assert sum(counts.values()) == 16880
    leaf = (profile / 'profile-mimalloc.txt').read_text().split('Sort by top of stack, same collapsed')[1].split('Binary Images:')[0]
    wanted = {'mixed_bulk_workload<false>::run(unsigned long, unsigned long)': 'Inlined allocator + benchmark loops [unresolved]',
        'madvise': 'OS: madvise', 'mi_page_free_list_extend': 'Allocator: build page free lists',
        'ALLOCATION_WRITE_WORD': 'Benchmark: opaque payload write',
        'mi_page_queue_find_free_ex': 'Allocator: find a page with free space',
        'mach_absolute_time': 'OS: clock reads from allocator paths',
        '_mi_malloc_generic': 'Allocator: generic allocation', 'mi_bin': 'Allocator: size-bin selection'}
    other = Counter()
    for line in leaf.splitlines():
        match = re.match(r'\s+(.+?)  \(in .*\)\s+(\d+)\s*$', line)
        if match and match[1] in wanted:
            other[wanted[match[1]]] += int(match[2])
    other['Other / unresolved'] = 16886 - sum(other.values())
    figure, axes = plt.subplots(2, 1, figsize=(12, 10))
    data = {}
    for axis, name, values, total, filename in zip(axes, ['Quxlang', 'mimalloc'],
            [counts, other], [16880, 16886], ['profile-run.txt', 'profile-mimalloc-run.txt']):
        timing = list(map(int, (profile / filename).read_text().split()))
        pair_ns = (timing[0] + timing[1]) / timing[2] * 1e9 / timing[4]
        rows = sorted(values.items(), key=lambda item: -item[1])
        costs = [number / total * pair_ns for label, number in rows]
        colors = ['#7b8591' if 'unresolved' in label else '#8662a0' if label.startswith('Benchmark') else '#ce713b' if ('scan plate' in label or 'return batches' in label) else '#3178ad' for label, number in rows]
        axis.barh(range(len(rows)), costs, color=colors, height=0.65)
        axis.set_yticks(range(len(rows)), [label for label, number in rows])
        axis.invert_yaxis()
        axis.set_xlim(0, 4.7)
        for index, cost in enumerate(costs):
            axis.text(cost + 0.04, index, f'{cost:.3f} ns', va='center')
        axis.set_title(f'{name} · profiled run: {pair_ns:.3f} ns per allocation/free pair', loc='left', fontweight='bold')
        axis.set_xlabel('Estimated average ns per allocation/free pair')
        data[name] = dict(zip([label for label, number in rows], costs))
    figure.suptitle('FIFO · finer profile breakdown in nanoseconds', x=0.04, ha='left', fontweight='bold')
    figure.tight_layout(rect=(0, 0.055, 1, 0.96), h_pad=2)
    figure.text(0.04, 0.01, 'Estimates = sample share × measured pair time in the profiled run. Sampling overhead may affect those runs.\nGray combines benchmark bookkeeping and inlined allocator work. Quxlang uses call-path groups; mimalloc uses leaf functions.', fontsize=9)
    figure.savefig(output / 'bulk-detailed-ns.png', dpi=180, bbox_inches='tight')
    (output / 'bulk-detailed-ns.json').write_text(json.dumps(data, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', required=True, type=Path)
    parser.add_argument('--profile', required=True, type=Path)
    arguments = parser.parse_args()
    render(arguments.baseline, arguments.profile)
