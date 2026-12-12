#!/usr/bin/env python3
"""Plot whole-pass timings, sampled execution paths, and allocator drain controls."""

import argparse
import json
from pathlib import Path
import statistics

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt


def save(figure, directory, name):
    """Write a raster preview and a vector export with identical chart content."""
    figure.savefig(directory / (name + '.png'), dpi=180, bbox_inches='tight')
    figure.savefig(directory / (name + '.svg'), bbox_inches='tight')
    plt.close(figure)


def plot_timings(baseline, output):
    """Display phase medians normalized to one complete 2 GiB pass."""
    results = json.loads((baseline / 'results.json').read_text())
    count = results['schedule']['count']
    figure, axis = plt.subplots(figsize=(10.5, 4.6))
    rows = []
    for case in results['results']:
        for name, label in (('quxlang', 'Quxlang'), ('mimalloc_default', 'mimalloc')):
            summary = case['summary'][name]
            rows.append((case['order'] + ' · ' + label,
                         summary['allocation_ns']['median'] * count / 1e6,
                         summary['free_ns']['median'] * count / 1e6))
    for index, (label, allocation, release) in enumerate(rows):
        axis.barh(index, allocation, color='#3178ad', height=0.62, label='Allocate' if index == 0 else None)
        axis.barh(index, release, left=allocation, color='#ce713b', height=0.62,
                  label='Free' if index == 0 else None)
        axis.text(allocation / 2, index, f'{allocation:.1f} ms', ha='center', va='center', color='white')
        axis.text(allocation + release / 2, index, f'{release:.1f} ms', ha='center', va='center', color='white')
    axis.set_yticks(range(len(rows)), [row[0] for row in rows])
    axis.invert_yaxis()
    axis.set_xlim(0, 285)
    axis.set_xlabel('Milliseconds per complete 2 GiB pass')
    axis.set_title('Allocation and free phases', loc='left', fontweight='bold', pad=34)
    axis.text(0, 1.045, '43,296,041 mixed 8–128 B allocations · phase medians over repeated passes',
              transform=axis.transAxes, fontsize=10)
    axis.legend(loc='lower right', frameon=False)
    figure.text(0.13, -0.035, 'Phase times include benchmark bookkeeping and payload access. Three timer reads per pass.', fontsize=9)
    save(figure, output, 'bulk-phase-times')


def plot_samples(profile, output):
    """Compare sampled paths while explicitly retaining unresolved inlined loop costs."""
    samples = json.loads((profile / 'profile-summary.json').read_text())
    quxlang, mimalloc = samples['samples']['Quxlang'], samples['samples']['mimalloc']
    assert sum(quxlang) == samples['totals']['Quxlang']
    assert sum(mimalloc) == samples['totals']['mimalloc']
    labels = ['Inlined allocator fast paths + benchmark loops',
              'Allocator: allocation slow paths / refills',
              'Allocator: free slow paths / region return',
              'Benchmark: opaque payload write', 'Other / unresolved']
    colors = ['#7b8591', '#3178ad', '#ce713b', '#8662a0', '#d7dce2']
    figure, axes = plt.subplots(2, 1, figsize=(11, 7.2), sharex=True)
    shares = {}
    for axis, name, values in zip(axes, ('Quxlang', 'mimalloc'), (quxlang, mimalloc)):
        percentages = [100 * value / sum(values) for value in values]
        shares[name] = dict(zip(labels, percentages))
        axis.barh(range(5), percentages, color=colors, height=0.63)
        axis.set_yticks(range(5), labels)
        axis.invert_yaxis()
        axis.set_title(name, loc='left', fontweight='bold')
        for index, value in enumerate(percentages):
            axis.text(value + 0.8, index, f'{value:.1f}%', va='center', fontsize=10)
        axis.set_xlim(0, 85)
    axes[-1].set_xlabel('Percent of samples across allocation and free phases')
    figure.suptitle('Where execution samples land — FIFO', x=0.12, ha='left', fontweight='bold')
    figure.text(0.12, 0.005,
        '20 s profiles at 1 ms sampling intervals. Gray combines benchmark work and inlined allocator code.\n'
        'The remaining bars identify allocator or benchmark ownership; they are not percentages of free time alone.', fontsize=9)
    figure.subplots_adjust(hspace=0.45, bottom=0.13, top=0.91)
    (output / 'profile-shares.json').write_text(json.dumps(shares, indent=2) + '\n')
    save(figure, output, 'bulk-sampled-paths')


def plot_controls(profile, output):
    """Display controlled allocator changes with observed sample ranges."""
    results = json.loads((profile / 'controls/controls.json').read_text())
    cases = [('quxlang', 'Quxlang · current allocator', '#3178ad'),
             ('no_region_prescan', 'Quxlang · omit plate pre-scan', '#4c9791'),
             ('larger_transfer_budget', 'Quxlang · retain workload in plates', '#8662a0'),
             ('mimalloc', 'mimalloc · current allocator', '#7b8591')]
    figure, axes = plt.subplots(2, 1, figsize=(10.5, 7.2), sharex=True)
    summaries = []
    for axis, order, order_name in zip(axes, (0, 1), ('FIFO frees', 'LIFO frees')):
        for index, (name, label, color) in enumerate(cases):
            values = [row['free_ns'] for row in results['samples'] if row['order'] == order and row['name'] == name]
            assert len(values) == results['repetitions']
            median = statistics.median(values)
            summaries.append({'order': order_name, 'name': name, 'median_free_ns': median,
                              'min_free_ns': min(values), 'max_free_ns': max(values)})
            axis.barh(index, median, color=color, height=0.62,
                xerr=[[median - min(values)], [max(values) - median]], capsize=3, error_kw={'linewidth': 1})
            axis.text(max(values) + 0.05, index, f'{median:.3f}', va='center')
        axis.set_yticks(range(4), [case[1] for case in cases])
        axis.invert_yaxis()
        axis.set_title(order_name, loc='left', fontweight='bold')
        axis.set_xlim(0, 3.9)
    axes[-1].set_xlabel('Nanoseconds per free, calculated from whole-phase timing')
    figure.suptitle('Allocator controls — benchmark held constant', x=0.12, ha='left', fontweight='bold')
    figure.text(0.12, 0.005,
        'Three interleaved samples per case; whiskers show observed minimum–maximum.\n'
        'Retaining the workload uses a 2 GiB per-shard budget and larger queues; this increases memory retention.', fontsize=9)
    figure.subplots_adjust(hspace=0.45, bottom=0.13, top=0.91)
    (output / 'control-summary.json').write_text(json.dumps(summaries, indent=2) + '\n')
    save(figure, output, 'bulk-allocator-controls')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', required=True, type=Path)
    parser.add_argument('--profile', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    arguments = parser.parse_args()
    arguments.output.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({'font.size': 11, 'axes.spines.top': False, 'axes.spines.right': False,
                         'axes.spines.left': False, 'axes.axisbelow': True, 'axes.grid': True,
                         'axes.grid.axis': 'x', 'grid.alpha': 0.16})
    plot_timings(arguments.baseline, arguments.output)
    plot_samples(arguments.profile, arguments.output)
    plot_controls(arguments.profile, arguments.output)
