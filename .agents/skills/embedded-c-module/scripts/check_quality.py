"""Read-only scoped checks for user-maintained C code (Python 3.11+)."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


class Incomplete(Exception):
    """A required input or capability is unavailable."""


def sources(root, inputs, excludes):
    def local(value):
        path = (root / value).resolve()
        if not path.is_relative_to(root):
            raise ValueError(f"outside project: {value}")
        return path

    excluded = [local(value) for value in excludes]
    found = set()

    def allowed(path):
        return (not path.is_symlink() and path.resolve() == path
                and not any(path.is_relative_to(x) for x in excluded))

    def visit(path):
        if not allowed(path):
            return
        if path.is_dir():
            for child in path.iterdir():
                visit(child)
        elif path.suffix.lower() in (".c", ".h") and path.is_file():
            found.add(path)

    for value in inputs:
        path = local(value)
        if not path.exists():
            raise Incomplete(f"missing input: {value}")
        visit(path)
    if not found:
        raise Incomplete("empty C/H scope")
    return sorted(found)


def command(argv, **kwargs):
    print("argv", json.dumps(list(map(str, argv)), ensure_ascii=False), flush=True)
    return subprocess.run(argv, capture_output=True, **kwargs)


def config_for(path, root):
    for directory in path.parents:
        for name in (".clang-format", "_clang-format"):
            candidate = directory / name
            if candidate.is_file():
                return candidate
        if directory == root:
            break
    return None


def formatting(tool, root, files):
    errors = []
    incomplete = []
    for path in files:
        config = config_for(path, root)
        if not config:
            incomplete.append(f"{path}:1 FORMAT_CONFIG: no covering project config")
            continue
        print(f"{path}: config={config} (project policy)")
        # stdin checks the explicit file even when a .clang-format-ignore is present.
        args = [tool, "--style=file", f"--assume-filename={path}"]
        style = command([*args, "--dump-config"], input=b"")
        if style.returncode:
            errors.append(style.stderr.decode(errors="replace"))
            continue
        for line in style.stdout.splitlines():
            if line.startswith((b"IndentWidth:", b"UseTab:", b"ColumnLimit:", b"BreakBeforeBraces:")):
                print(line.decode().strip())
        if re.search(rb"(?m)^DisableFormat:\s*true\b", style.stdout):
            incomplete.append(f"{path}:1 FORMAT_DISABLED in effective config")
            continue
        result = command([*args, "--dry-run", "--Werror"], input=path.read_bytes())
        if result.returncode:
            errors.append(f"{path}: FORMAT\n{result.stderr.decode(errors='replace')}")
    if incomplete:
        message = "\n".join(incomplete)
        if not errors:
            raise Incomplete(message)
        errors.append("NOT RUN: " + message)
    return errors


def content(node, xpath):
    return " ".join("".join(part.itertext()).strip() for part in node.findall(xpath)).strip()


def check_member(member):
    kind = member.get("kind")
    if kind not in {"function", "define", "typedef", "enum", "variable"}:
        return []
    if member.get("static") == "yes" and kind == "function":
        # Header-only inline functions can be public APIs.
        if member.get("inline") != "yes":
            return []
    errors = []
    brief = content(member, "briefdescription")
    if not brief and (kind == "function" or not content(member, "detaileddescription")):
        errors.append("DOC_PUBLIC: missing description")
    if kind == "function":
        params = {p.text for p in member.findall("param/declname")}
        for param in member.findall("param"):
            if not param.findtext("declname") and content(param, "type") not in {"void", "..."}:
                errors.append("DOC_PARAM: unnamed parameter requires a documented declaration")
        documented = {p.text for p in member.findall('.//parameterlist[@kind="param"]//parametername')}
        for item in member.findall('.//parameterlist[@kind="param"]/parameteritem'):
            if not content(item, "parameterdescription"):
                errors.append("DOC_PARAM: empty parameter description")
        if params != documented:
            errors.append(f"DOC_PARAM: missing={sorted(params-documented)} extra={sorted(documented-params)}")
        if content(member, "type").split()[-1:] != ["void"] and not (
                content(member, './/simplesect[@kind="return"]')
                or content(member, './/parameterlist[@kind="retval"]/parameteritem/parameterdescription')):
            errors.append("DOC_RETURN: missing return description")
    return errors


def file_header(path):
    # Inspect only leading comments, leaving C declarations to Doxygen.
    text = path.read_text(encoding="utf-8-sig")
    leading = re.match(r"(?:\s+|//[^\n]*|/\*[\s\S]*?\*/)*", text).group()
    for block in re.findall(r"/\*\*([\s\S]*?)\*/", leading):
        if re.search(r"(?:^|\s)@file\b", block) and re.search(r"(?:^|\s)@brief[ \t]+\S", block):
            return True
    return False


def project_options(path):
    if not path:
        return ""
    # Import parsing settings only. Never execute a project's filters or inherit output paths.
    supported = {"PREDEFINED", "MACRO_EXPANSION", "EXPAND_ONLY_PREDEF", "EXPAND_AS_DEFINED",
                 "ENABLE_PREPROCESSING"}
    options = []
    for line in path.read_text(encoding="utf-8-sig").replace(chr(92) + "\n", " ").splitlines():
        if line.lstrip().startswith("@INCLUDE"):
            raise Incomplete(f"{path}: included Doxyfiles require a flattened parsing profile")
        key = re.match(r"^\s*(\w+)\s*\+?=", line)
        if key and key[1] in supported:
            options.append(line)
    print("Doxyfile parsing settings", path, options)
    return "\n".join(options)


def documentation(tool, root, files, doxyfile):
    options = project_options(doxyfile)
    errors = []
    with tempfile.TemporaryDirectory(prefix="embedded-c-doc-") as tmp:
        work = Path(tmp).resolve()
        scope = work / "src"
        originals = {}
        for path in files:
            copy = scope / path.relative_to(root)
            copy.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, copy)
            originals[copy] = path
            if not file_header(copy):
                errors.append(f"{path}:1 DOC_FILE: missing leading @file/@brief block")
        cfg = work / "Doxyfile"
        cfg.write_text(options + """
INPUT = src
RECURSIVE = YES
FILE_PATTERNS = *.h *.c *.H *.C
FULL_PATH_NAMES = YES
STRIP_FROM_PATH =
OUTPUT_DIRECTORY = out
GENERATE_HTML = NO
GENERATE_LATEX = NO
GENERATE_XML = YES
XML_PROGRAMLISTING = NO
EXTRACT_ALL = YES
EXTRACT_STATIC = NO
OPTIMIZE_OUTPUT_FOR_C = YES
SEARCH_INCLUDES = NO
WARNINGS = YES
WARN_IF_DOC_ERROR = YES
WARN_IF_INCOMPLETE_DOC = YES
HAVE_DOT = NO
QUIET = YES
""", encoding="utf-8")
        print("cwd", work)
        result = command([tool, cfg], cwd=work)
        diagnostics = result.stderr.decode("utf-8", errors="replace").strip()
        if result.returncode or diagnostics:
            errors.append(f"DOXYGEN ({result.returncode}): " + diagnostics.replace(str(scope), str(root))
                          .replace(scope.as_posix(), root.as_posix()))
        xml = work / "out/xml"
        if not (xml / "index.xml").is_file():
            raise Incomplete("Doxygen did not generate XML: " + diagnostics)
        seen = set()
        for item in ET.parse(xml / "index.xml").findall("compound"):
            compound = ET.parse(xml / (item.get("refid") + ".xml")).find("compounddef")
            for node in [compound, *compound.findall("sectiondef/memberdef")]:
                loc = node.find("location")
                if loc is None:
                    continue
                path = originals.get((work / loc.get("file", "")).resolve())
                if path is None:
                    continue
                kind = node.get("kind")
                if kind == "file":
                    seen.add(path)
                    if not content(node, "briefdescription"):
                        errors.append(f"{path}:1 DOC_FILE: Doxygen did not associate a brief with the file")
                    continue
                if path.suffix.lower() != ".h":
                    continue
                if kind in {"struct", "union"}:
                    findings = [] if content(node, "briefdescription") or content(node, "detaileddescription") else [
                        "DOC_TYPE: missing public type description"]
                elif compound.get("kind") in {"struct", "union"} and kind == "variable":
                    # Physical meaning and constraints of fields require semantic review.
                    continue
                else:
                    findings = check_member(node)
                for finding in findings:
                    name = node.findtext("name") or node.findtext("compoundname")
                    errors.append(f"{path}:{loc.get('line', 1)} {name} {finding}")
        if missing := set(files) - seen:
            errors.append(f"DOC_SCOPE: missing XML file entries: {sorted(map(str, missing))}")
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("docs", "format"))
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--input", action="append", required=True)
    parser.add_argument("--exclude", action="append", default=[])
    parser.add_argument("--tool", help="Executable path or command name")
    parser.add_argument("--doxyfile", type=Path, help="Project parsing options, relative to root")
    args = parser.parse_args()
    if args.doxyfile and args.mode != "docs":
        parser.error("--doxyfile applies only to docs")
    root = args.root.resolve()
    print("root", root, "inputs", args.input, "exclusions", args.exclude)
    print("Review separately: build variants, API visibility, member semantics, units, naming, "
          "disabled formatting regions, ABI and runtime behavior.")
    try:
        files = sources(root, args.input, args.exclude)
        print("files", *files, sep="\n")
        name = args.tool or ("doxygen" if args.mode == "docs" else "clang-format")
        tool = shutil.which(name)
        if not tool:
            raise Incomplete(f"tool unavailable: {name}")
        tool = str(Path(tool).resolve())
        version = command([tool, "--version"])
        if version.returncode:
            raise Incomplete(f"version check failed: {tool}")
        print(version.stdout.decode(errors="replace").strip())
        if args.mode == "docs":
            cfg = root / args.doxyfile if args.doxyfile else None
            errors = documentation(tool, root, files, cfg)
        else:
            errors = formatting(tool, root, files)
    except Incomplete as error:
        print("NOT RUN:", error)
        return 2
    except (OSError, ValueError, ET.ParseError) as error:
        print("FAIL:", error)
        return 1
    for error in errors:
        print(error)
    print("FAIL" if errors else "PASS")
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
