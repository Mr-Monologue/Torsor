"""Check W01 records without changing them. Python 3.11+, standard library."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys


class Unconfirmed(ValueError):
    """Required input for a determination is missing."""


NEXT = {
    "PLANNED": {"IMPLEMENTING"},
    "IMPLEMENTING": {"FUNCTION_VALIDATION"},
    "FUNCTION_VALIDATION": {"QUALITY_CHECK", "REPAIRING", "REASSESSMENT_REQUIRED"},
    "QUALITY_CHECK": {"REVIEWING", "REPAIRING", "REASSESSMENT_REQUIRED"},
    "REVIEWING": {"REPAIRING", "ACCEPTED", "REASSESSMENT_REQUIRED"},
    "REPAIRING": {"FUNCTION_VALIDATION", "REASSESSMENT_REQUIRED"},
    "REASSESSMENT_REQUIRED": {"DECISION_REQUIRED", "BLOCKED"},
    "DECISION_REQUIRED": set(),
    "BLOCKED": {"REASSESSMENT_REQUIRED"},
    "ACCEPTED": {"REVIEWING"},
}
RESULTS = {"PASS", "FAIL", "NOT RUN"}


def require(test, message):
    if not test:
        raise ValueError(message)


def fields(obj, names):
    require(isinstance(obj, dict), "expected object")
    for key in names.split():
        require(key in obj, f"missing field: {key}")


def label(value):
    return isinstance(value, str) and bool(value.strip())


def labels(items):
    return isinstance(items, list) and bool(items) and all(map(label, items))


def number(value):
    return type(value) is int and value >= 0


def index(items, key):
    require(isinstance(items, list), f"expected list indexed by {key}")
    result = {}
    for item in items:
        fields(item, key)
        ident = item[key]
        require(label(ident) and ident not in result, f"invalid or duplicate {key}: {ident}")
        result[ident] = item
    return result


def feature_branch(name):
    """A literal Git branch under feature/, never a refspec or revision expression."""
    if not name.startswith("feature/") or name.endswith(".") or ".." in name or "@{" in name:
        return False
    if re.search(r"[\x00-\x20\x7f~^:?*\[\\]", name):
        return False
    return all(part and not part.startswith(".") and not part.endswith(".lock") for part in name.split("/"))


def delivery_contract(c):
    plan = c.get("git_delivery")
    if plan is None:
        return
    fields(plan, "mode branch remote paths executor verifier")
    require(plan["mode"] in ("local", "remote") and label(plan["branch"]), "invalid delivery target")
    if plan["mode"] == "remote":
        require(label(plan["remote"]) and feature_branch(plan["branch"]),
                "expected a named remote and a feature branch")
    else:
        require(plan["remote"] is None, "local delivery has no remote target")
    require(labels(plan["paths"]) and len(set(plan["paths"])) == len(plan["paths"]), "missing or duplicate delivery paths")
    for path in plan["paths"]:
        require(not re.match(r"[/\\]|[A-Za-z]:", path) and "\\" not in path
                and all(part not in ("", ".", "..") for part in path.split("/")), "expected repository-relative file")
    require(all(plan[k] in c["roles"] for k in ("executor", "verifier")), "unknown delivery role")
    auth = c["authorization"]
    ops = (set(auth["allowed"]) - set(auth["prohibited"])) & {"stage", "commit", "push"}
    require("push" not in ops or plan["mode"] == "remote", "push requires an explicit remote target")
    require(not ops or label(c["authorization"]["reference"]), "missing delivery authorization reference")


def git_revision(value):
    return label(value) and re.fullmatch(r"(?:[0-9a-f]{40}|[0-9a-f]{64})", value) and int(value, 16) != 0


def check_delivery(c, s):
    plan = c.get("git_delivery")
    record = s.get("git_delivery")
    if plan is None:
        require(record is None, "delivery record without a contract")
        return
    accepted = s["state"] == "ACCEPTED"
    if record is None:
        require(not accepted, "pending Git delivery: missing checkpoint evidence")
        return
    fields(record, "branch actions")
    require(record["branch"] == plan["branch"], "delivery branch mismatch")
    actions = index(record["actions"], "operation")
    for op, action in actions.items():
        auth = c["authorization"]
        require(op in ("stage", "commit", "push") and op in auth["allowed"] and op not in auth["prohibited"],
                f"unauthorized delivery operation: {op}")
        role = plan["executor"]
        require(action.get("role") == role and action.get("actor") == c["roles"][role]
                and label(action.get("evidence")), f"{op}: wrong executor or missing evidence")
        if op == "push":
            require(action.get("remote") == plan["remote"] and action.get("branch") == plan["branch"],
                    "push target outside authorization")
    if not accepted:
        return
    fields(record, "commit committed_paths pending_paths scope_evidence verified_by")
    sha = record["commit"]
    require(git_revision(sha) and sha == s["candidate"], "delivery commit/candidate mismatch")
    require(git_revision(s["git_baseline"]) and s["git_baseline"] != sha,
            "delivery must change task paths from a distinct baseline commit")
    require(record["pending_paths"] == [] and labels(record["committed_paths"])
            and sorted(record["committed_paths"]) == sorted(plan["paths"]) and label(record["scope_evidence"]),
            "pending or out-of-scope task paths in delivery")
    require({"stage", "commit"} <= actions.keys(), "missing authorized stage/commit evidence")
    require(actions["commit"].get("revision") == sha, "commit action revision mismatch")
    require(all(v.get("revision") == sha for v in s["verification"]), "verification revision differs from delivery")
    verifier = record["verified_by"]
    role = plan["verifier"]
    fields(verifier, "role actor evidence")
    require(verifier["role"] == role and verifier["actor"] == c["roles"][role] and label(verifier["evidence"]),
            "wrong delivery verifier or missing evidence")
    if plan["mode"] == "remote":
        remote = record.get("remote")
        fields(remote, "name branch tip contains evidence")
        require(remote["name"] == plan["remote"] and remote["branch"] == plan["branch"]
                and git_revision(remote["tip"]) and remote["tip"] != s["git_baseline"]
                and remote["contains"] == sha and label(remote["evidence"]),
                "missing target remote branch containment evidence")


def contract(data):
    fields(data, "task_id contract_version stage module goal in_scope out_of_scope constraints acceptance "
                 "roles budget completion stop authorization amendments")
    for key in ("task_id", "module", "goal", "completion", "stop"):
        require(label(data[key]), f"empty {key}")
    require(number(data["contract_version"]) and data["contract_version"] > 0, "invalid contract version")
    require(data["stage"] in ("S0", "S1", "S2", "S3", "S4"), "invalid stage")
    for key in ("in_scope", "out_of_scope", "constraints"):
        require(isinstance(data[key], list) and all(map(label, data[key])), f"invalid {key}")
    require(bool(data["in_scope"]), "missing scope")
    fields(data["roles"], "orchestrator implementer reviewer owner")
    for role in ("orchestrator", "implementer", "reviewer", "owner"):
        require(label(data["roles"][role]), f"missing role: {role}")
    fields(data["authorization"], "reference allowed prohibited")
    for key in ("allowed", "prohibited"):
        require(isinstance(data["authorization"][key], list) and all(map(label, data["authorization"][key])),
                f"invalid authorization.{key}")
    budget = data["budget"]
    fields(budget, "full_reviews task_repair_rounds per_cluster_rounds")
    require(all(number(budget[k]) for k in ("full_reviews", "task_repair_rounds", "per_cluster_rounds")), "invalid budget")
    criteria = index(data["acceptance"], "id")
    require(bool(criteria), "missing acceptance criteria")
    for item in criteria.values():
        require(all(label(item.get(k)) for k in ("condition", "verification", "evidence_location")), "incomplete criterion")
    require(isinstance(data["amendments"], list), "invalid amendments")
    versions = []
    for item in data["amendments"]:
        fields(item, "version reason impact approval")
        require(all(label(item[k]) for k in ("reason", "impact", "approval")), "unapproved amendment")
        versions.append(item["version"])
    require(versions == list(range(2, data["contract_version"] + 1)), "missing amendment history")
    return criteria


def legal(source, target, resume):
    if source not in NEXT or target not in NEXT:
        return False
    if target in NEXT[source]:
        return True
    if source in {"BLOCKED", "DECISION_REQUIRED"} and target in {"PLANNED", resume}:
        return True
    return source != "ACCEPTED" and target in {"BLOCKED", "DECISION_REQUIRED"} and target != source


def events(state):
    history = state["events"]
    require(isinstance(history, list), "invalid events")
    last = None
    for event in history:
        fields(event, "sequence from to actor contract_version reason evidence")
        require(number(event["sequence"]) and event["sequence"] > 0, "invalid event sequence")
        require(all(label(event[k]) for k in ("actor", "reason", "evidence")), "missing transition evidence")
        require(number(event["contract_version"]) and 0 < event["contract_version"] <= state["contract_version"],
                "invalid event contract version")
        resume = event.get("resume_state")
        if last and last["to"] in {"BLOCKED", "DECISION_REQUIRED"}:
            resume = last["from"]
        require(legal(event["from"], event["to"], resume), f"illegal transition: {event['from']} -> {event['to']}")
        if last:
            require(event["from"] == last["to"] and event["sequence"] == last["sequence"] + 1,
                    "discontinuous event log")
        last = event
    seq = state["checkpoint"]["sequence"]
    require(number(seq), "invalid checkpoint sequence")
    if last:
        require((last["to"], last["sequence"], last["contract_version"]) ==
                (state["state"], seq, state["contract_version"]), "checkpoint/event mismatch")
    elif seq or state["state"] != "PLANNED":
        raise Unconfirmed("supply the last checkpoint event")


def validate(c, s):
    criteria = contract(c)
    delivery_contract(c)
    fields(s, "task_id contract_version stage state git_baseline candidate review_scope issues rounds "
              "full_reviews_used remaining cluster_rounds_used verification checkpoint events")
    require(all(c[k] == s[k] for k in ("task_id", "contract_version", "stage")), "contract/state mismatch")
    status = s["state"]
    require(status in NEXT, "invalid state")
    if status != "PLANNED":
        require(label(c["authorization"]["reference"]) and labels(c["authorization"]["allowed"]), "missing authorization")
        require(label(s["git_baseline"]) and labels(s["review_scope"]), "missing baseline or review scope")
    fields(s["checkpoint"], "sequence last_action next_action resume_state")
    require(all(label(s["checkpoint"][k]) for k in ("last_action", "next_action")), "empty checkpoint action")
    if status in {"BLOCKED", "DECISION_REQUIRED"}:
        require(s["checkpoint"]["resume_state"] in NEXT, "missing recovery checkpoint")
    events(s)
    if status in {"BLOCKED", "DECISION_REQUIRED"}:
        require(s["checkpoint"]["resume_state"] == s["events"][-1]["from"], "recovery checkpoint mismatch")
    issues = index(s["issues"], "id")
    rounds = index(s["rounds"], "id")
    counts = Counter()
    for rid, entry in rounds.items():
        fields(entry, "clusters change verification incremental_review")
        if not labels(entry["clusters"]):
            raise Unconfirmed(f"{rid}: confirm root cluster")
        require(len(set(entry["clusters"])) == len(entry["clusters"]), f"{rid}: duplicate cluster")
        require(label(entry["change"]), f"{rid}: missing actual change")
        require(all(label(entry[k]) for k in ("verification", "incremental_review")),
                f"{rid}: record results or explicitly mark pending")
        counts.update(entry["clusters"])
    blocking = []
    decisions = []
    associated = set()
    for issue in issues.values():
        fields(issue, "classification status requirement evidence reason hypothesis round_ids reopen_if")
        require(all(label(issue[k]) for k in ("requirement", "evidence", "reason", "hypothesis", "reopen_if")),
                f"{issue['id']}: incomplete issue")
        kind = issue["classification"]
        require(kind in {"BLOCKING", "DEFERRED", "SUGGESTION", "DECISION_REQUIRED"}, "invalid classification")
        require(issue["status"] in {"OPEN", "IN_REPAIR", "CLOSED", "QUEUED"}, "invalid issue status")
        if kind == "BLOCKING" and not label(issue.get("cluster")):
            raise Unconfirmed(f"{issue['id']}: confirm root cluster")
        ids = issue["round_ids"]
        require(isinstance(ids, list) and len(ids) == len(set(ids)), "invalid issue round IDs")
        for rid in ids:
            require(rid in rounds and issue.get("cluster") in rounds[rid]["clusters"], "issue/round mismatch")
            associated.add((rid, issue["cluster"]))
        if issue["status"] != "CLOSED":
            if kind == "BLOCKING":
                blocking.append(issue)
            if kind == "DECISION_REQUIRED":
                decisions.append(issue)
    require(associated == {(rid, cl) for rid, r in rounds.items() for cl in r["clusters"]}, "unlinked repair round")
    if status == "REPAIRING":
        require(blocking, "no confirmed blocking issue for repair")
    b = c["budget"]
    require(isinstance(s["cluster_rounds_used"], dict) and all(map(number, s["cluster_rounds_used"].values()))
            and dict(counts) == s["cluster_rounds_used"], "cluster ledger mismatch")
    require(all(v <= b["per_cluster_rounds"] for v in counts.values()), "root cluster budget exceeded")
    used = s["full_reviews_used"]
    require(number(used), "invalid full review count")
    expected = {"task_repair_rounds": b["task_repair_rounds"] - len(rounds), "full_reviews": b["full_reviews"] - used}
    require(s["remaining"] == expected and all(map(number, s["remaining"].values())), "task/review budget mismatch")
    verification = index(s["verification"], "acceptance_id")
    require(set(verification) == set(criteria), "acceptance coverage mismatch")
    for v in verification.values():
        require(v.get("result") in RESULTS, "invalid verification result")
        require(v["result"] == "NOT RUN" or label(v.get("evidence")), "missing verification evidence")
    exhausted = [i for i in blocking if not expected["task_repair_rounds"]
                 or counts[i["cluster"]] >= b["per_cluster_rounds"]]
    if exhausted and status in {"BLOCKED", "DECISION_REQUIRED"}:
        failed = Counter(cluster for r in rounds.values() if r.get("outcome") == "FAIL" for cluster in r["clusters"])
        if any(failed[i["cluster"]] >= b["per_cluster_rounds"] > 0 for i in exhausted):
            require(any(e["from"] == "REASSESSMENT_REQUIRED" for e in s["events"]),
                    "REASSESSMENT_REQUIRED: record the reassessment before waiting for a decision")
    if exhausted and status not in {"BLOCKED", "REASSESSMENT_REQUIRED", "DECISION_REQUIRED"}:
        # A charged last round can still be tested and reviewed, never charged again.
        last = next(reversed(rounds), None)
        in_flight = (last and rounds[last].get("outcome") == "PENDING"
                     and all(i["status"] == "IN_REPAIR" and last in i["round_ids"] for i in exhausted))
        require(in_flight and status in {"REPAIRING", "FUNCTION_VALIDATION", "QUALITY_CHECK", "REVIEWING"},
                "REASSESSMENT_REQUIRED: exhausted repair budget with unresolved blocker")
    if status == "ACCEPTED":
        require(all(r.get("outcome") != "PENDING" for r in rounds.values()), "unfinished repair verification")
        require(not blocking and not decisions, "open blocking issue or required decision")
        require(label(s["candidate"]) and (used or not b["full_reviews"]), "missing candidate or required review")
        require(all(v["result"] == "PASS" for v in verification.values()), "required verification not PASS")
    check_delivery(c, s)


def compare(c, s, old_c, old):
    validate(old_c, old)
    require(old["task_id"] == s["task_id"], "different task")
    if c != old_c:
        require(c["contract_version"] == old_c["contract_version"] + 1 and
                c["amendments"][:-1] == old_c["amendments"], "unrecorded contract change")
        require(c["budget"] == old_c["budget"], "cannot renew task budget")
    require(s["full_reviews_used"] >= old["full_reviews_used"], "full review count reset")
    for before, after in zip(old["rounds"], s["rounds"]):
        require(all(before[k] == after[k] for k in ("id", "clusters", "change")), "repair history rewritten")
        if before.get("outcome") in ("PASS", "FAIL"):
            require(before["outcome"] == after.get("outcome"), "completed round reopened")
    require(len(s["rounds"]) >= len(old["rounds"]), "repair history truncated")
    current = index(s["issues"], "id")
    for i in old["issues"]:
        updated = current.get(i["id"])
        require(updated and updated.get("cluster") == i.get("cluster")
                and updated["round_ids"][:len(i["round_ids"])] == i["round_ids"], "issue history lost")
        if i["classification"] == "BLOCKING" and updated["classification"] != "BLOCKING":
            require(c != old_c or label(updated.get("decision_evidence")), "missing reclassification decision")
    seq = old["checkpoint"]["sequence"]
    known = {e["sequence"]: e for e in old["events"]}
    require(all(known[e["sequence"]] == e for e in s["events"] if e["sequence"] in known),
            "checkpoint evidence rewritten")
    delta = [e for e in s["events"] if e["sequence"] > seq]
    if delta:
        require(delta[0]["sequence"] == seq + 1 and delta[0]["from"] == old["state"], "checkpoint gap")
        if delta[0]["from"] in {"BLOCKED", "DECISION_REQUIRED"}:
            require(legal(old["state"], delta[0]["to"], old["checkpoint"]["resume_state"]), "invalid recovery")
        for event in delta:
            if event["to"] == "PLANNED":
                require(c != old_c, "replanning requires an approved contract revision")
    else:
        require(s["state"] == old["state"] and s["checkpoint"]["sequence"] == seq, "missing transition")
    if len(s["rounds"]) > len(old["rounds"]):
        require(old["state"] == "REPAIRING" or s["state"] == "REPAIRING"
                or any(e["to"] == "REPAIRING" for e in delta), "repair outside authorized state")
    if old["full_reviews_used"] and s["full_reviews_used"] > old["full_reviews_used"]:
        require(c != old_c, "full review restarted without revised scope")


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("contract", type=Path)
    parser.add_argument("state", type=Path)
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--previous-contract", type=Path)
    args = parser.parse_args()
    s = {}
    try:
        c, s = read(args.contract), read(args.state)
        if isinstance(s, dict):
            print("task", s.get("task_id"), "stage", s.get("stage"), "state", s.get("state"), "remaining", s.get("remaining"))
        validate(c, s)
        if args.previous_contract and not args.previous:
            raise ValueError("--previous-contract requires --previous")
        if args.previous:
            compare(c, s, read(args.previous_contract) if args.previous_contract else c, read(args.previous))
        else:
            print("History NOT RUN: static snapshot only")
    except (Unconfirmed, FileNotFoundError) as error:
        print("NOT RUN: cannot authorize continuation;", error)
        return 2
    except (KeyError, TypeError, OSError, ValueError) as error:
        print("FAIL: stop and reconcile records;", error)
        return 1
    action = {"PLANNED": "confirm contract, authorization and preflight", "IMPLEMENTING": "implement scoped work",
              "FUNCTION_VALIDATION": "validate current candidate", "QUALITY_CHECK": "check required constraints",
              "REVIEWING": "review current evidence within scope", "REPAIRING": "continue the authorized round",
              "ACCEPTED": "stop", "BLOCKED": "wait for blocker evidence", "DECISION_REQUIRED": "obtain owner decision",
              "REASSESSMENT_REQUIRED": "prepare reassessment report"}
    if c.get("git_delivery") and s["state"] == "REVIEWING":
        action["REVIEWING"] = "verify scoped Git delivery and tested revision; delegate authorized pending operations"
    print("PASS: consistent record; permitted next:", action[s["state"]])
    return 0


if __name__ == "__main__":
    sys.exit(main())
