"""Decode one PR60 wire.jsonl without altering its lossless transport record."""
import json
import re
import sys
from pathlib import Path

if __package__:
    from .pr60_vw_readout import read_vw_records
else:
    from pr60_vw_readout import read_vw_records


def shared_fields_match(status, obs):
    try:
        currents = [status[key] for key in ("Iu", "Iv", "Iw")]
        return (all(re.fullmatch(r"-?[0-9]+mA", item) for item in currents)
                and "/".join(item[:-2] for item in currents) == obs["I_mA"]
                and status["raw"] == obs["raw"]
                and re.fullmatch(r"[0-9]+/[0-9]+/[0-9]+", obs["raw"])
                and status["upd"] == obs["upd"] and obs["upd"] in ("0", "1")
                and status["cal"] == {"0": "WAIT", "1": "READY"}[obs["cal"]]
                and re.fullmatch(r"[0-9]+/[0-9]+/[0-9]+", obs["off_mCnt"])
                and re.fullmatch(r"[0-9]+", obs["scale_uA"])
                and re.fullmatch(r"0x[0-9A-Fa-f]{2}", obs["jeoc"])
                and obs["sameTrig"] in ("0", "1")
                and all(key in status for key in ("stg", "moe", "stop", "ocSnap")))
    except KeyError:
        return False


def analyze(records):
    report = dict(session={}, opened=False, rx_bytes=0, tx_hex=[], lines=[],
                  pairs=[], vw_readouts=[], issues=[], errors=[], end="incomplete")
    pending = None
    partial = bytearray()
    first_time = None
    after_tx = False
    request_issue_start = 0
    vw_lines = []
    vw_pair = None

    def finish_vw():
        nonlocal vw_pair
        if vw_lines:
            readout = read_vw_records(vw_lines, vw_pair)
            readout["after_tx"] = after_tx
            report["vw_readouts"].append(readout)
            vw_lines.clear()
        vw_pair = None

    def missing_obs():
        nonlocal pending
        if pending is not None:
            report["issues"].append(f"missing I_OBS for STATUS id={pending['fields']['id']}")
            pending = None

    def line(data, last_time, complete):
        nonlocal pending, vw_pair
        text = data.removesuffix(b"\r").decode("ascii", "backslashreplace")
        entry = dict(first_rx=first_time, last_rx=last_time, text=text,
                     complete=complete, after_tx=after_tx, kind="other")
        report["lines"].append(entry)
        if not complete:
            entry["kind"] = "partial"
            report["issues"].append("unterminated RX line")
            if text.startswith(("APP: VW_SEG", "APP: VW_SAMP")):
                vw_lines.append(entry)
            return
        is_status = text.startswith("APP: STATUS ")
        is_obs = text.startswith("APP: I_OBS ")
        if is_status:
            finish_vw()
            missing_obs()
        if any(octet < 32 or octet > 126 for octet in data.removesuffix(b"\r")):
            entry["kind"] = "garbled"
            report["issues"].append("non-printable or non-ASCII RX line")
            if text.startswith(("APP: VW_SEG", "APP: VW_SAMP")):
                vw_lines.append(entry)
            return
        if text.startswith("APP: idle cal=WAIT"):
            finish_vw()
            missing_obs()
            return
        if text.startswith(("APP: VW_SEG ", "APP: VW_SAMP ")):
            entry["kind"] = text.split()[1]
            tokens = text.split()[2:]
            fields = dict(item.split("=", 1) for item in tokens if "=" in item)
            # Keep the raw line in all cases. Ambiguous fields cannot support a verdict.
            entry["fields"] = fields if len(fields) == len(tokens) else {}
            vw_lines.append(entry)
            return
        if not (is_status or is_obs):
            return
        if is_obs and vw_pair is not None:
            finish_vw()
        entry["kind"] = "STATUS" if is_status else "I_OBS"
        fields = dict(item.split("=", 1) for item in text.split()[2:] if "=" in item)
        entry["fields"] = fields
        if not re.fullmatch(r"[0-9]+", fields.get("id", "")):
            report["issues"].append(f"invalid {entry['kind']} line or id")
            return
        if is_status:
            pending = entry
            return
        if pending is None:
            report["issues"].append(f"missing STATUS for I_OBS id={fields['id']}")
            return
        status = pending["fields"]
        pending = None
        if status["id"] != fields["id"]:
            report["issues"].append(f"id mismatch: STATUS={status['id']} I_OBS={fields['id']}")
            return
        if not shared_fields_match(status, fields):
            report["issues"].append(f"missing or inconsistent fields for id={fields['id']}")
            return
        report["pairs"].append(dict(id=fields["id"], after_tx=after_tx, status=status, obs=fields))
        vw_pair = report["pairs"][-1]

    last_rx = None
    for row in records:
        event = row["event"]
        if event == "session":
            report["session"] = row
        elif event == "open":
            report["opened"] = True
        elif event == "tx":
            missing_obs()
            if partial:
                line(bytes(partial), last_rx, False)
                partial.clear()
            finish_vw()
            report["tx_hex"].append(row["hex"])
            after_tx = True
            request_issue_start = len(report["issues"])
        elif event == "rx":
            data = bytes.fromhex(row["hex"])
            report["rx_bytes"] += len(data)
            last_rx = row["time"]
            segments = data.split(b"\n")
            for index, segment in enumerate(segments):
                if not partial:
                    first_time = last_rx
                partial.extend(segment)
                if index < len(segments) - 1:
                    line(bytes(partial), last_rx, True)
                    partial.clear()
        elif event == "end":
            report["end"] = row["reason"]
        elif event == "error":
            report["errors"].append(row)
    if partial:
        line(bytes(partial), last_rx, False)
    missing_obs()
    finish_vw()
    action = report["session"].get("action")
    replies = [p for p in report["pairs"] if p["after_tx"]]
    if report["errors"] or not report["opened"] or report["end"] == "incomplete":
        outcome = "transport_error"
        for readout in report["vw_readouts"]:
            readout["observation"] = "undetermined"
            readout["issues"].append("capture transport error")
    elif action == "status" and report["tx_hex"] != ["3F"]:
        outcome = "query_not_sent"
    elif action == "status" and len(replies) != 1:
        outcome = "no_matching_reply" if not replies else "ambiguous_reply"
        if not replies and len(report["issues"]) == request_issue_start:
            report["issues"].append("no complete STATUS / I_OBS response after TX")
    elif action == "status" and len(report["issues"]) > request_issue_start:
        outcome = "reply_with_errors"
    elif action == "status":
        outcome = "matched_reply"
    else:
        outcome = "captured" if report["rx_bytes"] else "no_rx"
    report["outcome"] = outcome
    return report


def main(raw):
    with raw.open(encoding="utf-8-sig") as stream:
        def records():
            for number, record in enumerate(stream, 1):
                try:
                    yield json.loads(record)
                except json.JSONDecodeError as exc:
                    yield {"event": "error", "message": f"invalid wire JSON at line {number}: {exc}"}
        result = analyze(records())
    dest = raw.with_name("report.json")
    dest.write_text(json.dumps(result, ensure_ascii=True, indent=2) + "\n", encoding="utf-8")
    print(f"{result['outcome']}: RX {result['rx_bytes']} B, TX {result['tx_hex']}, "
          f"pairs {len(result['pairs'])}, issues {len(result['issues'])}, end {result['end']}")
    for error in result["errors"]:
        print(error.get("type", "error"), error["message"])
    for issue in result["issues"][:4]:
        print(issue)
    for trial in result["vw_readouts"]:
        print(f"VW trial={trial['trial']} STATUS={trial['status_id']} {trial['observation']}")
        for issue in trial["issues"]:
            print("  " + issue)
    print(f"Raw: {raw}\nReport: {dest}")
    return 0 if result["outcome"] in ("matched_reply", "captured", "no_rx") else 1


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1])))
