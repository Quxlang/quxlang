"""Resolve first-pass Instruments samples against executable DWARF and save attribution."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET


def analyze(xml_path, executable, symbolizer, source_name, boundaries, labels):
    """Resolve inline frames and classify samples using the benchmark's phase source lines."""
    tree = ET.parse(xml_path)
    ids = {element.get('id'): element for element in tree.iter() if element.get('id')}

    def resolve(element):
        return ids[element.get('ref')] if element.get('ref') else element

    binary = next(element for element in tree.iter('binary') if element.get('name') == executable.name)
    base = int(binary.get('load-addr'), 16)
    rows = []
    addresses = set()
    for row in tree.findall('.//row'):
        frames = []
        for reference in resolve(row[-1]):
            frame = resolve(reference)
            binary_reference = frame.find('binary')
            target = binary_reference is not None and resolve(binary_reference).get('name') == executable.name
            address = ((int(frame.get('addr'), 16) - base) & ~3) + 0x100000000 if target else None
            if address is not None:
                addresses.add(address)
            frames.append({'address': address, 'name': frame.get('name', '[unknown]')})
        rows.append({'time': int(resolve(row[0]).text), 'frames': frames, 'weight': int(resolve(row[-2]).text)})
    result = subprocess.check_output([str(symbolizer), '--obj=' + str(executable), '--output-style=JSON',
                                      *[hex(address) for address in sorted(addresses)]], text=True)
    symbols = {int(item['Address'], 16): item['Symbol'] for item in json.loads(result)}
    groups = [Counter(), Counter()]
    for row in rows:
        phase = None
        for frame in row['frames']:
            for symbol in symbols.get(frame['address'], []):
                if symbol['FileName'].endswith(source_name):
                    line = symbol['Line']
                    if boundaries[0] <= line < boundaries[1]:
                        phase = 0
                    elif boundaries[1] < line < boundaries[2]:
                        phase = 1
        if row['frames'] and row['frames'][0]['address'] in labels:
            phase = 0
        row['phase'] = phase
        if row['frames']:
            leaf = row['frames'][0]
            resolved = symbols.get(leaf['address'], [])
            row['function'] = labels.get(leaf['address'], resolved[0]['FunctionName'] if resolved and resolved[0]['FunctionName'] else leaf['name'])
        else:
            row['function'] = '[missing backtrace]'
    windows = [(min(row['time'] for row in rows if row['phase'] == phase),
                max(row['time'] for row in rows if row['phase'] == phase)) for phase in range(2)]
    for row in rows:
        if row['phase'] is None:
            for phase, (start, end) in enumerate(windows):
                if start <= row['time'] <= end:
                    row['phase'] = phase
                    row['function'] = '[unresolved within phase]'
        if row['phase'] is not None:
            groups[row['phase']][row['function']] += row['weight']
    return {'samples': len(rows), 'missing_backtraces': sum(not row['frames'] for row in rows),
            'phase_samples': [sum(row['phase'] == phase for row in rows) for phase in range(2)],
            'outside_phase_samples': sum(row['phase'] is None for row in rows),
            'weights': groups, 'rows': rows, 'symbols': symbols}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    parser.add_argument('symbolizer', type=Path)
    parser.add_argument('--quxlang-write-word', type=lambda value: int(value, 0), required=True,
                        help='Disassembly-verified address of the benchmark payload store')
    args = parser.parse_args()
    output = {}
    for name, executable, source, boundaries, labels in (
        ('Quxlang', 'quxlang-profile', 'mixed_bulk.qxs', (109, 178, 310), {args.quxlang_write_word: 'benchmark_barrier::write_word()'}),
        ('mimalloc', 'mimalloc', 'mixed_bulk.hpp', (55, 125, 249), {}),
    ):
        output[name] = analyze(args.work / ('quxlang.xml' if name == 'Quxlang' else 'mimalloc.xml'),
                               args.work / executable, args.symbolizer, source, boundaries, labels)
        print(name, {key: value for key, value in output[name].items() if key not in ('weights', 'rows', 'symbols')})
        for phase in output[name]['weights']:
            print(phase.most_common(15))
    (args.work / 'attribution.json').write_text(json.dumps(output, indent=2) + '\n')
