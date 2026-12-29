#!/usr/bin/env python3
"""Validate the native solution and project registries specified in AGENTS.md."""

from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CONFIGURATIONS = ("Debug|x64", "Release|x64")
MSBUILD = "{http://schemas.microsoft.com/developer/msbuild/2003}"
SOURCE_KINDS = {"ClCompile", "ClInclude", "FXCompile"}
SOURCE_SUFFIXES = {".cpp", ".h", ".hlsl"}
IGNORED_DIRECTORIES = {".git", ".vs", "x64", "CompiledShader"}
FILE_EXCEPTIONS = {"pch.h", "pch.cpp", "framework.h", "targetver.h", "Resource.h"}
DEFAULT_FILTERS = {"Source Files", "Header Files", "Resource Files"}
ALLOWED_DIFFERENCES = {
  ("Property", "UseDebugLibraries"), ("Property", "WholeProgramOptimization"), ("Property", "LinkIncremental"),
  ("ClCompile", "Optimization"), ("ClCompile", "RuntimeLibrary"), ("ClCompile", "FunctionLevelLinking"),
  ("ClCompile", "IntrinsicFunctions"), ("ClCompile", "WholeProgramOptimization"),
  ("Link", "EnableCOMDATFolding"), ("Link", "OptimizeReferences"), ("Link", "LinkTimeCodeGeneration"),
  ("Lib", "LinkTimeCodeGeneration"),
}
REQUIRED_SETTINGS = {
  ("Property", "PlatformToolset"): "v145",
  ("Property", "CharacterSet"): "Unicode",
  ("ClCompile", "LanguageStandard"): "stdcpp23",
  ("ClCompile", "ConformanceMode"): "true",
  ("ClCompile", "WarningLevel"): "Level4",
  ("ClCompile", "TreatWarningAsError"): "true",
  ("ClCompile", "FloatingPointModel"): "Precise",
  ("ClCompile", "EnableEnhancedInstructionSet"): "AdvancedVectorExtensions2",
}
WINDOWS_MACROS = {"NOMINMAX", "WIN32_LEAN_AND_MEAN", "NOMCX", "NOSERVICE", "NOHELP"}
BANNED_SPELLINGS = ("colour", "initialise", "serialise", "normalise", "quantise", "synchronise",
          "behaviour", "neighbour", "centre", "grey", "cancelled")
NON_CODE = re.compile(
  r'//[^\n]*|/\*.*?\*/|R"(?P<delimiter>[^\s()\\]{0,16})\(.*?\)(?P=delimiter)"|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
  re.DOTALL,
)


def tag(element: ET.Element) -> str:
  return element.tag.removeprefix(MSBUILD)


def relative(path: Path) -> str:
  return path.relative_to(ROOT).as_posix()


def configuration_matches(condition: str | None, configuration: str) -> bool:
  if condition is None:
    return True
  name, platform = configuration.split("|")
  actual = condition.replace("$(Configuration)", name).replace("$(Platform)", platform)
  match = re.fullmatch(r"\s*'([^']*)'\s*==\s*'([^']*)'\s*", actual)
  if not match or "$(" in actual:
    raise ValueError(f"Unsupported project configuration condition: {condition}")
  return match.group(1) == match.group(2)


def split_list(value: str) -> list[str]:
  return [entry.strip() for entry in value.split(";") if entry.strip() and not entry.strip().startswith("%(")]


class Project:
  def __init__(self, path: Path):
    self.path = path
    self.directory = path.parent
    self.name = path.stem
    self.xml = ET.parse(path).getroot()

  @staticmethod
  def source_items(xml: ET.Element) -> list[tuple[str, str, ET.Element]]:
    return [
      (tag(item), item.attrib["Include"].replace("\\", "/"), item)
      for group in xml.findall(f"{MSBUILD}ItemGroup")
      for item in group
      if tag(item) in SOURCE_KINDS and "Include" in item.attrib
    ]

  def sources(self) -> list[Path]:
    return [self.directory / name for _, name, _ in self.source_items(self.xml)]

  def settings(self, configuration: str) -> dict[tuple[str, str], str]:
    result = {}
    for group in self.xml:
      kind = tag(group)
      if kind not in {"PropertyGroup", "ItemDefinitionGroup"} or not configuration_matches(group.get("Condition"), configuration):
        continue
      if kind == "PropertyGroup":
        for setting in group:
          if configuration_matches(setting.get("Condition"), configuration):
            result["Property", tag(setting)] = (setting.text or "").strip()
      else:
        for tool in group:
          if configuration_matches(tool.get("Condition"), configuration):
            for setting in tool:
              if configuration_matches(setting.get("Condition"), configuration):
                result[tag(tool), tag(setting)] = (setting.text or "").strip()
    return result


def load_projects() -> list[Project]:
  solutions = sorted(ROOT.glob("*.slnx")) + sorted(ROOT.glob("*.sln"))
  if len(solutions) != 1 or solutions[0].suffix != ".slnx":
    raise ValueError("Exactly one root .slnx solution is required.")
  solution = ET.parse(solutions[0]).getroot()
  platforms = {item.attrib["Name"] for item in solution.findall("./Configurations/Platform")}
  # Visual Studio may omit its default Debug and Release build types when saving a .slnx.
  build_types = {item.attrib["Name"] for item in solution.findall("./Configurations/BuildType")} or {"Debug", "Release"}
  if platforms != {"x64"} or build_types != {"Debug", "Release"}:
    raise ValueError("The solution must list exactly Debug, Release and x64.")

  paths = [(ROOT / item.attrib["Path"].replace("\\", "/")).resolve() for item in solution.iter("Project")]
  if not paths or len(paths) != len(set(paths)):
    raise ValueError("The solution must contain unique project paths.")
  for path in paths:
    if not path.is_relative_to(ROOT) or path.suffix != ".vcxproj" or not path.is_file():
      raise ValueError(f"Invalid native project path: {path}")
  actual = {
    path.resolve() for path in ROOT.rglob("*.vcxproj")
    if not any(part in IGNORED_DIRECTORIES for part in path.relative_to(ROOT).parts)
  }
  if actual != set(paths):
    raise ValueError("The root solution must register all native .vcxproj files exactly once.")
  return [Project(path) for path in paths]


def check_settings(project: Project, errors: list[str]) -> None:
  def report(message: str) -> None:
    errors.append(f"{relative(project.path)}: {message}")

  supported = {item.get("Include") for item in project.xml.findall(f".//{MSBUILD}ProjectConfiguration")}
  if supported != set(CONFIGURATIONS):
    report("Project configurations must be Debug|x64 and Release|x64.")

  by_configuration = [project.settings(configuration) for configuration in CONFIGURATIONS]
  for configuration, settings in zip(CONFIGURATIONS, by_configuration):
    for key, expected in REQUIRED_SETTINGS.items():
      if settings.get(key) != expected:
        report(f"{configuration}: {key[1]} must be {expected}.")
    if not settings.get(("Property", "OutDir"), "").startswith("$(SolutionDir)"):
      report(f"{configuration}: OutDir must be anchored on $(SolutionDir).")
    definitions = split_list(settings.get(("ClCompile", "PreprocessorDefinitions"), ""))
    if {definition.split("=", 1)[0] for definition in definitions} & WINDOWS_MACROS:
      report(f"{configuration}: Windows macro definitions belong in the Windows header owner.")

  debug, release = by_configuration
  for key in sorted(debug.keys() | release.keys()):
    if key in ALLOWED_DIFFERENCES:
      continue
    debug_value, release_value = debug.get(key), release.get(key)
    if key == ("ClCompile", "PreprocessorDefinitions"):
      debug_value = sorted(set(split_list(debug_value or "")) - {"_DEBUG"})
      release_value = sorted(set(split_list(release_value or "")) - {"NDEBUG"})
    if debug_value != release_value:
      report(f"Debug and Release differ in {key[0]}.{key[1]}.")


def check_registration(project: Project, errors: list[str]) -> None:
  def report(message: str) -> None:
    errors.append(f"{relative(project.path)}: {message}")

  registered = [(kind, name) for kind, name, _ in project.source_items(project.xml)]
  if len(registered) != len(set(registered)):
    report("Duplicate source registrations in .vcxproj.")
  filters_file = project.path.with_suffix(".vcxproj.filters")
  if not filters_file.is_file():
    report("Missing .vcxproj.filters file.")
    return
  filters = ET.parse(filters_file).getroot()
  filter_items = project.source_items(filters)
  filtered = [(kind, name) for kind, name, _ in filter_items]
  if sorted(registered) != sorted(filtered):
    report("The .vcxproj and .vcxproj.filters source registrations differ.")

  filter_names = {item.get("Include") for item in filters.findall(f".//{MSBUILD}Filter") if "Include" in item.attrib}
  if filter_names & DEFAULT_FILTERS:
    report("Use functional Visual Studio filters instead of the default file-kind filters.")
  assignments = {}
  for _, name, item in filter_items:
    group = item.findtext(f"{MSBUILD}Filter")
    if group not in filter_names:
      report(f"{name} must be assigned to a declared functional filter.")
    assignments[name] = group
  for name in assignments:
    if name.endswith(".cpp"):
      header = name[:-4] + ".h"
      if header in assignments and assignments[header] != assignments[name]:
        report(f"{name} and {header} must use the same filter.")

  expected_names = set()
  for path in project.directory.rglob("*"):
    local = path.relative_to(project.directory)
    if any(part in IGNORED_DIRECTORIES for part in local.parts):
      continue
    if path.is_file() and path.suffix in SOURCE_SUFFIXES:
      expected_names.add(local.as_posix())
      if path.suffix in {".cpp", ".h"} and len(local.parts) != 1:
        report(f"C++ source must be directly in the project directory: {local}.")
      if path.suffix == ".hlsl" and (local.parent != Path("Shader") or not re.fullmatch(r"[A-Z][A-Za-z0-9]*(VS|PS)\.hlsl", path.name)):
        report(f"Shader must be a named VS or PS file under Shader/: {local}.")
      if path.suffix in {".cpp", ".h"} and path.name not in FILE_EXCEPTIONS and not re.fullmatch(r"[A-Z][A-Za-z0-9]*\.(h|cpp)", path.name):
        report(f"Source filenames must be PascalCase: {local}.")

  registered_names = {name for _, name in registered}
  if expected_names != registered_names:
    report(f"Source registration differs from disk. Missing: {sorted(expected_names - registered_names)}; extra: {sorted(registered_names - expected_names)}.")


def check_names(project: Project, errors: list[str]) -> None:
  for path in project.sources():
    if not path.is_file() or path.suffix not in SOURCE_SUFFIXES or path.name == "Resource.h":
      continue
    text = path.read_text(encoding="utf-8-sig")
    text = NON_CODE.sub(lambda match: re.sub(r"[^\n]", " ", match.group()), text)
    type_names = re.finditer(r"\b(?:class|struct|union|enum(?:\s+class)?|concept)\s+([A-Za-z_][A-Za-z0-9_]*)|\busing\s+([A-Za-z_][A-Za-z0-9_]*)\s*=", text)
    for match in type_names:
      name = match.group(1) or match.group(2)
      if re.match(r"^[ICSE][A-Z][a-z]", name) or re.search(r"(Base|Abstract|Impl|_t)$", name):
        errors.append(f"{relative(path)}: type {name!r} has a prohibited affix.")
    for match in re.finditer(r"[A-Za-z_][A-Za-z0-9_]*", text):
      name = match.group()
      if any(spelling in name.lower() for spelling in BANNED_SPELLINGS):
        errors.append(f"{relative(path)}:{text.count(chr(10), 0, match.start()) + 1}: use the SDK spelling for {name!r}.")


def check_header_filter(projects: list[Project], errors: list[str]) -> None:
  config = (ROOT / ".clang-tidy").read_text(encoding="utf-8")
  match = re.search(r"^HeaderFilterRegex:\s*'([^']+)'", config, re.MULTILINE)
  if not match:
    errors.append(".clang-tidy: expected a HeaderFilterRegex project registry.")
    return
  pattern = re.compile(match.group(1))
  for project in projects:
    for path in project.sources():
      if path.suffix == ".h" and path.name != "Resource.h" and not pattern.search(path.as_posix()):
        errors.append(f".clang-tidy: header filter does not include {relative(path)}.")


def main() -> int:
  try:
    projects = load_projects()
    errors = []
    for project in projects:
      check_settings(project, errors)
      check_registration(project, errors)
      check_names(project, errors)
    check_header_filter(projects, errors)
  except (OSError, ValueError, ET.ParseError) as error:
    print(f"CheckProjectFiles: {error}", file=sys.stderr)
    return 2
  if errors:
    print("\n".join(errors), file=sys.stderr)
    return 1
  print(f"CheckProjectFiles: {len(projects)} project(s) validated.")
  return 0


if __name__ == "__main__":
  sys.exit(main())
