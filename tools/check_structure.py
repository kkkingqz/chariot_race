#!/usr/bin/env python3
"""P0 structural guard: declared target headers, local Markdown file links and contract schemas.

This checks direct textual includes in core and public headers, not transitive
C++ macro imports, semantic data access, build graph or a general DSL.
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
manifest = json.loads((ROOT / "module_manifest.json").read_text(encoding="utf-8"))
policy = manifest["dependencyPolicy"]
prefix = policy["allowedPublicIncludePrefix"]
system_headers = set(policy["allowedSystemHeaders"])
include_pattern = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)
include_directive = re.compile(r'^\s*#\s*include\b', re.MULTILINE)
link_pattern = re.compile(r'\]\(([^)]+)\)')
errors = []
checked = 0
core_files = sorted((ROOT / "include/chariot/race").rglob("*")) + sorted((ROOT / "src/core").rglob("*"))
for path in core_files:
    if path.suffix not in {".cpp", ".hpp", ".h", ".cc"}:
        continue
    content = path.read_text(encoding="utf-8")
    directives = include_directive.findall(content)
    includes = include_pattern.findall(content)
    if len(directives) != len(includes):
        errors.append(f"{path.relative_to(ROOT)}: unsupported include directive")
    for delimiter, name in includes:
        checked += 1
        if delimiter == '"':
            local = ROOT / "include" / name
            ok = name.startswith(prefix) and local.is_file() and local.resolve().is_relative_to(ROOT / "include/chariot/race")
        else:
            ok = name in system_headers
        if not ok:
            errors.append(f"{path.relative_to(ROOT)}: undeclared include {name}")
# Presentation targets (ADR-0005). Core never sees them: their public prefixes
# (chariot/presentation/, chariot/presentation_jsonl/) are outside the core
# prefix above, so a core include of either already fails.
presentation = manifest.get("presentation", {})
include_roots = [ROOT / root for root in presentation.get("includeRoots", ["include"])]
for target in presentation.get("targets", []):
    prefixes = tuple(target["allowedIncludePrefixes"])
    target_headers = system_headers | set(target.get("extraSystemHeaders", []))
    for root in target["roots"]:
        for path in sorted((ROOT / root).rglob("*")):
            if path.suffix not in {".cpp", ".hpp", ".h", ".cc"}:
                continue
            content = path.read_text(encoding="utf-8")
            if len(include_directive.findall(content)) != len(include_pattern.findall(content)):
                errors.append(f"{path.relative_to(ROOT)}: unsupported include directive")
            for delimiter, name in include_pattern.findall(content):
                checked += 1
                if delimiter == '"':
                    ok = name.startswith(prefixes) and any((base / name).is_file() for base in include_roots)
                else:
                    ok = name in target_headers
                if not ok:
                    errors.append(f"{path.relative_to(ROOT)}: undeclared include {name} for {target['target']}")
# Viewer packages (ADR-0006): declared dependencies only, and no dart:io or
# Flutter in libraries that must stay pure Dart. The painter package must not
# reach protocol or prepare code (ADR-0005 p.5).
def pubspec_dependencies(path):
    names, inside = [], False
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if not line.startswith(" "):
            inside = line.rstrip() == "dependencies:"
            continue
        if inside and line.startswith("  ") and not line.startswith("   ") and ":" in line:
            names.append(line.strip().split(":", 1)[0])
    return names
viewer = presentation.get("viewer", {})
units = [("packages", name, policy) for name, policy in viewer.get("packages", {}).items()]
units += [("apps", name, policy) for name, policy in viewer.get("apps", {}).items()]
for kind, package, policy in units:
    package_root = ROOT / viewer["path"] / kind / package
    pubspec = package_root / "pubspec.yaml"
    if not pubspec.is_file():
        errors.append(f"viewer: missing {pubspec.relative_to(ROOT)}")
        continue
    for name in pubspec_dependencies(pubspec):
        if name not in policy["allowedDependencies"]:
            errors.append(f"{pubspec.relative_to(ROOT)}: undeclared dependency {name}")
    if policy.get("pureDartLib"):
        for source in sorted((package_root / "lib").rglob("*.dart")):
            text = source.read_text(encoding="utf-8")
            for banned in ("dart:io", "dart:ui", "package:flutter/"):
                if f"'{banned}" in text or f'"{banned}' in text:
                    errors.append(f"{source.relative_to(ROOT)}: pure Dart library imports {banned}")
painter = viewer.get("painter")
if painter:
    # Apply may see PreparedFrame and Flutter only (ADR-0005 p.5): every
    # import is checked against an allowlist, and a relative import must stay
    # inside the painter directory, so a path through app files cannot
    # bring the protocol or Prepare back in.
    painter_root = (ROOT / painter["root"]).resolve()
    # A whole directive up to ";", so conditional imports
    # (import 'a.dart' if (dart.library.io) 'b.dart';) give every URI.
    directive = re.compile(r"""^\s*(?:import|export|part)\b[^;]*;""", re.MULTILINE)
    uri = re.compile(r"""['"]([^'"]+)['"]""")
    for source in sorted(painter_root.rglob("*.dart")):
        text = source.read_text(encoding="utf-8")
        where = source.relative_to(ROOT.resolve())
        targets = [target for statement in directive.findall(text) for target in uri.findall(statement)]
        for target in targets:
            if any(target.startswith(banned) for banned in painter["forbiddenImports"]):
                errors.append(f"{where}: painter imports {target} (ADR-0005 p.5)")
            elif ":" in target:
                if not any(target.startswith(allowed) for allowed in painter["allowedImports"]):
                    errors.append(f"{where}: painter import {target} is not on the allowlist (ADR-0005 p.5)")
            else:
                resolved = (source.parent / target).resolve()
                if painter_root not in resolved.parents:
                    errors.append(f"{where}: painter imports {target} from outside {painter['root']} (ADR-0005 p.5)")
for decision in presentation.get("decisions", []):
    if not (ROOT / decision).is_file():
        errors.append(f"manifest: missing presentation decision {decision}")
for schema in sorted((ROOT / "docs/contracts/schemas").glob("*.json")):
    try:
        json.loads(schema.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        errors.append(f"{schema.relative_to(ROOT)}: invalid JSON ({error})")
docs = sorted(ROOT.glob("*.md"))
for directory in ("docs", "fixtures", "adapters", "viewer"):
    docs.extend(sorted((ROOT / directory).rglob("*.md")))
for path in docs:
    if "reference" in path.parts and path.name != "README.md":
        continue  # Archive snapshots may mention old/external paths.
    for target in link_pattern.findall(path.read_text(encoding="utf-8")):
        if target.startswith(("#", "http:", "https:", "mailto:")):
            continue
        target = target.split("#", 1)[0]
        if not (path.parent / target).is_file():
            errors.append(f"{path.relative_to(ROOT)}: missing linked file {target}")
for target in manifest["evidence"].values():
    if not (ROOT / target).is_file():
        errors.append(f"manifest: missing evidence path {target}")
if errors:
    raise SystemExit("\n".join(errors))
print(f"Structure guard passed: {checked} direct core/presentation includes and local document/evidence links.")
