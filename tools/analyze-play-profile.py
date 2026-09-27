#!/usr/bin/env python3
"""Summarize a cumulative play-profile JSONL capture, including interrupted sessions."""
import argparse
import collections
import json
import math
import statistics
from pathlib import Path


def read_capture(path):
    header = None
    checkpoints = []
    damaged = 0
    with path.open('r', encoding='utf-8-sig') as stream:
        for number, line in enumerate(stream, 1):
            try:
                record = json.loads(line)
            except json.JSONDecodeError:
                damaged += 1
                continue
            if record.get('type') == 'session':
                if record.get('schema') != 1:
                    raise ValueError('Unsupported profile schema')
                header = record
            elif record.get('type') == 'checkpoint':
                checkpoints.append(record)
    if header is None:
        raise ValueError('No valid session header')
    return header, checkpoints, damaged


def percentile(hist, fraction):
    target = math.ceil(sum(hist) * fraction)
    total = 0
    for bucket, count in enumerate(hist):
        total += count
        if total >= target:
            return (2 ** bucket) / 1000 if bucket < 31 else float('inf')
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--top', type=int, default=20)
    args = parser.parse_args()
    try:
        header, checkpoints, damaged = read_capture(args.capture)
    except (OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')
    print(f"Session: {header['label']} | {args.capture}")
    print(f"Build: {header.get('build')} | compatibility: {header.get('compatibility')}")
    print(f"Actor phase probes: {'enabled in this build' if header.get('actor_details') else 'not enabled'}")
    if not checkpoints:
        print('No completed checkpoint. Capture may have ended before its first save.')
        return
    last = checkpoints[-1]
    elapsed = last['elapsed_s']
    print(f"Duration captured: {elapsed:.2f}s | final save: {last['final']} | discarded malformed lines: {damaged}")
    print(f"Process CPU: {last['process_cpu_s']:.2f}s (all threads; wall scope times below overlap)")
    print(f"Dropped samples at capacity: {last['dropped_samples']}")
    print('Observed map/role/settings:')
    previous = None
    for point in checkpoints:
        metadata = point['metadata']
        if metadata != previous:
            print(f"  at {point['elapsed_s']:.1f}s: {metadata['role']} {metadata['map']} "
                  f"{metadata['width']}x{metadata['height']} {metadata['settings']}")
            previous = metadata
    print('WADs:', ', '.join(last['metadata']['wads']))
    print('\nSubsystems (inclusive wall time; sampled totals are estimates; do not sum rows):')
    print(f"{'thread':>6} {'metric':<20} {'samples':>10} {'total/est ms':>14} {'mean ms':>10} {'p95 <=ms':>10} {'max ms':>10}")
    rows = last['rows']
    for row in sorted((r for r in rows if r['metric'] != 'thinker_class'),
                      key=lambda r: (r['thread'], -r['total_ns'] * r['sample_rate'])):
        count = row['samples']
        name = row['metric'] + (':' + row['label'] if row['label'] else '')
        print(f"{row['thread']:6} {name:<28} {count:10} "
              f"{row['total_ns'] * row['sample_rate'] / 1e6:14.2f} "
              f"{row['total_ns'] / max(1, count) / 1e6:10.4f} "
              f"{percentile(row['histogram'], .95):10.3f} {row['max_ns']/1e6:10.3f}")
    classes = collections.defaultdict(lambda: [0, 0])
    for row in rows:
        if row['metric'] == 'thinker_class':
            classes[row['label']][0] += row['total_ns'] * row['sample_rate']
            classes[row['label']][1] += row['samples']
    print('\nThinker classes (random 1/128 samples; low sample counts are uncertain):')
    for label, (ns, count) in sorted(classes.items(), key=lambda pair: -pair[1][0])[:max(1, args.top)]:
        print(f'{label:<48} estimated {ns/1e6:12.2f} ms | {count:8} samples')
    events = {event['id']: event for point in checkpoints for event in point.get('slow_events', [])}
    if events:
        print('\nSlow scopes (inclusive; nested events can describe the same stall):')
        for event in sorted(events.values(), key=lambda e: -e['ns'])[:max(1, args.top)]:
            print(f"  at {event['elapsed_ns']/1e9:.3f}s: {event['metric']} "
                  f"{event['label']} {event['ns']/1e6:.3f}ms")
        print(f"Retained {len(events)} of {last.get('slow_event_count', 0)} slow events across checkpoints.")
    print('\nMain-loop/display/present times may include sleep, vsync, and driver waits.')
    print('Render work on thread 0 is owner participation; other thread IDs are workers.')
    print('These scoped measurements do not include CPU stacks or GPU execution times.')
    print('Checkpoint serialization/write runs on a worker.' if header.get('async_writer') else
          'Checkpoint serialization/write runs on the main thread.')
    print('previous_write_ms records the prior save cost; owner snapshot copying remains outside main_loop.')
    for field, label in [('snapshot_prepare_ms', 'Owner snapshot preparation'),
                         ('previous_write_ms', 'Previous serialization/write')]:
        values = [point[field] for point in checkpoints if point.get(field, 0) > 0]
        if values:
            print(f'{label}: median {statistics.median(values):.3f}ms, maximum {max(values):.3f}ms')
    print('A profile identifies candidates; only an A/B benchmark can establish an optimization benefit.')


if __name__ == '__main__':
    main()
