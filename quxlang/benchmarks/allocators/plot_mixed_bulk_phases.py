#!/usr/bin/env python3
"""Separate existing mixed-bulk sample costs into allocation and free phase charts."""
import argparse
import json
import re
from pathlib import Path
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt


def render(profile):
    """Estimate named path costs and retain unassigned time as a phase residual."""
    times = {}
    scales = {}
    for name, file, total in [('Quxlang', 'profile-run.txt', 16880), ('mimalloc', 'profile-mimalloc-run.txt', 16886)]:
        values = list(map(int, (profile / file).read_text().split()))
        times[name] = [value / values[2] * 1e9 / values[4] for value in values[:2]]
        scales[name] = sum(times[name]) / total
    counts = {'Quxlang': [{}, {}], 'mimalloc': [{}, {}]}
    for line in (profile / 'profile-quxlang.txt').read_text().splitlines():
        match = re.match(r'    \+ (\d+) (.*)', line)
        if not match:
            continue
        number, text = int(match[1]), match[2]
        key = None
        phase = 0
        if 'layer2_acquire_full_cache' in text:
            key = 'Allocator: region refill' if 'memory.qxs:816' in text else 'Allocator: other full-plate acquisition'
        elif '+ 0x1402fc ' in text:
            key = 'Benchmark: payload write'
        elif 'layer3_region_return_plate' in text:
            phase = 1
            key = ('Allocator: preliminary region scan' if 'qxs:550' in text else
                   'Allocator: region batches / bitmap updates' if 'qxs:551' in text else
                   'Allocator: other plate-return instructions')
        if key:
            counts['Quxlang'][phase][key] = counts['Quxlang'][phase].get(key, 0) + number
    tree = (profile / 'profile-mimalloc.txt').read_text().split('Call graph:')[1].split('Total number in stack')[0]
    for block in re.split(r'(?=^          \d+ )', tree, flags=re.M)[1:]:
        first = block.splitlines()[0]
        number = int(first.split()[0])
        if ' + 228 ' in first:
            counts['mimalloc'][0]['Benchmark: payload write'] = number
            continue
        if ' + 264 ' in first or '_mi_malloc_generic ' in first:
            phase = 0
        elif ' + 448 ' in first or ' + 512 ' in first or 'mi_free_try_collect_mt ' in first:
            phase = 1
        else:
            continue
        accounted = 0
        for symbol, label in [('madvise', 'OS: madvise from allocator'),
                ('mi_page_free_list_extend', 'Allocator: build page free lists'),
                ('mach_absolute_time', 'OS: clock reads from allocator'), ('mi_bin', 'Allocator: size-bin selection')]:
            value = sum(int(match[1]) for line in block.splitlines()[1:]
                        if (match := re.search(r'(\d+) ' + re.escape(symbol) + r'  \(in', line)))
            if value:
                counts['mimalloc'][phase][label] = counts['mimalloc'][phase].get(label, 0) + value
                accounted += value
        label = 'Allocator: other allocation slow paths' if phase == 0 else 'Allocator: other page retirement / collection'
        counts['mimalloc'][phase][label] = counts['mimalloc'][phase].get(label, 0) + number - accounted
    output = profile / 'charts'
    data = {}
    for phase, action in enumerate(('allocation', 'deallocation')):
        figure, axes = plt.subplots(2, 1, figsize=(11, 7.8))
        data[action] = {}
        for axis, name in zip(axes, ('Quxlang', 'mimalloc')):
            costs = {label: count * scales[name] for label, count in counts[name][phase].items()}
            costs['Fast path + benchmark + unresolved (residual)'] = times[name][phase] - sum(costs.values())
            assert min(costs.values()) >= 0
            data[action][name] = {'measured_phase_ns': times[name][phase], 'estimated_components_ns': costs}
            rows = sorted(costs.items(), key=lambda row: -row[1])
            colors = ['#7b8591' if 'residual' in label else '#8662a0' if label.startswith('Benchmark') else '#3178ad' if phase == 0 else '#ce713b' for label, value in rows]
            axis.barh(range(len(rows)), [value for label, value in rows], color=colors, height=0.65)
            axis.set_yticks(range(len(rows)), [label for label, value in rows])
            axis.invert_yaxis()
            axis.set_xlim(0, 3.2)
            for index, (label, value) in enumerate(rows):
                axis.text(value + 0.035, index, f'{value:.3f} ns', va='center')
            axis.set_title(f'{name} — phase total {times[name][phase]:.3f} ns', loc='left', fontweight='bold')
            axis.set_xlabel(f'Average ns per {action}')
            for side in ('top', 'right', 'left'):
                axis.spines[side].set_visible(False)
        figure.suptitle(f'{action.capitalize()} only · mixed 2 GiB · FIFO · original allocator', x=0.03, ha='left', fontweight='bold')
        figure.tight_layout(rect=(0, 0.08, 1, 0.95), h_pad=2)
        figure.text(0.03, 0.02, 'Named costs estimated from existing samples × profiled-run pair time; gray is the measured phase total minus those costs.\nSampling window covers part of each run. These are approximate attributions, not individually timed functions.', fontsize=9)
        figure.savefig(output / f'bulk-{action}-breakdown.png', dpi=180, bbox_inches='tight')
        plt.close(figure)
    (output / 'bulk-phase-breakdown.json').write_text(json.dumps(data, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', type=Path)
    render(parser.parse_args().profile)
