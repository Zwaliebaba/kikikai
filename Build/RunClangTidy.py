#!/usr/bin/env python3
"""Run clang-tidy in MSVC driver mode on registered Debug|x64 translation units."""

import argparse
import concurrent.futures
import os
import subprocess
import sys

from CheckProjectFiles import ROOT, Project, load_projects, relative, split_list


def project_switches(project: Project) -> list[str]:
  settings = project.settings("Debug|x64")
  switches = ["--driver-mode=cl", "/clang:-std=c++23", "/EHsc", "/arch:AVX2", "/DUNICODE", "/D_UNICODE"]
  for definition in split_list(settings.get(("ClCompile", "PreprocessorDefinitions"), "")):
    switches.append("/D" + definition)
  for directory in split_list(settings.get(("ClCompile", "AdditionalIncludeDirectories"), "")):
    directory = directory.replace("$(SolutionDir)", str(ROOT) + os.sep)
    directory = directory.replace("$(ProjectDir)", str(project.directory) + os.sep)
    if "$(VCInstallDir)" in directory:
      install = os.environ.get("VCINSTALLDIR")
      if not install:
        raise ValueError("VCINSTALLDIR is required for this project's include directories.")
      directory = directory.replace("$(VCInstallDir)", install.rstrip("\\/") + os.sep)
    if "$(" in directory:
      raise ValueError(f"Unsupported MSBuild include directory: {directory}")
    switches.append("/I" + directory)
  return switches


def check_unit(binary, path, switches):
  command = [binary, "--quiet", str(path), "--", *switches]
  result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, errors="replace", check=False)
  return path, result.returncode, result.stdout + result.stderr


def main() -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--clang-tidy", default="clang-tidy", help="clang-tidy executable")
  parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1), help="parallel compiler processes")
  arguments = parser.parse_args()
  if not os.environ.get("INCLUDE"):
    print("RunClangTidy: run from a Visual Studio Developer PowerShell (INCLUDE is required).", file=sys.stderr)
    return 2
  try:
    version = subprocess.run([arguments.clang_tidy, "--version"], capture_output=True, text=True, check=True)
    print(version.stdout.strip())
    units = [(path, project_switches(project)) for project in load_projects() for path in project.sources() if path.suffix == ".cpp"]
    if not units:
      raise ValueError("No registered C++ translation units.")
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, arguments.jobs)) as pool:
      jobs = [pool.submit(check_unit, arguments.clang_tidy, path, switches) for path, switches in units]
      results = [job.result() for job in jobs]
  except (OSError, ValueError, subprocess.CalledProcessError) as error:
    print(f"RunClangTidy: {error}", file=sys.stderr)
    return 2

  failures = 0
  for path, code, output in results:
    if code:
      failures += 1
      print(f"{relative(path)}:\n{output}", file=sys.stderr)
  if failures:
    return 1
  print(f"RunClangTidy: {len(units)} translation units clean.")
  return 0


if __name__ == "__main__":
  sys.exit(main())
