#!/usr/bin/env python3
"""Run the stock labs against independent file-order totals and prefix fixtures."""

import argparse
import csv
from decimal import Decimal
from pathlib import Path
import re
import subprocess
from time import perf_counter_ns


SAMPLE_CASES = (
    ('sample_trade', 900000001),
    ('first_trade', 899999997),
    ('other_stock', 899999999),
    ('last_trade', 900000012),
    ('missing', -1),
)
HEADER = 'trade_id stockcode date time volume_t price turnover_t\n'
MISSING = '未测量'


def records(path):
    with path.open(encoding='utf-8-sig') as source:
        if source.readline().split() != HEADER.split():
            raise ValueError(f'Invalid header: {path}')
        for line in source:
            if line.strip():
                i, stock, date, _, volume, price, amount = line.split()
                yield int(i), (stock, date), int(volume), int(price), int(amount)


def expected_results(data, ids):
    selected = {i: key for i, key, *_ in records(data) if i in ids}
    prefixes = {key: [] for key in selected.values()}
    matches = {}
    for i, key, volume, price, amount in records(data):
        if key not in prefixes:
            continue
        day = prefixes[key]
        if day:
            volume += day[-1][1]
            amount += day[-1][2]
        day.append((i, volume, amount))
        if i in selected:
            matches[i] = (key, day, len(day) - 1, price)
    return matches


def make_fixture(path, volumes, prices, clocks):
    with path.open('w') as target:
        target.write(HEADER)
        for i, (volume, price, clock) in enumerate(zip(volumes, prices, clocks), 1):
            target.write(f'{i} TEST 20191230 {clock} {volume} {price} {volume * price}\n')


def generate_fixtures(folder):
    folder.mkdir(parents=True, exist_ok=True)
    cases = []
    for name, n in [('tree_single', 1), ('tree_padded', 5), ('tree_eight', 8)]:
        data = folder / f'{name}.txt'
        make_fixture(data, range(9, 9 + n), [10000] * n, range(n))
        cases.append((name, data, n, 4 if n > 1 else 1))
    wide = folder / 'wide_exact.txt'
    make_fixture(wide, [1, 2_000_000_000, 2_000_000_000],
                 [1_999_999_999, 2_000_000_000, 2_000_000_000], [30, 20, 10])
    cases.append(('wide_exact_and_file_order', wide, 3, 2))
    overflow = folder / 'overflow.txt'
    make_fixture(overflow, [2_147_483_647] * 3, [2_147_483_647] * 3, range(3))
    cases.append(('reject_turnover_overflow', overflow, 3, 2))
    return cases


def timings(log):
    metrics = {}
    for line in log.splitlines():
        if line.startswith(('[PHASES_US]', '[TRANSFER_US]', '[CPU_SERIAL_US]')):
            metrics.update(re.findall(r'([a-z][a-z_0-9]*)=([0-9.eE+-]+)', line))
    return metrics


def run(binary, logs, label, data, trade_id, cores, warmup, repeat, match, level):
    raw_csv = logs / f'{label}.csv'
    raw_csv.unlink(missing_ok=True)
    prefix_csv = raw_csv.with_suffix('.csv.prefixes.csv')
    prefix_csv.unlink(missing_ok=True)
    command = [str(binary), '--data', str(data), '--trade-id', str(trade_id),
               '--cores', str(cores), '--warmup', str(warmup), '--repeat', str(repeat),
               '--csv', str(raw_csv), '--diagnostic']
    start = perf_counter_ns()
    completed = subprocess.run(command, capture_output=True, text=True, timeout=180)
    process_us = (perf_counter_ns() - start) / 1000
    path = logs / f'{label}.log'
    path.write_text(f'exit_code={completed.returncode}\n'
                    f'wall_us={process_us:.3f}\n'
                    f'{completed.stderr}{completed.stdout}', encoding='utf-8')
    if label.startswith('reject_turnover_overflow'):
        if completed.returncode != 1 or 'turnover exceeds 64-bit range' not in completed.stderr:
            raise RuntimeError(f'64-bit overflow rejection failed: {path}')
        return {'decision': '已拒绝超出范围的成交额'}
    if completed.returncode != 0:
        raise RuntimeError(f'Failed process: {path}')
    result = timings(completed.stderr)
    result['wall'] = f'{process_us:.3f}'
    if match is None:
        if completed.stdout.strip() != '查找失败' or raw_csv.exists():
            raise RuntimeError(f'Trade lookup failure mismatch: {path}')
        result['decision'] = '查找失败'
        return result

    _, day, position, price = match
    _, volume, amount = day[position]
    decision = '投资成功' if price * volume > amount else '投资失败'
    with raw_csv.open() as source:
        row, = csv.DictReader(source)
    vwap = Decimal(amount) / Decimal(volume * 10000)
    expected_n = position + 1 if level == 15 else len(day)
    if (row['status'] != 'PASS' or int(row['trade_id']) != trade_id or
            int(row['n']) != expected_n or int(row['volume_sum']) != volume or
            int(row['turnover_sum']) != amount or
            abs(Decimal(row['vwap']) - vwap) > Decimal('0.000000006') or
            row['decision'] != decision or completed.stdout.strip() != decision):
        raise RuntimeError(f'Incorrect transaction result: {path}')
    if level == 16:
        if int(row['target_position']) != position or int(row['padded_leaves']) != 1 << (len(day)-1).bit_length():
            raise RuntimeError(f'Incorrect target position or padding: {path}')
        if binary.name.endswith('_npu'):
            with prefix_csv.open() as source:
                actual = [(int(r['trade_id']), int(r['volume_prefix']), int(r['turnover_prefix']))
                          for r in csv.DictReader(source)]
            if actual != day:
                raise RuntimeError(f'Incorrect leaf prefixes: {path}')
    result.update(row)
    return result


def comparison(level, name, trade_id, cores, cpu, npu):
    npu = npu or {}
    serial = cpu.get('avg_us' if level == 15 else 'avg', MISSING)
    kernel_wall = npu.get('avg_us', MISSING)
    speedup = MISSING
    if serial != MISSING and kernel_wall != MISSING and float(kernel_wall) > 0:
        speedup = f'{float(serial) / float(kernel_wall):.8g}'
    return {
        'level': level, 'case': name, 'trade_id': trade_id, 'n': cpu.get('n', ''),
        'padded_leaves': cpu.get('padded_leaves', ''), 'requested_cores': cores,
        'npu_launch_or_max_cores': npu.get('cores', MISSING),
        'npu_nonempty_or_max_cores': npu.get('active_cores', npu.get('cores', MISSING)),
        'cpu_read_us': cpu.get('read', MISSING), 'npu_read_us': npu.get('read', MISSING),
        'cpu_filter_us': cpu.get('filter', MISSING), 'npu_filter_us': npu.get('filter', MISSING),
        'npu_h2d_us': npu.get('h2d', MISSING), 'npu_kernel_wall_avg_us': kernel_wall,
        'npu_d2h_avg_us': npu.get('d2h_avg', MISSING),
        'cpu_process_us': cpu.get('wall', MISSING), 'npu_process_us': npu.get('wall', MISSING),
        'cpu_serial_avg_us': serial, 'cpu_tree_avg_us': cpu.get('avg_us', MISSING) if level == 16 else '',
        'speedup_cpu_serial_over_npu': speedup, 'volume_sum': cpu.get('volume_sum', ''),
        'turnover_sum': cpu.get('turnover_sum', ''), 'vwap': cpu.get('vwap', ''),
        'decision': cpu['decision'], 'npu_decision': npu.get('decision', MISSING),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', required=True, type=Path)
    parser.add_argument('--seq-build', required=True, type=Path)
    parser.add_argument('--tree-build', required=True, type=Path)
    parser.add_argument('--report-dir', required=True, type=Path)
    parser.add_argument('--cpu-only', action='store_true')
    parser.add_argument('--warmup', type=int, default=2)
    parser.add_argument('--repeat', type=int, default=10)
    args = parser.parse_args()
    data = args.data.resolve(strict=True)
    output = args.report_dir.resolve()
    sample = expected_results(data, {i for _, i in SAMPLE_CASES})
    cases = [(name, data, i, 32) for name, i in SAMPLE_CASES]
    cases.extend(generate_fixtures(output / 'fixtures'))
    results = []
    for level, build in [(15, args.seq_build), (16, args.tree_build)]:
        logs = output / f'level{level}'
        logs.mkdir(parents=True, exist_ok=True)
        build = build.resolve(strict=True)
        for name, source, trade_id, cores in cases:
            match = (sample if source == data else expected_results(source, {trade_id})).get(trade_id)
            if match is None and name != 'missing':
                raise RuntimeError(f'Test transaction missing from {source}: {trade_id}')
            run_args = (source, trade_id, cores, args.warmup, args.repeat, match, level)
            cpu = run(build / 'stock_vwap_cpu', logs, name + '_cpu', *run_args)
            npu = None
            if not args.cpu_only:
                npu = run(build / 'stock_vwap_npu', logs, name + '_npu', *run_args)
            results.append(comparison(level, name, trade_id, cores, cpu, npu))
            print(f'Level {level} {name} {cpu["decision"]}', flush=True)
    with (output / 'benchmark.csv').open('w', newline='', encoding='utf-8') as target:
        fields = ['warmup', 'repeat', *results[0]]
        writer = csv.DictWriter(target, fieldnames=fields)
        writer.writeheader()
        writer.writerows({'warmup': args.warmup, 'repeat': args.repeat, **row} for row in results)


if __name__ == '__main__':
    main()
