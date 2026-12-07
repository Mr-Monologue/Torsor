"""Offline trials with hypothetical counts and the existing query wire format."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from pr60_handturn import handturn
from pr60_vw_readout_test import EXAMPLE, wire


class HandTurnTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.paths = [Path(temp.name) / f"{i}.jsonl" for i in range(3)]

    def position(self, index, total, *, edit=lambda lines: lines):
        qid = str(index + 1)
        cnt = (65534 + total) % 65536
        lines = [s.replace("id=44", "id=" + qid) for s in EXAMPLE[:2]]
        lines += [f"APP: VBUS id={qid} raw=2507 mV=22223 valid=1 age_ms=55 reason=OK",
                  f"APP: ENC id={qid} cnt={cnt} total={total} valid=1"]
        records = wire(edit(lines))
        records[0].update(port="COM3", time=f"2026-12-06T19:00:0{index}.1234567+08:00")
        self.paths[index].write_text("\n".join(json.dumps(r) for r in records), encoding="utf-8")

    def test_full_turn_and_return_across_rollovers(self):
        for counts, net, direction in [(70000, 2, "CW"), (-70000, -3, "CCW")]:
            with self.subTest(counts=counts):
                for index, total in enumerate((0, counts, net)):
                    self.position(index, total)
                result = handturn(self.paths, "magnet side", "CW")
                self.assertEqual((result["increasing"], result["counts_per_turn"],
                                  result["net_counts"]), (direction, 70000, net))

    def test_missing_ambiguous_or_powered_readout(self):
        self.position(0, 0)
        self.position(2, 1)
        for edit in (lambda x: x[:-1], lambda x: [*x, x[-1]],
                     lambda x: [*x[:-1], x[-1].replace("valid=1", "valid=0")],
                     lambda x: [*x[:-1], x[-1].replace("id=2", "id=200")],
                     lambda x: [*x[:-1], x[-1].replace("cnt=98", "cnt=2")],
                     lambda x: [x[0].replace("moe=0", "moe=1"), *x[1:]],
                     lambda x: [*x[:2], x[-1]], lambda x: [*x, "APP: idle cal=WAIT"]):
            self.position(1, 100, edit=edit)
            with self.assertRaises(ValueError):
                handturn(self.paths, "magnet side", "CW")

    def test_no_motion_no_reversal_or_reordered_files(self):
        for counts in ((0, 0, 0), (0, 50, 60), (0, 50, 50)):
            for index, total in enumerate(counts):
                self.position(index, total)
            with self.assertRaisesRegex(ValueError, "opposite"):
                handturn(self.paths, "magnet side", "CCW")
        with self.assertRaisesRegex(ValueError, "order"):
            handturn(self.paths[::-1], "magnet side", "CCW")


if __name__ == "__main__":
    unittest.main()
