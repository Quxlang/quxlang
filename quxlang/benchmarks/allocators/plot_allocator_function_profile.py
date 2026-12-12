"""Render function names from the December 11 shuffled-workload profile captures."""
import argparse
from collections import Counter
import json
from pathlib import Path
import xml.etree.ElementTree as ET

import matplotlib
matplotlib.use('Agg')
matplotlib.rcParams['text.parse_math'] = False
import matplotlib.pyplot as plt


def quxlang_samples(path):
    """Attribute known inlined loop ranges and retain enclosing slow-path symbols."""
    groups = [Counter(), Counter()]
    unresolved = 0
    for row in json.loads(path.read_text())['rows']:
        address = int(row['address'], 16) - 0x100000000
        names = ' '.join(row['name'])
        phase = None
        label = None
        if address == 0x13fafc:
            phase, label = 0, 'benchmark_barrier::write_word()'
        elif 0x14a398 <= address < 0x14a41c:
            phase, label = 0, 'mixed_bulk_workload::run() [benchmark, inlined]'
            if 0x14a3b0 <= address <= 0x14a3e8 or address >= 0x14a408:
                label = 'allocator_allocate_dynamic() [inlined]'
            elif address == 0x14a3ec:
                label = 'DEFAULT_ALLOCATOR<U64>::MULTI_ALLOC() [inlined]'
        elif 0x14a43c <= address < 0x14a4bc:
            phase, label = 1, 'mixed_bulk_workload::run() [benchmark, inlined]'
            if (0x14a44c <= address <= 0x14a460 or
                    0x14a468 <= address <= 0x14a490 or address >= 0x14a4a8):
                label = 'allocator_deallocate_dynamic() [inlined]'
        else:
            for symbol, channel, prefix in (
                ('layer2_acquire_full_cache', 0, 'slab_allocator::'),
                ('layer1_allocate', 0, 'slab_allocator::'),
                ('layer3_region_return_plate', 1, ''),
                ('layer1_deallocate', 1, 'slab_allocator::'),
                ('layer3_region_retire', 1, ''),
            ):
                if symbol in names:
                    phase, label = channel, prefix + symbol + '() [includes inlined callees]'
                    break
        if phase is None:
            unresolved += row['samples']
        else:
            groups[phase][label] += row['samples']
    return groups, unresolved


def mimalloc_samples(path):
    """Use the innermost symbol and identify phases from benchmark caller addresses."""
    tree = ET.parse(path)
    ids = {element.get('id'): element for element in tree.iter() if element.get('id')}
    def resolve(element):
        return ids[element.get('ref')] if element.get('ref') else element
    base = next(int(element.get('load-addr'), 16) for element in tree.iter('binary')
                if element.get('name') == 'mimalloc')
    groups = [Counter(), Counter()]
    unresolved = 0
    for row in tree.findall('.//row'):
        if int(resolve(row[0]).text) < 3000000000:
            continue
        stack = resolve(row[-1])
        if not len(stack):
            unresolved += 1
            continue
        frames = [resolve(frame) for frame in stack]
        addresses = [(int(frame.get('addr'), 16) - base) & ~3 for frame in frames]
        phase = (0 if any(0x1340 <= address < 0x13d8 for address in addresses) else
                 1 if any(0x13e8 <= address < 0x14c0 for address in addresses) else None)
        if phase is None:
            unresolved += 1
            continue
        label = frames[0].get('name', '[unresolved symbol]')
        if label.startswith('mixed_bulk_workload'):
            label = 'mixed_bulk_workload::run() [benchmark]'
        elif '::vector<' in label and 'operator[]' in label:
            label = 'std::vector<…>::operator[]() [benchmark]'
        elif '__libcpp_allocate' in label:
            label = 'std::__libcpp_allocate<…>()'
        elif '(' not in label:
            label += '()'
        groups[phase][label] += 1
    return groups, unresolved


def render(previous, capture, baseline):
    """Scale conditional function sample counts to the historical phase averages."""
    groups = {}
    unresolved = {}
    groups['Quxlang'], unresolved['Quxlang'] = quxlang_samples(previous / 'sample-mapping.json')
    groups['mimalloc'], unresolved['mimalloc'] = mimalloc_samples(capture / 'mimalloc-samples.xml')
    summary = json.loads((baseline / 'results.json').read_text())['results'][0]['summary']
    output = capture / 'charts'
    output.mkdir(exist_ok=True)
    data = {'workload': 'Historical shuffled mixed-size 2 GiB FIFO workload',
            'unassigned_samples': unresolved, 'phases': {}}
    for phase, action in enumerate(('allocation', 'deallocation')):
        heights = [max(3, min(12, len(groups[name][phase])) * 0.40 + 0.9) for name in groups]
        figure, axes = plt.subplots(2, 1, figsize=(14, sum(heights) + 1.5),
                                    gridspec_kw={'height_ratios': heights})
        data['phases'][action] = {}
        axis_max = max(max(groups[name][phase].values()) / sum(groups[name][phase].values()) *
                       summary[key]['allocation_ns' if phase == 0 else 'free_ns']['median']
                       for name, key in zip(groups, ('quxlang', 'mimalloc_default'))) * 1.2
        for axis, name, key in zip(axes, groups, ('quxlang', 'mimalloc_default')):
            duration = summary[key]['allocation_ns' if phase == 0 else 'free_ns']['median']
            total = sum(groups[name][phase].values())
            values = sorted(((label, count / total * duration, count)
                             for label, count in groups[name][phase].items()), key=lambda row: -row[1])
            data['phases'][action][name] = [{'function': label, 'estimated_ns': value, 'samples': count}
                                           for label, value, count in values]
            values = values[:12]
            axis.barh(range(len(values)), [row[1] for row in values],
                      color=['#8759a2' if 'benchmark' in row[0].lower() or 'ALLOCATION_WRITE' in row[0]
                             else '#287aa9' for row in values])
            axis.set_yticks(range(len(values)), [row[0] for row in values], fontsize=9)
            axis.invert_yaxis()
            axis.set_xlim(0, axis_max)
            for index, (label, value, count) in enumerate(values):
                axis.annotate(f'{value:.3f}', (value, index), xytext=(4, 0),
                              textcoords='offset points', va='center', fontsize=9)
            axis.set_title(f'{name} · {total:,} assigned samples', loc='left', fontweight='bold')
            axis.set_xlabel(f'Estimated average ns per {action}')
            axis.spines[['top', 'right']].set_visible(False)
        figure.suptitle(f'{action.capitalize()} by function · historical 2 GiB FIFO profile',
                         x=0.02, ha='left', fontweight='bold')
        figure.tight_layout(rect=(0, 0.08, 1, 0.97), h_pad=2)
        figure.text(0.02, 0.015,
                    'Earlier shuffled workload, before fixed-sequence and mask-size changes. Not a profile of the current benchmark.\n'
                    'Conditional sample shares × historical phase averages; unassigned samples excluded. These are estimates, not function timers.\n'
                    'Up to 12 functions shown per allocator; full list in function-estimates.json. Quxlang slow-path bars include inlined callees.',
                    fontsize=9)
        figure.savefig(output / f'{action}-functions.png', dpi=160, bbox_inches='tight')
        plt.close(figure)
    (output / 'function-estimates.json').write_text(json.dumps(data, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('previous', type=Path)
    parser.add_argument('capture', type=Path)
    parser.add_argument('baseline', type=Path)
    arguments = parser.parse_args()
    render(arguments.previous, arguments.capture, arguments.baseline)
