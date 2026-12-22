#!/usr/bin/env python3
"""Verify scheduler observations and render them without third-party packages."""
import argparse
import csv
from contextlib import ExitStack
from dataclasses import dataclass
from itertools import combinations
from pathlib import Path
from tempfile import TemporaryDirectory

HEADER = "thread,round,policy,priority,cpu,start_ns,end_ns,cpu_ns"
CASES = {"normal": [0, 0, 0], "mixed": [0, 10, 20]}
NS_PER_MS = 1_000_000


def time_unit(ns):
    for factor, unit in ((10**9, "s"), (NS_PER_MS, "ms"), (1000, "µs")):
        if ns >= factor:
            return factor, unit
    return 1, "ns"


def duration(ns):
    factor, unit = time_unit(ns)
    return f"{ns / factor:.2f} {unit}" if factor > 1 else f"{ns} ns"


def axis(peak):
    """Five equal ticks, with an integer spacing of 1, 2 or 5 times a power of ten."""
    base = 1
    while 50 * base < peak:
        base *= 10
    spacing = next(k * base for k in (1, 2, 5, 10) if 5 * k * base >= peak)
    return spacing * 5


@dataclass(frozen=True)
class Sample:
    thread: int
    iteration: int
    policy: str
    priority: int
    cpu: int
    start: int
    end: int
    used: int

    def description(self, run):
        return (f"Run {run} · CPU {self.cpu} · T{self.thread} · {self.policy} · "
                f"round {self.iteration} / start {self.start} ns / "
                f"elapsed {self.end - self.start} ns / CPU time {self.used} ns")


def parse_trace(lines):
    """Validate per-thread invariants without assuming a global execution order."""
    rows = csv.reader(lines, strict=True)
    if next(rows, None) != HEADER.split(","):
        raise ValueError("Unexpected scheduler CSV header")
    threads = {}
    cpus = set()
    for number, row in enumerate(rows, 2):
        if len(row) != 8 or not all(v.isascii() and v.isdecimal() for v in row[:2] + row[3:]):
            raise ValueError(f"Malformed row {number}")
        item = Sample(int(row[0]), int(row[1]), row[2], *map(int, row[3:]))
        if not ((item.policy == "NORMAL" and item.priority == 0) or
                (item.policy == "FIFO" and 1 <= item.priority <= 99)):
            raise ValueError(f"Bad scheduling policy or priority on row {number}")
        if not (item.start < item.end < 2**64 and item.used < 2**64):
            raise ValueError(f"Invalid timing on row {number}")
        cpus.add(item.cpu)
        thread = threads.setdefault(item.thread, [])
        if item.iteration != len(thread) + 1:
            raise ValueError(f"Unexpected round on row {number}")
        if thread and (thread[-1].end > item.start or thread[0].priority != item.priority):
            raise ValueError(f"Inconsistent thread history on row {number}")
        thread.append(item)

    if len(cpus) != 1 or set(threads) != set(range(len(threads))):
        raise ValueError("Expected consecutive workers on one CPU")
    if any(len(samples) != 3 for samples in threads.values()):
        raise ValueError("Expected three rounds per worker")
    return [threads[i] for i in range(len(threads))]


def extract_guest(log):
    """An exit status alone cannot distinguish a clean boot from a guest panic."""
    lines = log.splitlines()
    last = -1
    for mark in ("OSLAB 6.1.0-oslab riscv64", "PASS syscall suite", "kfetch: PASS",
                 "PASS module lifecycle", "BEGIN normal", "END normal", "BEGIN mixed",
                 "END mixed", "OSLAB PASS"):
        if lines.count(mark) != 1:
            raise ValueError(f"Expected one guest marker {mark!r}")
        if lines.index(mark) <= last:
            raise ValueError(f"Out-of-order guest marker {mark!r}")
        last = lines.index(mark)
    if "OSLAB FAIL" in log or "Kernel panic" in log:
        raise ValueError("Guest reported failure")
    traces = {}
    for name, priorities in CASES.items():
        begin, end = f"BEGIN {name}", f"END {name}"
        block = lines[lines.index(begin)+1:lines.index(end)]
        workers = parse_trace(block)
        if [worker[0].priority for worker in workers] != priorities:
            raise ValueError(f"Unexpected priorities in {name} trace")
        if any(r.end - r.start < 25 * NS_PER_MS for group in workers for r in group):
            raise ValueError("A 25 ms guest round ended early")
        traces[name] = block
    return traces


def render(traces):
    """Bar extents are monotonic elapsed intervals. CPU totals are separate."""
    left, width, row_height = 246, 747, 44
    height = 134 + sum(72 + row_height*len(t) for t in traces)
    peak = max(worker[-1].end for trace in traces for worker in trace)
    span = axis(peak)
    factor, unit = time_unit(span)
    scale = width / span
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1200 {height}" '
        f'width="1200" height="{height}" role="img" aria-labelledby="title desc">',
        '<title id="title">Single-CPU scheduling measurements</title>',
        '<desc id="desc">Each block marks an elapsed wait interval. '
        'The right column reports the sum of the three thread CPU times.</desc>',
        f'<rect width="1200" height="{height}" fill="#0e1c2e" rx="18"/>',
        '<g font-family="Segoe UI,DejaVu Sans,sans-serif" fill="#f4f8ff" font-size="19">',
        '<text x="38" y="50" font-weight="700" font-size="28">Single-CPU scheduling</text>',
        '<text class="detail" x="1160" y="48" text-anchor="end" fill="#afc2d8">Elapsed intervals · 3 rounds per worker</text>',
        '<path d="M38 75H1162" stroke="#324860"/>',
    ]
    y = 75
    for run, trace in enumerate(traces, 1):
        kinds = {worker[0].policy for worker in trace}
        title = "NORMAL + FIFO" if len(kinds) > 1 else next(iter(kinds))
        parts.append(f'<text class="run" x="38" y="{y+42}" font-size="17" font-weight="700">{run:02} / {title}</text>')
        parts.append(f'<text class="detail" x="1160" y="{y+42}" text-anchor="end" fill="#afc2d8">CPU time</text>')
        y += 67
        for step in range(6):
            x = left + width * step / 5
            parts.append(f'<path class="grid" d="M{x:g} {y-12}v{len(trace)*row_height}" stroke="#30445b"/>')
            tick = "limit" if step == 5 else "detail"
            parts.append(f'<text class="{tick}" x="{x:g}" y="{y-26}" font-size="17" fill="#afc2d8" '
                         f'text-anchor="middle">{span * step / (5 * factor):g} {unit}</text>')
        for worker in trace:
            first = worker[0]
            color = "#57dbbf" if first.policy == "NORMAL" else "#ffbd70"
            label = "NORMAL" if not first.priority else f"FIFO · {first.priority}"
            parts.append(f'<text x="38" y="{y+7}" font-weight="700">T{first.thread}</text>')
            parts.append(f'<text class="detail" x="102" y="{y+7}" fill="{color}">{label}</text>')
            for r in worker:
                x = left + r.start * scale
                w = (r.end - r.start) * scale
                # A hairline keeps sub-pixel intervals visible on a shared time axis.
                stroke = color if w < 3 else "#0e1c2e"
                parts.append(f'<rect x="{x:.3f}" y="{y-12}" width="{w:.9g}" height="24" '
                             f'rx="4" fill="{color}" stroke="{stroke}" stroke-width="1.8" '
                             f'data-run="{run}" data-cpu="{r.cpu}" '
                             f'data-round="{r.iteration}" data-worker="{r.thread}" data-policy="{r.policy}" '
                             f'data-priority="{r.priority}" data-start="{r.start}" data-end="{r.end}" '
                             f'data-used="{r.used}"><title>{r.description(run)}</title></rect>')
            used = duration(sum(r.used for r in worker))
            parts.append(f'<text class="detail" x="1160" y="{y+7}" text-anchor="end">{used}</text>')
            y += row_height
        y += 5
    parts.append(f'<text class="detail" x="38" y="{height-24}" fill="#afc2d8" font-size="17">'
                 'Intervals include time waiting to be scheduled. Overlap does not imply parallel execution.</text>')
    parts.append('</g></svg>')
    return "\n".join(parts) + "\n"


def export(files, guest_log, output, html):
    """Validate all inputs and stage a complete report before replacing any file."""
    sources = [guest_log] if guest_log else files
    outputs = [output] + ([html] if html else [])
    if guest_log:
        outputs.extend(output.with_name(name + ".csv") for name in CASES)

    # Resolve aliases even when a target does not exist yet. For existing paths
    # also compare file identities, since distinct names may be hard links.
    def aliases(a, b):
        return a.resolve() == b.resolve() or (a.exists() and b.exists() and a.samefile(b))

    if any(aliases(a, b) for a, b in combinations(outputs, 2)):
        raise ValueError("Each report file needs a distinct output path")
    resolved = {p.resolve() for p in outputs}
    for dest in outputs:
        if any(aliases(src, dest) for src in sources):
            raise ValueError(f"Output would replace an input recording: {dest}")
        if dest.is_symlink() or (dest.exists() and not dest.is_file()):
            raise ValueError(f"Expected a regular output file: {dest}")
        if resolved.intersection(dest.resolve().parents):
            raise ValueError(f"Another output would block the directory for {dest}")

    payloads = {}
    if guest_log:
        blocks = extract_guest(guest_log.read_text(encoding="utf-8"))
        for name, block in blocks.items():
            payloads[output.with_name(name + ".csv")] = "\n".join(block) + "\n"
        traces = [parse_trace(rows) for rows in blocks.values()]
    else:
        traces = [parse_trace(p.read_text(encoding="utf-8").splitlines()) for p in files]
    svg = render(traces)
    payloads[output] = svg
    if html:
        template = Path(__file__).with_name("report.html").read_text(encoding="utf-8")
        source = "QEMU · RV64 · Linux 6.1.0-oslab" if guest_log else "Linux · CSV recording"
        payloads[html] = template.replace("<!-- TRACE -->", svg).replace("<!-- SOURCE -->", source)

    # Stage next to each destination so each rename stays on one filesystem.
    with ExitStack() as stack:
        pending = []
        for dest, text in payloads.items():
            dest.parent.mkdir(parents=True, exist_ok=True)
            folder = stack.enter_context(TemporaryDirectory(dir=dest.parent))
            temp = Path(folder) / "report"
            temp.write_bytes(text.encode("utf-8"))
            pending.append((temp, dest))
        for temp, dest in pending:
            temp.replace(dest)
    return sum(map(len, traces)) * 3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="*", type=Path, help="One or more sched_demo CSV files")
    parser.add_argument("--guest-log", type=Path, help="Validate the VM log and extract both CSVs")
    parser.add_argument("-o", "--output", required=True, type=Path)
    parser.add_argument("--html", type=Path, help="Also save an interactive, self-contained report")
    args = parser.parse_args()
    if bool(args.files) == bool(args.guest_log):
        parser.error("Choose either CSV input or --guest-log")
    try:
        count = export(args.files, args.guest_log, args.output, args.html)
    except (OSError, ValueError, csv.Error) as error:
        parser.error(str(error))
    print(f"Verified {count} intervals and wrote {args.output}")


if __name__ == "__main__":
    main()
