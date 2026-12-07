"""Offline VW readout regression, including the archived accelerated firmware example."""
from pathlib import Path
import unittest

from pr60_serial_report import analyze


FIXTURE = (Path(__file__).resolve().parents[1] / "artifacts" /
           "PR60-vwtest-release-20261202-215746/HOST_READOUT_EXAMPLE.txt")
EXAMPLE = [s for s in FIXTURE.read_text(encoding="utf-8-sig").splitlines() if s.startswith("APP: ")]


def wire(lines):
    data = ("\r\n".join(lines) + "\r\n").encode("ascii")
    records = [dict(event="session", action="status"), dict(event="open"), dict(event="tx", hex="3F")]
    records += [dict(event="rx", time=str(i), hex=data[i:i + 71].hex()) for i in range(0, len(data), 71)]
    return records + [dict(event="end", reason="deadline")]


def normal_lines():
    lines = EXAMPLE[:2]
    for direction, start, tick, ccr, raw, current in (
        ("+1", 100, 5, "500/509/491", "2048/1950/2146", "0/-784/784"),
        ("-1", 500, 25, "500/491/509", "2048/2146/1950", "0/784/-784"),
    ):
        lines.append(f"APP: VW_SEG trial=7 dir={direction} beats={start}..{start+320} "
                     f"onBeats=320 durMs=16 moeMs={tick}..{tick+16} maxBeats=400 maxMs=20 "
                     "basis=20000Hz end=MAX n=4")
        for offset in (80, 160, 240, 319):
            beat = start + offset
            lines.append(f"APP: VW_SAMP trial=7 dir={direction} beat={beat} id={beat} arr=1000 "
                         f"ccr={ccr} raw={raw} off_mCnt=2048000/2048000/2048000 I_mA={current} "
                         "scale_uA=8000 cal=1 upd=1 jeoc=0x07")
    return lines


def trial(lines):
    return analyze(wire(lines))["vw_readouts"][0]


class ReadoutTests(unittest.TestCase):
    def test_archive_is_short_and_preserved(self):
        report = analyze(wire(EXAMPLE))
        self.assertEqual(report["outcome"], "matched_reply")
        self.assertEqual([s["text"] for s in report["lines"]], EXAMPLE)
        self.assertEqual(report["vw_readouts"][0]["observation"], "undetermined")

    def test_healthy_pair_observes_signs_without_claiming_physical_validation(self):
        result = trial(normal_lines())
        self.assertEqual(result["issues"], [])
        self.assertEqual(result["observation"], "vw_reversal_observed")
        self.assertEqual([(s["raw_v_sign"], s["Iv_sign"]) for s in result["segments"]],
                         [(-1, -1), (1, 1)])
        self.assertEqual((result["physical_polarity"], result["absolute_gain"],
                          result["physical_on_time"]), ("unverified",) * 3)

    def test_missing_stale_or_misattributed_samples(self):
        for old, new in (("upd=1", "upd=0"), ("jeoc=0x07", "jeoc=0x00"),
                         ("trial=7", "trial=8"), ("id=260", "id=180"),
                         ("beat=260", "beat=99"), ("raw=2048", "raw=0"),
                         ("I_mA=0/-784/784", "I_mA=0/-70/70")):
            with self.subTest(old=old):
                lines = normal_lines()
                self.assertIn(old, lines[4])
                lines[4] = lines[4].replace(old, new)
                self.assertTrue(trial(lines)["issues"])
        self.assertTrue(trial(normal_lines()[:-1])["issues"])
        self.assertTrue(trial(normal_lines()[2:])["issues"])

    def test_noise_and_nonreversing_feedback(self):
        lines = [s.replace("1950", "2047").replace("2146", "2049").replace("784", "8")
                 for s in normal_lines()]
        self.assertEqual(trial(lines)["observation"], "undetermined")
        lines = [s.replace("2048/2146/1950", "2048/1950/2146").replace("0/784/-784", "0/-784/784")
                 for s in normal_lines()]
        self.assertEqual(trial(lines)["observation"], "undetermined")

    def test_repeated_queries_do_not_combine_incomplete_segments(self):
        lines = normal_lines()
        report = analyze(wire(lines[:7] + lines[:2] + lines[7:]))
        self.assertEqual(len(report["vw_readouts"]), 2)
        self.assertTrue(all(r["issues"] for r in report["vw_readouts"]))
        self.assertEqual(analyze(wire(lines[:2]))["vw_readouts"], [])

    def test_front_loaded_and_disconnected(self):
        lines = normal_lines()
        for i in range(3, 7):
            lines[i] = lines[i].replace("beat=" + str((180, 260, 340, 419)[i-3]),
                                        "beat=" + str(102 + i))
        self.assertTrue(trial(lines)["issues"])
        records = wire(normal_lines())
        records.insert(-1, dict(event="error", message="device disconnected"))
        report = analyze(records)
        self.assertEqual(report["outcome"], "transport_error")
        self.assertEqual(report["vw_readouts"][0]["observation"], "undetermined")


if __name__ == "__main__":
    unittest.main()
