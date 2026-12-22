"""Contract tests for the serial transcript, CSV and published chart."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

from tools.trace import HEADER, axis, export, extract_guest, parse_trace, render

ROOT = Path(__file__).resolve().parents[1]
RECORDING = ROOT / "docs" / "guest.txt"
LOG = RECORDING.read_text(encoding="utf-8")


class TraceTests(unittest.TestCase):
    def test_nanosecond_scale_and_run_identity(self):
        tiny = parse_trace([HEADER, "0,1,NORMAL,0,2,0,8,5", "0,2,NORMAL,0,2,9,14,4",
                            "0,3,NORMAL,0,2,17,23,4"])
        svg = ET.fromstring(render([tiny]))
        labels = [t.text for t in svg.findall(".//{*}text")]
        self.assertIn("25 ns", labels)
        self.assertIn("13 ns", labels)
        bars = svg.findall(".//{*}rect[@data-round]")
        self.assertTrue(all(float(b.get("width")) > 100 for b in bars))
        self.assertIn("elapsed 8 ns", bars[0].find("{*}title").text)
        # Short intervals must remain selectable next to much longer recordings.
        large = parse_trace([HEADER, "0,1,NORMAL,0,2,0,1000000000,1",
                             "0,2,NORMAL,0,2,1000000000,1000000001,1",
                             "0,3,NORMAL,0,2,1000000001,1000000002,1"])
        chart = ET.fromstring(render([tiny, large]))
        bars = chart.findall(".//{*}rect[@data-round]")
        self.assertTrue(all(float(bar.get("width")) > 0 for bar in bars))
        self.assertEqual([b.get("data-run") for b in bars], ["1"] * 3 + ["2"] * 3)
        self.assertEqual({b.get("data-cpu") for b in bars}, {"2"})

    def test_shared_axis_bounds(self):
        for peak in [1, 5, 6, 11, 50, 51, 500, 501, 10**6, 226414600, 2**64 - 1]:
            with self.subTest(peak=peak):
                self.assertGreaterEqual(axis(peak), peak)
                self.assertEqual(axis(peak) % 5, 0)
                self.assertLessEqual(axis(peak), max(5, peak * 3))

    def test_reproduce_chart(self):
        cases = extract_guest(LOG)
        self.assertEqual(list(cases), ["normal", "mixed"])
        svg = render([parse_trace(lines) for lines in cases.values()])
        self.assertEqual(svg, (ROOT / "docs/scheduler.svg").read_text(encoding="utf-8"))
        bars = ET.fromstring(svg).findall(".//{*}rect[@data-round]")
        self.assertEqual(len(bars), 18)
        self.assertTrue(all(float(bar.get("width")) > 0 for bar in bars))

    def test_missing_or_conflicting_evidence(self):
        for marker in ["OSLAB PASS", "PASS syscall suite", "PASS module lifecycle",
                       "kfetch: PASS", "END normal", "BEGIN mixed"]:
            with self.subTest(marker=marker), self.assertRaises(ValueError):
                extract_guest(LOG.replace(marker, ""))
        for extra in ["OSLAB FAIL", "OSLAB PASS", "Kernel panic"]:
            with self.assertRaises(ValueError):
                extract_guest(LOG + "\n" + extra)

    def test_policy_and_timing_checks(self):
        first = extract_guest(LOG)["normal"][1]
        fields = first.split(",")
        fields[6] = str(int(fields[5]) + 1)
        for altered in [LOG.replace("FIFO,20,", "FIFO,21,"),
                        LOG.replace("NORMAL,0,", "NORMAL,9,", 1),
                        LOG.replace("NORMAL,0,0,", "NORMAL,0,1,", 1),
                        LOG.replace(first, ",".join(fields))]:
            with self.assertRaises(ValueError):
                extract_guest(altered)

    def test_bad_rows(self):
        valid = [HEADER, "0,1,NORMAL,0,2,0,8,5", "0,2,NORMAL,0,2,9,14,4",
                 "0,3,NORMAL,0,2,17,23,4"]
        self.assertEqual(len(parse_trace(valid)), 1)
        for second in ["", valid[1], "0,2,NORMAL,0,2,7,14,4", "0,2,FIFO,10,2,9,14,4",
                       "0,2,NORMAL,0,2,9,8,4", "0,2,<svg>,0,2,9,14,4"]:
            with self.subTest(row=second), self.assertRaises(ValueError):
                parse_trace([*valid[:2], second, valid[-1]])
        for rows in [[], valid[:1], valid[:-1], valid + [valid[2]]]:
            with self.assertRaises(ValueError):
                parse_trace(rows)

    def test_export_preserves_inputs_and_rejects_aliased_destinations(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            source = folder / "recording.csv"
            sample = "\n".join(extract_guest(LOG)["normal"])
            source.write_bytes(sample.encode())
            out = folder / "trace.svg"
            for dest, html in [(source, None), (out, source), (out, out),
                               (out, out / "index.html"), (out, folder / "x" / ".." / out.name)]:
                with self.subTest(dest=dest, html=html), self.assertRaises(ValueError):
                    export([source], None, dest, html)
            self.assertEqual(source.read_bytes(), sample.encode())
            self.assertFalse(out.exists())

    def test_guest_csv_collision_and_late_staging_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            out = folder / "trace.svg"
            out.write_bytes(b"prior report")
            blocked = folder / "file"
            blocked.write_bytes(b"occupied")
            with self.assertRaises(ValueError):
                export([], RECORDING, out, folder / "mixed.csv")
            with self.assertRaises(OSError):
                export([], RECORDING, out, blocked / "report.html")
            self.assertEqual(out.read_bytes(), b"prior report")
            self.assertEqual(set(folder.iterdir()), {out, blocked})

    def test_export(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp) / "new" / "report"
            out = folder / "trace.html"
            subprocess.run([sys.executable, str(ROOT / "tools/trace.py"), "--guest-log",
                            str(RECORDING), "-o", str(folder / "trace.svg"), "--html", str(out)],
                           check=True, capture_output=True)
            for name in ["normal", "mixed"]:
                rows = (folder / f"{name}.csv").read_text().splitlines()
                self.assertEqual(len(parse_trace(rows)), 3)
            html = out.read_text(encoding="utf-8")
            self.assertIn("QEMU · RV64", html)
            self.assertNotIn("<!-- TRACE -->", html)
            self.assertNotIn("<script src=", html)


if __name__ == "__main__":
    unittest.main()
