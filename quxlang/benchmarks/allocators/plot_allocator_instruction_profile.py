"""Plot instruction-group sampling estimates separately for allocation and freeing."""
import json
from pathlib import Path
from collections import Counter
import xml.etree.ElementTree as E
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import argparse


def render(previous, current, baseline):
    """Normalize identified phase samples to the earlier unprofiled phase means."""
    groups = {n: [Counter(), Counter()] for n in ('Quxlang', 'mimalloc')}
    mapping = json.loads((previous / 'sample-mapping.json').read_text())
    for row in mapping['rows']:
        a = int(row['address'], 16) - 0x100000000
        names = ' '.join(row['name']); phase = None
        if 0x14a398 <= a < 0x14a41c or a == 0x13fafc:
            phase = 0
            label = 'Benchmark: iteration, pointer storage, payload write'
            if 0x14a3b0 <= a < 0x14a3cc: label = 'Allocator: size-class lookup'
            elif 0x14a3cc <= a <= 0x14a3e8: label = 'Allocator: cursor / cached-pointer pop'
        elif 0x14a43c <= a < 0x14a4bc:
            phase = 1; label = 'Benchmark: pointer access, checksum, iteration'
            if 0x14a44c <= a <= 0x14a460: label = 'Allocator: size-class lookup'
            elif 0x14a468 <= a <= 0x14a47c: label = 'Allocator: cursor load / capacity check'
            elif 0x14a480 <= a <= 0x14a490: label = 'Allocator: plate insertion / cursor update'
            elif a >= 0x14a4a8: label = 'Allocator: slow-path dispatch'
        elif 'layer2_acquire_full_cache' in names:
            phase = 0; label = 'Allocator: plate refill / region allocation'
        elif 'layer3_region_return_plate' in names:
            phase = 1; label = 'Allocator: region scan / drain / bitmap work'
            starts = [f[0] for f in mapping['functions'] if f[2] in row['name']]
            if starts and a + 0x100000780 - min(starts) < 0x90:
                label = 'Allocator: preliminary region scan'
        elif 'layer1_allocate' in names:
            phase = 0; label = 'Allocator: other allocation slow path'
        elif 'layer1_deallocate' in names or 'layer3_region_retire' in names:
            phase = 1; label = 'Allocator: other free slow path'
        if phase is not None: groups['Quxlang'][phase][label] += row['samples']
    tree = E.parse(current / 'mimalloc-samples.xml')
    ids = {e.get('id'): e for e in tree.iter() if e.get('id')}
    def resolve(e): return ids[e.get('ref')] if e.get('ref') else e
    base = next(int(e.get('load-addr'), 16) for e in tree.iter('binary') if e.get('name') == 'mimalloc')
    for row in tree.findall('.//row'):
        if int(resolve(row[0]).text) < 3000000000: continue
        stack = resolve(row[-1])
        if not len(stack): continue
        frames = [resolve(f) for f in stack]
        addresses = [(int(f.get('addr'), 16) - base) & ~3 for f in frames]
        phase = 0 if any(0x1340 <= a < 0x13d8 for a in addresses) else 1 if any(0x13e8 <= a < 0x14c0 for a in addresses) else None
        if phase is None: continue
        a = addresses[0]; name = frames[0].get('name', '')
        label = 'Allocator / OS: other slow-path work'
        if phase == 0 and 0x1340 <= a < 0x13d8:
            label = 'Benchmark: size read, pointer storage, iteration'
            if 0x134c <= a < 0x138c: label = 'Allocator: heap / free-list pop / used count'
            elif a >= 0x13a8: label = 'Allocator: slow-path dispatch'
        elif phase == 1 and 0x13e8 <= a < 0x14c0:
            label = 'Benchmark: pointer access, checksum, iteration'
            if 0x13f4 <= a < 0x1410: label = 'Allocator: pointer-to-page lookup'
            elif 0x1410 <= a < 0x1428: label = 'Allocator: page ownership check'
            elif 0x1428 <= a < 0x1448: label = 'Allocator: free-list push / used count'
            elif a >= 0x145c: label = 'Allocator: slow-path dispatch'
        elif name == 'ALLOCATION_WRITE_WORD': label = 'Benchmark: payload write'
        elif name == 'madvise': label = 'OS: madvise from allocator'
        elif name == 'mi_block_set_nextx': label = 'Allocator: build free-list links'
        elif name == 'mach_absolute_time': label = 'OS: clock read from allocator'
        groups['mimalloc'][phase][label] += 1
    summary = json.loads((baseline / 'results.json').read_text())['results'][0]['summary']
    output = current / 'charts'; output.mkdir(exist_ok=True)
    result = {}
    for phase, word in enumerate(('allocation', 'deallocation')):
        fig, axes = plt.subplots(2, 1, figsize=(12, 9))
        result[word] = {}
        for ax, name, key in zip(axes, ('Quxlang', 'mimalloc'), ('quxlang', 'mimalloc_default')):
            total_ns = summary[key]['allocation_ns' if phase == 0 else 'free_ns']['median']
            total = sum(groups[name][phase].values())
            values = sorted(((label, count / total * total_ns) for label, count in groups[name][phase].items()), key=lambda x:-x[1])
            result[word][name] = dict(values)
            ax.barh(range(len(values)), [v for l,v in values], color=['#8662a0' if l.startswith('Benchmark') else '#3178ad' for l,v in values])
            ax.set_yticks(range(len(values)), [l for l,v in values]); ax.invert_yaxis(); ax.set_xlim(0, 2.6)
            for i,(label,value) in enumerate(values): ax.text(value+0.025,i,f'{value:.3f} ns',va='center')
            ax.set_title(f'{name} — {total} identified phase samples',loc='left',fontweight='bold')
            ax.set_xlabel(f'Estimated average ns per {word}')
        fig.suptitle(f'{word.capitalize()} — finer instruction groups · FIFO',x=0.02,ha='left',fontweight='bold')
        fig.tight_layout(rect=(0,0.09,1,0.96),h_pad=2)
        fig.text(0.02,0.02,'Conditional sample shares scaled to earlier unprofiled phase means; unassigned samples excluded.\nGroups identify sampled instructions, not the instructions causing stalls. Quxlang: prior raw PCs; mimalloc: new debug trace.',fontsize=9)
        fig.savefig(output/f'{word}-instructions.png',dpi=160,bbox_inches='tight');plt.close(fig)
    (output/'instruction-estimates.json').write_text(json.dumps(result,indent=2)+'\n')

if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('previous',type=Path);p.add_argument('current',type=Path);p.add_argument('baseline',type=Path)
    a=p.parse_args();render(a.previous,a.current,a.baseline)
