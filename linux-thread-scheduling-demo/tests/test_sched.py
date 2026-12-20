"""Check the native program without real-time privileges or timing assumptions."""

from collections import Counter
import csv
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]
DEMO = ROOT / "sched_demo"
DENIED = ROOT / "tests" / "fail_second"
NORMAL = ["-n", "2", "-t", "0.002", "-s", "NORMAL,NORMAL", "-p", "-1,-1"]


class SchedulerTests(unittest.TestCase):
    def invoke(self, *args, binary=DEMO, expected=0, **kwargs):
        proc = subprocess.run([binary, *args], text=True, capture_output=True,
                              timeout=5, **kwargs)
        self.assertEqual(proc.returncode, expected, proc.stderr)
        return proc

    def test_original_output(self):
        proc = self.invoke(*NORMAL)
        # Linux may interleave the rounds differently on every run.
        self.assertEqual(Counter(proc.stdout.splitlines()),
                         Counter({"Thread 0 is running": 3, "Thread 1 is running": 3}))

    def test_reject_invalid_input(self):
        for field, values in [
            ("-n", ["0", "-1", "3", "2x", "99999999999999999999"]),
            ("-t", ["", "0", "-1", "1e-15", "inf", "nan", "1e300", "1ms", " 2"]),
            ("-s", ["NORMAL", "NORMAL,,NORMAL", "NORMAL,NORMAL,", "OTHER,NORMAL"]),
            ("-p", ["-1", "-1,-1,", "-1,0", "-1,,-1", "-1,-1x", "-1,9999999999999"]),
        ]:
            for value in values:
                with self.subTest(option=field, value=value):
                    args = NORMAL.copy()
                    args[args.index(field) + 1] = value
                    self.invoke(*args, expected=1)
        self.invoke(*NORMAL, "extra", expected=1)
        self.invoke(*NORMAL, "-t", "1", expected=1)
        self.invoke("-n", "1", "-t", "1", "-s", "FIFO", "-p", "0", expected=1)

    def test_partial_startup_failure(self):
        # The first worker must escape the gate even if it arrives after
        # cancellation. The second call is denied by a test-only linker shim.
        with TemporaryDirectory() as tmp:
            target = Path(tmp) / "unexpected.csv"
            for _ in range(5):
                proc = self.invoke("-n", "2", "-t", "10", "-s", "NORMAL,FIFO",
                                   "-p", "-1,1", "--trace", target,
                                   binary=DENIED, expected=1)
                self.assertIn("Cannot start thread 1", proc.stderr)
                self.assertIn("FIFO", proc.stderr)
                self.assertEqual(proc.stdout, "")
                self.assertFalse(target.exists())

    def test_trace(self):
        proc = self.invoke(*NORMAL, "--trace", "-")
        rows = list(csv.DictReader(proc.stdout.splitlines()))
        self.assertEqual(len(rows), 6)
        self.assertEqual(list(rows[0]), ["thread", "round", "policy", "priority",
                                         "cpu", "start_ns", "end_ns", "cpu_ns"])
        starts = [int(row["start_ns"]) for row in rows]
        self.assertEqual(starts, sorted(starts))
        for thread in ["0", "1"]:
            own = [row for row in rows if row["thread"] == thread]
            self.assertEqual([row["round"] for row in own], ["1", "2", "3"])
            previous = 0
            for row in own:
                self.assertEqual(row["policy"], "NORMAL")
                self.assertEqual(row["priority"], "0")
                self.assertEqual(int(row["cpu"]), min(os.sched_getaffinity(0)))
                self.assertGreaterEqual(int(row["start_ns"]), previous)
                previous = int(row["end_ns"])
                self.assertGreaterEqual(previous - int(row["start_ns"]), 2_000_000)
                self.assertGreaterEqual(int(row["cpu_ns"]), 0)

    def test_file_and_restricted_cpu(self):
        # Only the test child adopts a narrower mask. This works with a
        # one-CPU container and covers a nonzero CPU on most larger hosts.
        target_cpu = max(os.sched_getaffinity(0))
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "run.csv"
            proc = self.invoke(*NORMAL, "--trace", path,
                               preexec_fn=lambda: os.sched_setaffinity(0, {target_cpu}))
            self.assertEqual(proc.stdout, "")
            with path.open(newline="") as f:
                self.assertEqual([int(row["cpu"]) for row in csv.DictReader(f)],
                                 [target_cpu] * 6)
            self.invoke(*NORMAL, "--trace", tmp, expected=1)

    @unittest.skipUnless(Path("/dev/full").exists(), "requires Linux /dev/full")
    def test_buffered_write_failure(self):
        self.invoke(*NORMAL, "--trace", "/dev/full", expected=1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
