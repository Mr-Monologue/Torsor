"""Interpret stored VWTEST records from one query. All timing here is firmware-reported."""
import re


ZERO_BAND_MA = 200
UINT32_MASK = (1 << 32) - 1


def numbers(fields, name, count=1, separator="/", signed=False):
    parts = fields[name].split(separator)
    pattern = r"[+-]?[0-9]+" if signed else r"[0-9]+"
    if len(parts) != count or not all(re.fullmatch(pattern, p) for p in parts):
        raise ValueError(f"invalid {name}")
    return [int(part) for part in parts]


def read_vw_records(lines, pair):
    result = dict(status_id=pair["id"] if pair else None, trial=None, segments=[],
                  issues=[], observation="undetermined", physical_polarity="unverified",
                  absolute_gain="unverified", physical_on_time="unverified")
    issues = result["issues"]
    if not pair or pair["status"]["moe"] != "0" or pair["status"]["stg"] not in ("IDLE", "STOPPED"):
        issues.append("missing paired stopped STATUS/I_OBS")

    ids = set()
    segments = result["segments"]
    active = None
    for line in lines:
        try:
            fields = line["fields"]
            trial, = numbers(fields, "trial")
            direction, = numbers(fields, "dir", signed=True)
            if direction not in (-1, 1):
                raise ValueError("invalid dir")
            if result["trial"] is None:
                result["trial"] = trial
            if result["trial"] != trial:
                raise ValueError("trial changed within one response")
            if line["kind"] == "VW_SEG":
                active = None
                start, end = numbers(fields, "beats", 2, "..")
                on_beats, = numbers(fields, "onBeats")
                count, = numbers(fields, "n")
                duration, = numbers(fields, "durMs")
                on_ms, off_ms = numbers(fields, "moeMs", 2, "..")
                reason = fields["end"]
                expected = (320, 400, 20, "20000Hz", "MAX")
                reported = (on_beats, *numbers(fields, "maxBeats"), *numbers(fields, "maxMs"),
                            fields["basis"], reason)
                if (reported != expected or count != 4 or duration > 20
                        or ((off_ms - on_ms) & UINT32_MASK) != duration
                        or ((end - start) & UINT32_MASK) != on_beats):
                    issues.append(f"dir={direction}: outside normal 320-beat readout or abnormal end")
                active = dict(dir=direction, start=start, end=end, on_beats=on_beats,
                              duration_ms=duration, reason=reason, declared=count, samples=[])
                segments.append(active)
                continue
            if active is None or active["dir"] != direction:
                raise ValueError("sample has no matching segment header")
            beat, = numbers(fields, "beat")
            ident, = numbers(fields, "id")
            elapsed = (beat - active["start"]) & UINT32_MASK
            samples = active["samples"]
            if not 0 < elapsed <= active["on_beats"] or (samples and elapsed <= samples[-1]["rel_beat"]):
                raise ValueError("sample outside segment or out of order")
            if ident in ids:
                raise ValueError("duplicate sample id")
            ids.add(ident)
            arr, = numbers(fields, "arr")
            ccr = numbers(fields, "ccr", 3)
            raw = numbers(fields, "raw", 3)
            offset = numbers(fields, "off_mCnt", 3)
            current = numbers(fields, "I_mA", 3, signed=True)
            scale, = numbers(fields, "scale_uA")
            if (fields["cal"] != "1" or fields["upd"] != "1" or fields["jeoc"].lower() != "0x07"
                    or any(not 0 < value < 4095 for value in raw) or not scale
                    or any(not 0 < value < 4095000 for value in offset)):
                raise ValueError("stale, incomplete, clipped or uncalibrated sample")
            if not all(v <= arr for v in ccr) or direction * (ccr[1] - ccr[2]) <= 0:
                raise ValueError("CCR inconsistent with segment direction")
            delta = [r * 1000 - o for r, o in zip(raw, offset)]
            # Offset and mA are truncated separately for telemetry. Preserve sign as reported.
            if any(abs(abs(i) * 1_000_000 - abs(d) * scale) > 2_000_000
                   for i, d in zip(current, delta)):
                raise ValueError("raw, offset, scale and reported current magnitude disagree")
            samples.append(dict(id=ident, rel_beat=elapsed, delta_mCnt=delta, I_mA=current))
        except (KeyError, ValueError) as exc:
            issues.append(f"{line['kind']}: {exc}")
            if line["kind"] == "VW_SEG":
                active = None

    if [seg["dir"] for seg in segments] != [1, -1]:
        issues.append("expected a positive and a negative segment in order")
    elif not 0 < ((segments[1]["start"] - segments[0]["end"]) & UINT32_MASK) < (1 << 31):
        issues.append("missing off interval between segments")
    for seg in segments:
        if len(seg["samples"]) != seg["declared"]:
            issues.append(f"dir={seg['dir']}: retained sample count differs from header")
        elif seg["samples"] and not (seg["samples"][0]["rel_beat"] <= seg["on_beats"] // 2
                                     < seg["samples"][-1]["rel_beat"]):
            issues.append(f"dir={seg['dir']}: samples do not span the excitation window")
    if issues:
        return result

    for seg in segments:
        signatures = []
        for sample in seg["samples"]:
            u, v, w = sample["I_mA"]
            if abs(u) > ZERO_BAND_MA:
                result["reason"] = "open U outside zero-current band"
                return result
            if min(abs(v), abs(w)) <= ZERO_BAND_MA:
                continue
            _, dv, dw = sample["delta_mCnt"]
            if v * w >= 0 or dv * dw >= 0:
                result["reason"] = "V and W did not show opposite responses"
                return result
            signatures.append((1 if dv > 0 else -1, 1 if v > 0 else -1))
        if len(signatures) < 2 or len(set(signatures)) != 1:
            result["reason"] = "insufficient consistent V/W samples above the zero-current band"
            return result
        seg["raw_v_sign"], seg["Iv_sign"] = signatures[0]
    pos, neg = segments
    if pos["raw_v_sign"] == -neg["raw_v_sign"] and pos["Iv_sign"] == -neg["Iv_sign"]:
        result["observation"] = "vw_reversal_observed"
    else:
        result["reason"] = "V/W signs did not reverse across the two segments"
    return result
