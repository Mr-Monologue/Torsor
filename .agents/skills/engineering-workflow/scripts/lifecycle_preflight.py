"""Read-only lifecycle integration using the independently pinned Bootstrap runner."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from contextlib import contextmanager


REPOSITORY = "Mr-Monologue/universal-git-governance"
RUNNER_SHA = "b31b10197e2a2cebd09220e05dd026bc0a34911b9cbd1ae8a761f7dc6b513570"
CATALOG_SHA = "7aadcb2824befbba1672c7617a2f92e2fb77ca71bee01e453cae01c4e6f1b4ec"
EVENTS = ("project", "start", "resume", "handover", "complete", "switch")


@contextmanager
def verified_runner(project, runner_sha, catalog_sha):
    # Execute the authenticated byte snapshot, even if the deployment is changed concurrently.
    tmp_root = Path(tempfile.gettempdir()).resolve()
    if tmp_root.is_relative_to(project):
        raise ValueError("TEMP must be outside the inspected project")
    with tempfile.TemporaryDirectory(dir=tmp_root) as tmp:
        directory = Path(tmp)
        for name, pin in (("cloud-bootstrap.pyz", runner_sha), ("bootstrap-v1.json", catalog_sha)):
            if not re.fullmatch("[0-9a-f]{64}", pin):
                raise ValueError("invalid Owner-approved SHA-256")
            raw = (project / ".agents/bootstrap" / name).read_bytes()
            if hashlib.sha256(raw).hexdigest() != pin:
                raise ValueError(f"unverified deployment: {name}")
            (directory / name).write_bytes(raw)

        def run(action, *selection):
            if action not in ("operation-status", "freeze", "updates", "upgrade"):
                raise ValueError("unavailable preflight query")
            if selection and (action != "upgrade" or len(selection) != 2):
                raise ValueError("unexpected query arguments")
            args = [sys.executable, "-I", "-S", "-B", str(directory / "cloud-bootstrap.pyz"),
                    "--repository", REPOSITORY, "--catalog-file", str(directory / "bootstrap-v1.json"),
                    "--catalog-sha256", catalog_sha, "--project", str(project), "--project-action", action]
            if selection:
                args.extend(["--tag", selection[0], "--skill", selection[1]])
            result = subprocess.run(args, cwd=directory, capture_output=True, timeout=150)
            if result.returncode:
                raise ValueError(result.stderr.decode(errors="replace").strip() or f"failed {action}")
            return json.loads(result.stdout)
        yield run


def recommend(report, lock, cloud, run):
    policy = lock["update_policy"]
    for update in cloud.get("updates", []):
        name = update["name"]
        decision = {"action": "inform_update", "skill": name, "target": update}
        if policy["mode"] == "controlled":
            decision["action"] = "request_owner"
            try:
                reply = run("upgrade", update["release_tag"], name + "@" + update["version"])["lifecycle"]
                plan = reply["plan"]
                package, = plan["packages"]
                impact = {"changed_adapters": package["changed_adapters"], "rule_files": plan["rule_files"],
                          "approval_required": bool(package["changed_adapters"] and plan["rule_files"])}
                decision.update(plan=plan, plan_sha256=reply["plan_sha256"], rule_impact=impact,
                                next="Review the plan and authorize its digest before assigning Implementer")
                if impact["approval_required"]:
                    decision["next"] = ("Review project rule impact, then preview with --approve-rule-impact "
                                        "and approve that new digest before execution")
            except (ValueError, OSError, subprocess.TimeoutExpired) as error:
                decision.update(reason=str(error), next="Resolve the preview failure before seeking approval")
        elif policy["mode"] == "preauthorized":
            current = lock["skills"][name]
            transition = {"skill": name, "from_version": current["version"], "from_sha256": current["sha256"],
                          "to_version": update["version"], "to_sha256": update["sha256"],
                          "release_tag": update["release_tag"]}
            grant = next((g for g in policy["grants"] if
                          all(g[k] == v for k, v in transition.items()) and
                          g["condition"] == "clean_managed" and g["compatibility_evidence"] and g["authorization"]), None)
            decision["action"] = "request_owner"
            if grant:
                reply = run("upgrade", update["release_tag"], name + "@" + update["version"])["lifecycle"]
                plan = reply["plan"]
                package, = plan["packages"]
                if (plan["freeze"]["status"] == "CLEAR" and package["current"] == current and
                        package["target"]["sha256"] == update["sha256"] and package["status"] == "PLANNED"
                        and not (package["changed_adapters"] and plan["rule_files"])):
                    decision.update(action="delegate_upgrade", executor="Implementer",
                                    plan_sha256=reply["plan_sha256"], authorization=grant["authorization"])
        report["actions"].append(decision)


def assess(project, profile, event, offline, run, report, gaps):
    status = run("operation-status")["lifecycle"]
    local = status["local"]
    lock = local["lock"]
    report.update(operation=status["status"], local=local["status"])
    remnants = local["management_entries_to_review"]
    if status["status"] != "IDLE" or remnants:
        pending = status["pending"]
        jobs = [job for job in status["operations"] if job.get("operation_id") in pending]
        if len(pending) == len(jobs) == 1 and not remnants and re.fullmatch(
                "[0-9a-f]{64}", jobs[0].get("plan_sha256", "")):
            gaps.append("interrupted operation: inspect operation-status and confirm the recorded recovery plan")
            report["actions"].append({"action": "recover", "executor": "Implementer", "pending": pending,
                                      "operation_id": pending[0], "plan_sha256": jobs[0]["plan_sha256"]})
        else:
            gaps.append(f"Owner: inspect operation-status; pending operations={pending}, "
                        f"management entries={remnants}; establish transaction ownership before recovery")
        return {}
    if not lock:
        gaps.append("missing project lock: preview adoption and obtain Owner approval")
        return {}
    if "MISSING" in local["rules"].values():
        gaps.append("restore the declared project rule entry before dependent work")
    verified = {}
    for spec in profile["skills"]:
        name = spec["name"]
        pin = lock["skills"].get(name, {})
        row = local["skills"].get(name, {})
        if (row.get("status") == "MATCHED" and row.get("receipt") == "VERIFIED"
                and pin.get("version") == spec["version"]):
            verified[name] = pin
        else:
            gaps.append(f"{name}: required Skill does not match a verified project pin")
        for level, evidence in spec.get("evidence", {}).items():
            if (evidence.get("session") == profile.get("session") and evidence.get("result") == "PASS"
                    and (evidence.get("version") != pin.get("version") or
                         evidence.get("sha256", pin.get("sha256")) != pin.get("sha256") or
                         Path(evidence.get("path", "")).resolve() != project / ".agents/skills" / name)):
                gaps.append(f"{name}: {level} session identity differs from project baseline")
    freeze = run("freeze")["lifecycle"]
    task = next((t for t in freeze["tasks"] if t["task_id"] == profile["task_id"]), None)
    report.update(status="CHECKED", freeze=freeze["status"], policy=lock["update_policy"]["mode"])
    expect_anchor = "freeze_sha256" in profile or event in ("resume", "handover", "complete", "switch")
    if expect_anchor and not task:
        gaps.append("original task freeze missing: resume in the registered worktree")
    if event == "start" and not task:
        # The runner registers a new freeze only for an OK inventory with every lock entry MATCHED.
        obstacles = {name: row["status"] for name, row in local["skills"].items()
                     if row["status"] in ("MISSING", "DRIFT", "UNKNOWN")}
        for name in lock["skills"]:
            state = local["skills"].get(name, {}).get("status", "MISSING")
            if state != "MATCHED":
                obstacles[name] = state
        if local["status"] != "OK" or obstacles:
            gaps.append(f"freeze registration requires a clean managed baseline: local={local['status']}, "
                        f"skills={obstacles}, overlaps={local.get('overlapping_installations', [])}")
    if task:
        anchor = {key: task[key] for key in ("task_id", "contract_sha256", "baseline")}
        raw = json.dumps(anchor, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode()
        fingerprint = hashlib.sha256(raw).hexdigest()
        if expect_anchor and profile.get("freeze_sha256") != fingerprint:
            gaps.append("missing or mismatched original freeze_sha256: use the handing-off task record")
        else:
            report["freeze_sha256"] = fingerprint
        report["task_state"] = task["state"]
        if task["state"] != "ACCEPTED" and not task["baseline_matches"]:
            gaps.append("active task baseline differs from installed project lock")
        if event in ("complete", "switch") and task["state"] != "ACCEPTED":
            gaps.append("task is not ACCEPTED: retain original freeze")
    if gaps:
        return verified
    if task and task["state"] == "ACCEPTED" and event != "switch":
        report["actions"].append({"action": "stop"})
        return verified
    if freeze["status"] == "FROZEN":
        report["actions"].append({"action": "resume" if task else "retain_freeze"})
    mode = report["policy"]
    if mode == "fixed":
        report["cloud"] = {"status": "FIXED"}
    elif event in ("project", "start", "switch") and freeze["status"] == "CLEAR":
        if offline:
            cloud = {"status": "UNKNOWN", "reason": "offline"}
        else:
            try:
                cloud = run("updates")["cloud"]
            except subprocess.TimeoutExpired:
                cloud = {"status": "UNKNOWN", "reason": "network check timed out"}
        report["cloud"] = cloud
        if cloud["status"] == "UPDATES_AVAILABLE" and local["status"] == "OK":
            recommend(report, lock, cloud, run)
    if event == "start" and not task:
        report["actions"].append({"action": "register_freeze", "after": "resolve startup upgrade decisions"})
    return verified
