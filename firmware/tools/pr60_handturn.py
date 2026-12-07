"""Read three stop-and-hold COM3 captures from one uninterrupted hand turn."""
import argparse
from datetime import datetime
import json
from pathlib import Path
import re

from pr60_serial_report import analyze


def read_position(path, *, first):
    with path.open(encoding="utf-8-sig") as stream:
        report = analyze(json.loads(line) for line in stream)
    if report["session"].get("port") != "COM3" or report["outcome"] != "matched_reply":
        raise ValueError(f"{path}: expected one complete COM3 status query")
    for line in report["lines"]:
        if (not first or line["after_tx"]) and line["text"].startswith("APP: idle cal=WAIT"):
            raise ValueError(f"{path}: restart during the trial")
    pair, = (p for p in report["pairs"] if p["after_tx"])
    if pair["status"]["stg"] not in ("IDLE", "STOPPED") or pair["status"]["moe"] != "0":
        raise ValueError(f"{path}: expected stopped output")
    extra = {}
    for name in ("VBUS", "ENC"):
        prefix = f"APP: {name} "
        lines = [line for line in report["lines"] if line["after_tx"] and line["complete"]
                 and line["text"].startswith(prefix)]
        if len(lines) != 1:
            raise ValueError(f"{path}: expected one {name} response")
        tokens = lines[0]["text"][len(prefix):].split()
        fields = dict(token.split("=", 1) for token in tokens)
        if fields.get("id") != pair["id"] or len(fields) != len(tokens):
            raise ValueError(f"{path}: inconsistent {name} response")
        extra[name] = fields
    if not {"raw", "mV", "valid", "age_ms", "reason"} <= extra["VBUS"].keys():
        raise ValueError(f"{path}: incomplete VBUS response")
    enc = extra["ENC"]
    if (enc.get("valid") != "1" or not re.fullmatch(r"[0-9]+", enc.get("cnt", ""))
            or not re.fullmatch(r"[+-]?[0-9]+", enc.get("total", ""))):
        raise ValueError(f"{path}: unavailable encoder count")
    cnt = int(enc["cnt"])
    if cnt > 65535:
        raise ValueError(f"{path}: CNT outside TIM3 range")
    return dict(wire=str(path), time=report["session"]["time"], id=pair["id"],
                cnt=cnt, total=int(enc["total"]))


def handturn(paths, view, outward):
    positions = [read_position(path, first=(i == 0)) for i, path in enumerate(paths)]
    start, turn, end = positions
    times = [datetime.fromisoformat(re.sub(r"(\.\d{6})\d+", r"\1", p["time"])) for p in positions]
    if not times[0] < times[1] < times[2]:
        raise ValueError("captures must be distinct and in start, full-turn, return order")
    forward = turn["total"] - start["total"]
    back = end["total"] - turn["total"]
    for a, b in ((start, turn), (turn, end)):
        if (b["total"] - a["total"] - (b["cnt"] - a["cnt"])) % 65536:
            raise ValueError("CNT and accumulated count disagree between captures")
    if forward * back >= 0:
        raise ValueError("outward and return counts must be nonzero and opposite")
    increasing = outward if forward > 0 else {"CW": "CCW", "CCW": "CW"}[outward]
    return dict(view=view, outward=outward, increasing=increasing, counts_per_turn=abs(forward),
                return_travel_counts=back, net_counts=end["total"] - start["total"], positions=positions)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--view", required=True, help="observed side looking toward the sensor")
    parser.add_argument("--outward", required=True, choices=("CW", "CCW"))
    parser.add_argument("wire", type=Path, nargs=3, metavar="wire.jsonl")
    args = parser.parse_args()
    try:
        print(json.dumps(handturn(args.wire, args.view, args.outward), indent=2, ensure_ascii=False))
    except (KeyError, OSError, ValueError) as exc:
        parser.exit(1, f"undetermined: {exc}\n")
