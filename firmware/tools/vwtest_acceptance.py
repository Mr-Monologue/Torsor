"""Build and run the original VWTEST host acceptance cases for one candidate."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from datetime import datetime


ROOT = Path(__file__).resolve().parents[2]
HOST_LOGS = Path("firmware/logs/host")
CUBEMX = Path("firmware/cubemx/Torsor_Board")
IOC = CUBEMX / "Torsor_Board.ioc"
TIM6_TEST = Path("firmware/tools/vwtest_tim6")
READOUT_INPUTS = (
    "firmware/tools/pr60_vw_readout_test.py", "firmware/tools/pr60_serial_report.py",
    "firmware/tools/pr60_vw_readout.py", "firmware/tools/pr60_handturn_test.py",
    "firmware/tools/pr60_handturn.py",
    "firmware/artifacts/PR60-vwtest-release-20261202-215746/HOST_READOUT_EXAMPLE.txt",
)
CASES = (
    ("vbus-obs", Path("firmware/tools/vbus_obs_test.c"), ()),
    ("encoder-obs", Path("firmware/tools/encoder_obs_test.c"), ()),
    ("app-and-independent", HOST_LOGS / "PR60-vwtest-215746/vw_host_review.c", ()),
    ("transitions", HOST_LOGS / "PR60-vwtest-221604/vw_transition_review.c", ()),
    ("shutdown", HOST_LOGS / "PR60-vwtest-223601/vw_shutdown_review.c", ("-Wl,--wrap=Board_Pwm_SetDutyUVW",)),
    ("phase-sweep", HOST_LOGS / "PR60-vwtest-225023/phase_sweep.c", ()),
    ("production-default", Path("firmware/tools/vwtest_default_test.c"), ()),
    ("hard-cutoff", Path("firmware/tools/vwtest_deadline_test.c"),
     ("-Wl,--wrap=Board_Pwm_SetDutyUVW", "-Wl,--wrap=Board_Pwm_ClearMoe")),
    ("no-deadline", Path("firmware/tools/vwtest_no_deadline_test.c"),
     ("-DBOARD_DEADLINE_UNCONFIGURED",)),
    ("tim6-adapter", TIM6_TEST / "adapter_test.c", ()),
)
# Pin the original reproductions. A checkout may change only their line endings.
ORIGINAL_CASE_DIGESTS = {
    HOST_LOGS / "PR60-vwtest-215746/vw_host_review.c": "d88ba10e32e304dbc3e15d9e07b387539be70c5ca6c3fe0784805a6d272eb592",
    HOST_LOGS / "PR60-vwtest-221604/vw_transition_review.c": "11367a2b5edafacb84f1158aac00a645cea7ee3a57dc3fdd380f9efd90992c15",
    HOST_LOGS / "PR60-vwtest-223601/vw_shutdown_review.c": "ac66ce7907307bd65d6f583c278d12124e9298dc06b6245dda315c78af153ba4",
    HOST_LOGS / "PR60-vwtest-225023/phase_sweep.c": "433a4643e131bdeb9c0626af957d746aba82f72cf41e2092f397bfe798876710",
    Path("firmware/tools/vwtest_deadline_test.c"): "dca683d01417ec3b6aea4fc4f6ab6e82888c4e30a762089357f28512e4623071",
}
SOURCES = (
    "firmware/app/app_openloop_drag.c", "firmware/app/app_oc_snapshot.c",
    "firmware/app/app_vw_probe.c", "firmware/board/board_current.c",
    "firmware/board/board_console.c", "firmware/board/board_uart_rx.c",
    "firmware/board/board_deadline.c", "firmware/board/board_vbus.c",
    "firmware/board/board_encoder.c",
    "firmware/foc/foc_openloop.c", "firmware/foc/foc_svpwm.c",
)
FLAGS = (
    "-std=c11", "-Wall", "-Wextra", "-O0", "-DAPP_OPENLOOP_TEST",
    "-DAPP_OC_SNAP_TEST", "-DBOARD_CONSOLE_TEST", "-DBOARD_UART_RX_HOST_TEST",
    "-DBOARD_CURRENT_HOST_TEST", "-DBOARD_VBUS_HOST_TEST",
    "-DBOARD_ENCODER_HOST_TEST",
    "-Ifirmware/tools", "-Ifirmware/app",
    "-Ifirmware/board", "-Ifirmware/foc",
)


def file_hash(path):
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def check_timer_resources(ioc_text, source_texts):
    """Check explicit timer clock enables in the hand-written sources of this candidate."""
    configured = set(re.findall(r"^Mcu\.IP\d+=(TIM\d+)[ \t]*$", ioc_text, re.MULTILINE))
    undeclared = {}
    for name, contents in source_texts.items():
        code = re.sub(r"/\*.*?\*/|//[^\n]*", " ", contents, flags=re.DOTALL)
        used = set(re.findall(r"\b__HAL_RCC_(TIM\d+)_CLK_ENABLE\s*\(", code))
        if used - configured:
            undeclared[name] = sorted(used - configured)
    return {"ioc": IOC.as_posix(), "configured_timers": sorted(configured),
            "undeclared_timer_clocks": undeclared, "passed": not undeclared}


def timer_sources():
    return sorted(p for folder in ("app", "board", "foc")
                  for p in (ROOT / "firmware" / folder).glob("*.c"))


def identify_inputs(artifact):
    case_paths = {name for _, name, _ in CASES}
    for name, expected in ORIGINAL_CASE_DIGESTS.items():
        contents = (ROOT / name).read_bytes().replace(b"\r\n", b"\n")
        if name not in case_paths or hashlib.sha256(contents).hexdigest() != expected:
            raise ValueError(f"original acceptance case missing from suite or modified: {name}")
    inputs = {ROOT / name for name in SOURCES}
    inputs.update(timer_sources())
    inputs.update((ROOT / IOC, ROOT / CUBEMX / "Src/stm32g4xx_it.c"))
    inputs.update(ROOT / CUBEMX / p for p in ("Src/tim.c", "Inc/tim.h", "Src/main.c",
                  "Inc/stm32g4xx_hal_conf.h", "Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim.c"))
    inputs.add(ROOT / TIM6_TEST / "tim.h")
    inputs.update(ROOT / name for name in READOUT_INPUTS)
    inputs.update(ROOT / name for _, name, _ in CASES)
    inputs.update([Path(__file__).resolve(), ROOT / "firmware/tools/app_openloop_cmd_test.c"])
    for folder in ("app", "board", "foc", "tools"):
        inputs.update((ROOT / "firmware" / folder).glob("*.h"))
    return {
        "host_sources": {p.relative_to(ROOT).as_posix(): file_hash(p) for p in sorted(inputs)},
        "artifacts": {name: file_hash(artifact / name) for name in ("Torsor_Board.hex", "Torsor_Board.elf")},
    }


def run_case(case, gcc, env, build_dir, log_dir):
    name, case_source, extra_flags = case
    exe = build_dir / (name + ".exe")
    if name == "tim6-adapter":
        command = [gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                   "-I" + TIM6_TEST.as_posix(), "-Ifirmware/board", str(case_source),
                   "firmware/board/board_deadline.c", "-o", str(exe)]
    else:
        command = [gcc, *FLAGS, *extra_flags, str(case_source), *SOURCES, "-lm", "-o", str(exe)]
    record = {"command": command, "compile_exit": None, "test_exit": None}
    with (log_dir / (name + ".txt")).open("wb") as log:
        try:
            compile_run = subprocess.run(command, cwd=ROOT, env=env, stdout=log,
                                         stderr=subprocess.STDOUT, timeout=120)
            record["compile_exit"] = compile_run.returncode
            if compile_run.returncode == 0:
                test = subprocess.run([str(exe)], cwd=ROOT, env=env, stdout=log,
                                      stderr=subprocess.STDOUT, timeout=60)
                record["test_exit"] = test.returncode
        except (OSError, subprocess.TimeoutExpired) as exc:
            record["error"] = str(exc)
            log.write((str(exc) + "\n").encode("utf-8"))
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifact", type=Path, help="Release directory containing Torsor_Board.hex and .elf")
    parser.add_argument("--gcc", help="GNU host compiler (default: project MinGW, or gcc on PATH)")
    parser.add_argument("--compare", type=Path, help="require the same inputs as a passing Cursor result.json")
    args = parser.parse_args()
    artifact = args.artifact.resolve()
    project_gcc = Path("G:/QT/Tools/mingw1310_64/bin/gcc.exe")
    gcc = shutil.which(args.gcc or (str(project_gcc) if project_gcc.is_file() else "gcc"))
    if not gcc:
        parser.error("GNU host compiler unavailable; supply --gcc")
    env = os.environ.copy()
    env["PATH"] = str(Path(gcc).resolve().parent) + os.pathsep + env.get("PATH", "")

    parent = ROOT / HOST_LOGS / "PR60-vwtest-acceptance"
    parent.mkdir(parents=True, exist_ok=True)
    prefix = datetime.now().strftime("%Y%m%d-%H%M%S-")
    log_dir = Path(tempfile.mkdtemp(prefix=prefix, dir=parent))
    print(f"Evidence: {log_dir}", flush=True)
    result = {"artifact_dir": str(artifact), "cases": {}, "host_pass": False}
    try:
        result["inputs"] = identify_inputs(artifact)
        source_texts = {p.relative_to(ROOT).as_posix(): p.read_text(encoding="utf-8-sig")
                        for p in timer_sources()}
        timer_check = check_timer_resources((ROOT / IOC).read_text(encoding="utf-8-sig"), source_texts)
        result["timer_resources"] = timer_check
        print("CubeMX timer resources:", json.dumps(timer_check, ensure_ascii=False), flush=True)
        result["head"] = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        result["compiler"] = subprocess.check_output([gcc, "--version"], env=env, text=True).splitlines()[0]
        if args.compare:
            previous = json.loads(args.compare.read_text(encoding="utf-8"))
            if not (previous.get("host_pass") and previous.get("timer_resources", {}).get("passed")
                    and previous.get("inputs") == result["inputs"]
                    and previous.get("head") == result["head"] and previous.get("compiler") == result["compiler"]):
                raise ValueError("reference did not pass, or candidate inputs, HEAD or compiler differ")
            result["compared_with"] = str(args.compare.resolve())
        with zipfile.ZipFile(log_dir / "host-sources.zip", "w", compression=zipfile.ZIP_DEFLATED) as snapshot:
            for name, digest in result["inputs"]["host_sources"].items():
                content = (ROOT / name).read_bytes()
                if hashlib.sha256(content).hexdigest().upper() != digest:
                    raise ValueError(f"input changed while archiving: {name}")
                snapshot.writestr(name, content)
        with tempfile.TemporaryDirectory(prefix="pr60-vwtest-") as build:
            for case in CASES:
                record = run_case(case, gcc, env, Path(build), log_dir)
                result["cases"][case[0]] = record
                print(f"{case[0]}  compile={record['compile_exit']}  test={record['test_exit']}", flush=True)
        command = [sys.executable, "-B", "-m", "unittest", "discover",
                   "-s", "firmware/tools", "-p", "pr60_*_test.py"]
        with (log_dir / "serial-readout.txt").open("wb") as log:
            readout = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=60)
        result["cases"]["serial-readout"] = {"command": command, "test_exit": readout.returncode}
        print(f"serial-readout  test={readout.returncode}", flush=True)
        result["same_inputs_at_end"] = identify_inputs(artifact) == result["inputs"]
        result["host_pass"] = (
            result["same_inputs_at_end"]
            and result.get("timer_resources", {}).get("passed")
            and all(record["test_exit"] == 0 for record in result["cases"].values())
        )
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        result["error"] = str(exc)
        print(exc, file=sys.stderr)
    (log_dir / "result.json").write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("HOST PASS" if result["host_pass"] else "DEVELOPMENT")
    if not result.get("timer_resources", {}).get("passed"):
        print("DEVELOPMENT: CubeMX timer resource check did not pass")
    return 0 if result["host_pass"] else 1


if __name__ == "__main__":
    sys.exit(main())
