#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
builder=${IIRESOURCE_BUILDER:-iisdk-builder}
jobs=${IIRESOURCE_JOBS:-2}
"$builder" build --mode library --project "$root" --platform host --jobs "$jobs"
build_dir=$(python3 - "$root/build/iiSDKBuilder/report.json" "$root" <<'PY'
import json
from pathlib import Path
import sys

report = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
kits = report.get("kits", [])
if not report.get("succeeded") or len(kits) != 1:
    raise SystemExit("iiSDKBuilder did not produce one successful host kit")
steps = [s for s in kits[0]["steps"] if s["phase"] == "install" and s["status"] == "succeeded"]
if len(steps) != 1 or not steps[0]["arguments"][-1].endswith("cmake_install.cmake"):
    raise SystemExit("iiSDKBuilder did not report an installable build tree")
build = Path(steps[0]["arguments"][-1]).resolve().parent
if not build.is_relative_to((Path(sys.argv[2]) / "build").resolve()):
    raise SystemExit("iiSDKBuilder build path is outside this project's build directory")
print(build)
PY
)
cmake -S "$root" -B "$build_dir" -DBUILD_TESTING=ON -DIIRESOURCE_BUILD_TESTS=ON
cmake --build "$build_dir" --config Release --parallel "$jobs"
ctest --test-dir "$build_dir" --build-config Release --output-on-failure
cmake --install "$build_dir" --config Release --prefix "${IIRESOURCE_PREFIX:-$HOME/.local/SDK/iiResource}"
