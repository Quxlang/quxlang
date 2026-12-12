"""Plot exclusive inline-function sample estimates for the fixed 2 GiB FIFO workload."""
import argparse
from collections import Counter
import json
import re
import statistics

import matplotlib
matplotlib.use('Agg')
matplotlib.rcParams['text.parse_math'] = False
import matplotlib.pyplot as plt


def function_label(name):
    """Collapse size-class specializations while preserving the function identity."""
    if name.startswith('MODULE('):
        name = re.sub(r'MODULE\([^)]*\)::', '', name)
        while re.search(r'!\$\[\d+\]\{[^{}]*\}', name):
            name = re.sub(r'!\$\[\d+\]\{[^{}]*\}', '', name)
        name = name.replace('::.', '::') + '()'
    if name == 'allocator_allocate_dynamic()':
        return 'Layer-0 allocation fast path (inlined)\nallocator_allocate_dynamic()'
    if name == 'allocator_deallocate_dynamic()':
        return 'Layer-0 free fast path (inlined)\nallocator_deallocate_dynamic()'
    if name.startswith('mixed_bulk_workload'):
        return 'mixed_bulk_workload::run() [benchmark]'
    if name.startswith('std::') and 'vector<' in name:
        return 'std::vector::operator[]() [benchmark]'
    if name.startswith(('benchmark_barrier::', 'ALLOCATION_')):
        return name + ' [benchmark]'
    return name


def render(work):
    """Scale sampled exclusive function weights to measured whole-phase means."""
    data = json.loads((work / 'attribution.json').read_text())
    timings = json.loads((work / 'timings.json').read_text())
    estimates = {}
    for phase, metric in enumerate(('allocation_ns', 'free_ns')):
        figure, axes = plt.subplots(2, 1, figsize=(13, 10))
        largest = 0
        for axis, (name, record) in zip(axes, data.items()):
            binary = 'quxlang-profile' if name == 'Quxlang' else 'mimalloc'
            mean = statistics.mean(row[metric] for row in timings if row['name'] == binary and row['order'] == 0)
            weights = Counter()
            for function, weight in record['weights'][phase].items():
                weights[function_label(function)] += weight
            total = sum(weights.values())
            values = {function: weight / total * mean for function, weight in weights.items()}
            estimates.setdefault(name, {})[metric] = values
            top = Counter(values).most_common(12)
            if len(values) > 12:
                top.append(('Other named functions (see data)', sum(value for key, value in values.items() if key not in dict(top))))
            labels = [item[0] for item in top]
            heights = [item[1] for item in top]
            largest = max(largest, max(heights))
            axis.barh(labels, heights, color='#286d9c' if name == 'Quxlang' else '#b86829')
            axis.invert_yaxis()
            for y, value in enumerate(heights):
                axis.text(value + 0.015, y, f'{value:.2f}', va='center', fontsize=9)
            axis.set_title(f'{name}: {mean:.3f} ns/operation; {record["phase_samples"][phase]} phase samples', loc='left')
            axis.set_xlabel('Estimated average ns/operation (exclusive function attribution)')
            axis.grid(axis='x', alpha=0.2)
        for axis in axes:
            axis.set_xlim(0, largest * 1.16)
        title = 'Allocation' if phase == 0 else 'Deallocation'
        figure.suptitle(f'{title} — fixed 2 GiB mixed 8–128 B workload, FIFO\nFirst pass included · Release optimization + debug information + frame pointers')
        figure.tight_layout(rect=(0, 0.025, 1, 0.94))
        figure.text(0.02, 0.01, 'Sampling estimates, not per-function timers. Inline attribution uses DWARF; size-class specializations are combined.', fontsize=9)
        figure.savefig(work / (metric + '.png'), dpi=160)
        plt.close(figure)
    (work / 'function-estimates.json').write_text(json.dumps(estimates, indent=2) + '\n')


if __name__ == '__main__':
    from pathlib import Path
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    render(parser.parse_args().work)
