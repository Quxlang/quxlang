"""Audit mixed bulk samples and render first-pass and repeated-pass comparisons."""

import argparse
import csv
import json
from pathlib import Path
import statistics

from run import ROOT, REPOSITORY, digest

LABELS = {'quxlang': 'Quxlang', 'mimalloc_default': 'mimalloc default',
          'mimalloc_documented_tls': 'mimalloc with repository TLS settings'}


def write_report(work):
    """Verify recorded provenance and publish phase timings with explicit normalization."""
    results = json.loads((work / 'results.json').read_text())
    builds = json.loads((work / 'builds.json').read_text())
    assert digest(work / 'builds.json') == results['manifest_sha256']
    assert digest(ROOT / 'run_mixed_bulk.py') == results['runner_sha256']
    assert digest(ROOT.parent / 'measurement.py') == results['measurement_sha256']
    assert digest(Path(builds['qxc'])) == builds['qxc_sha256']
    for name, binary in builds['executables'].items():
        assert digest(Path(binary)) == builds['binary_sha256'][name]
    for name, expected in builds['source_sha256'].items():
        assert digest(work / 'bundle' / name) == expected
        if name.endswith('.qxs'):
            current = ROOT / name if name.startswith('modules/main/') else REPOSITORY / 'quxlang/tests/testdata/testbundle' / name
            assert digest(current) == expected
    for name, expected in builds['driver_sha256'].items():
        assert digest(work / name) == digest(ROOT / name) == expected
    for name, expected in builds['mimalloc_source_sha256'].items():
        assert digest(Path(builds['mimalloc_source']) / name) == expected
    rows = []
    durations = []
    for case in results['results']:
        assert set(case['samples']) == set(LABELS)
        for name, samples in case['samples'].items():
            assert len(samples) == results['repetitions']
            for repetition, sample in enumerate(samples, 1):
                assert sample['seconds'] > 0
                assert sample['live_bytes'] == results['memory_bytes']
                assert sample['count'] == results['schedule']['count']
                assert sample['freed'] == case['work'] * sample['count']
                assert sample['class_counts'] == results['schedule']['class_counts']
                assert sample['fingerprint'] == results['schedule']['fingerprint']
                assert sample['checksum'] == (sample['count'] * (sample['count'] + 1) // 2 * case['work']) & ((1 << 64) - 1)
                assert abs(sample['allocation_ns'] - sample['allocation_seconds'] * 1e9 / sample['freed']) < 1e-12
                assert abs(sample['free_ns'] - sample['free_seconds'] * 1e9 / sample['freed']) < 1e-12
                durations.append(sample['seconds'])
                rows.append({'order': case['order'], 'implementation': name, 'repetition': repetition,
                             'passes': case['work'], **sample})
            for metric, value in case['summary'][name].items():
                assert statistics.median(item[metric] for item in samples) == value['median']
    with (work / 'results.csv').open('w') as output:
        fields = list(dict.fromkeys(key for row in rows for key in row))
        writer = csv.DictWriter(output, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    audit = {'passed': True, 'retained_samples': len(rows),
             'minimum_accumulated_phase_seconds': min(durations),
             'current_library_sources_verified': True, 'all_source_and_binary_hashes_verified': True}
    (work / 'audit.json').write_text(json.dumps(audit, indent=2) + '\n')
    budget = results['memory_bytes']
    count = results['schedule']['count']
    verification = json.loads((work / 'verification.json').read_text())
    lines = ['# Quxlang versus mimalloc: mixed-size bulk allocation', '',
        f'Each pass allocates exactly {budget:,} bytes in {count:,} allocations. '
        'The sizes 8, 16, 32, 64, and 128 B repeat in that fixed order throughout the pass with nearly equal '
        'allocation counts. Every allocation completes before freeing begins. The complete live set '
        'is then released in FIFO or LIFO order.', '',
        '| Size | Allocations per pass | Requested bytes |', '|---:|---:|---:|']
    for level, class_count in enumerate(results['schedule']['class_counts']):
        size = 8 << level
        lines.append(f'| {size} B | {class_count:,} | {size * class_count:,} |')
    lines.extend(['',
        'Pointer-array allocation and initialization occur before timing. The same sequence is '
        'reused for every pass and implementation. Quxlang uses U64 MULTI_ALLOC/MULTI_DEALLOC with literal counts at each call site; '
        'C++ uses std::allocator<uint64_t> with the same literal counts and mimalloc new/delete overrides. '
        'Allocation writes one 64-bit identity through an opaque assembly procedure. Freeing reads that '
        'word into a checksum and releases the allocation with its original count. Other payload bytes '
        'are uninitialized. Each class has a separate pointer array. Timings include pointer bookkeeping, payload access, and allocator calls.', '',
        'The timer is read three times per complete pass: before allocation, after all allocations, and '
        'after all frees. Individual allocations and frees have no timer reads. The live-byte budget '
        'covers requested object bytes; pointer storage, allocator metadata, and retained '
        'free memory are additional.', '',
        '## First complete pass', '',
        'Median seconds from the first pass of each fresh sample process. These include initial object '
        'allocation and page-fault costs after pointer-array setup. The default sample runs one complete pass. '
        'Total is the median of each sample’s allocation-plus-free time.', '',
        '| Free order | Implementation | Allocate | Free | Total |', '|---|---|---:|---:|---:|'])
    for case in results['results']:
        for name, label in LABELS.items():
            summary = case['summary'][name]
            values = [summary[key]['median'] for key in ('first_allocation_seconds', 'first_free_seconds', 'first_total_seconds')]
            lines.append(f"| {case['order']} | {label} | " + ' | '.join(f'{value:.4f} s' for value in values) + ' |')
    lines.extend(['', '## Average across complete passes', '',
        'Median nanoseconds per allocation, per free, and per allocation/free pair. These values are '
        'derived from whole-phase times. Every pass reaches the full live-byte budget. The averages '
        'include the first pass and subsequent reuse. Implementations use identical pass counts for each '
        'free order and interleaved repetitions.', '',
        '| Free order | Implementation | Allocate | Free | Pair | Passes/sample |', '|---|---|---:|---:|---:|---:|'])
    for case in results['results']:
        for name, label in LABELS.items():
            summary = case['summary'][name]
            values = [summary[key]['median'] for key in ('allocation_ns', 'free_ns', 'pair_ns')]
            lines.append(f"| {case['order']} | {label} | " + ' | '.join(f'{value:.3f} ns' for value in values) + f" | {case['work']} |")
    lines.extend(['', '## Relative to default mimalloc', '',
        'Ratios are mimalloc time divided by Quxlang time; values above one mean Quxlang is faster.', '',
        '| Free order | First allocation | First free | First total | Average allocation | Average free | Average pair |',
        '|---|---:|---:|---:|---:|---:|---:|'])
    for case in results['results']:
        summary = case['summary']
        metrics = ('first_allocation_seconds', 'first_free_seconds', 'first_total_seconds', 'allocation_ns', 'free_ns', 'pair_ns')
        ratios = [summary['mimalloc_default'][key]['median'] / summary['quxlang'][key]['median'] for key in metrics]
        lines.append(f"| {case['order']} | " + ' | '.join(f'{ratio:.2f}×' for ratio in ratios) + ' |')
    lines.extend(['', '## Repeatability', '',
        'Ranges are observed minimum–maximum values, not confidence intervals. CPU frequency and '
        'core placement are controlled by the operating system.', '',
        '| Free order | Implementation | First total seconds | Average pair ns |', '|---|---|---:|---:|'])
    for case in results['results']:
        for name, label in LABELS.items():
            cells = []
            for metric in ('first_total_seconds', 'pair_ns'):
                value = case['summary'][name][metric]
                cells.append(f"{value['median']:.3f} ({value['min']:.3f}–{value['max']:.3f})")
            lines.append(f"| {case['order']} | {label} | " + ' | '.join(cells) + ' |')
    lines.extend(['', '## Build and validation', '',
        f"Quxlang revision: `{builds['revision']}`. Current runtime and library sources were copied from "
        'the checkout and verified against it after timing. Quxlang uses Release mode and default '
        f"steppings. C++/mimalloc use Clang -O3, `{builds['cpp_target']}` CPU tuning, and "
        f"`{builds['cpp_lto']}` LTO. This compares language/compiler effects as well as allocator effects.", '',
        f"mimalloc revision: `{builds['mimalloc_revision']}`. The primary baseline uses its default TLS "
        'configuration. The additional baseline uses the repository’s documented-interface TLS flags. '
        'The configurations share the same driver, source revision, optimization flags, and workload.', '',
        'An independent Python implementation verified the fixed sequence counts, fingerprint, byte total, '
        f"and size-class counts. All {len(verification['cases'])} small-schedule checks passed. Every timing "
        'process also checked the exact live-byte budget, allocation count, schedule, and payload checksum. '
        f"The final audit verified {len(rows)} retained samples and source/executable hashes.", '',
        '[Samples](results.csv), [complete results](results.json), [build manifest](builds.json), '
        '[schedule reference](schedules.json), [validation](verification.json), [audit](audit.json).', ''])
    (work / 'REPORT.md').write_text('\n'.join(lines))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work_dir', type=Path)
    write_report(parser.parse_args().work_dir.resolve())
