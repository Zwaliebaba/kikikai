#!/usr/bin/env python3
"""Check or apply clang-format to the solution's hand-written source files."""

import argparse
import subprocess
import sys

from CheckProjectFiles import load_projects, relative


def main() -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--clang-format", default="clang-format", help="clang-format executable (CI pins version 18)")
  parser.add_argument("--fix", action="store_true", help="rewrite nonconforming source files")
  arguments = parser.parse_args()
  try:
    version = subprocess.run([arguments.clang_format, "--version"], capture_output=True, text=True, check=True)
    print(version.stdout.strip())
    sources = [path for project in load_projects() for path in project.sources() if path.name != "Resource.h"]
    if not sources:
      raise ValueError("No source files are registered in the solution.")
    offenders = 0
    for path in sources:
      if path.suffix not in {".cpp", ".h", ".hlsl"}:
        continue
      result = subprocess.run([arguments.clang_format, "--style=file", str(path)], capture_output=True, check=True)
      if path.read_bytes() != result.stdout:
        offenders += 1
        if arguments.fix:
          path.write_bytes(result.stdout)
          print(f"Formatted {relative(path)}")
        else:
          print(f"{relative(path)}: formatting differs")
    if offenders and not arguments.fix:
      return 1
    print(f"CheckFormat: {len(sources)} registered source files checked.")
    return 0
  except (OSError, ValueError, subprocess.CalledProcessError) as error:
    print(f"CheckFormat: {error}", file=sys.stderr)
    return 2


if __name__ == "__main__":
  sys.exit(main())
