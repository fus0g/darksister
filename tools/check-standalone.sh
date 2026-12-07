#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Guards what makes darksister reusable: nothing in the library may know about an application.
set -euo pipefail
cd "$(dirname "$0")/.."
bad=0
# every import in src/ is the standard library or another darksister module
if grep -nE '^(export )?import ' src/*.cpp src/*.cppm | grep -vE 'import (std|darksister\.[a-z0-9]+);'; then echo "foreign import in src/" >&2; bad=1; fi
# no application names, no application environment variables (only the standard XCURSOR_* are read)
if grep -nEi 'daemon|"ide"|IDE_[A-Z]|\bide::' src/*.cpp src/*.cppm; then echo "application-specific text in src/" >&2; bad=1; fi
if grep -nE 'getenv\("' src/*.cpp src/*.cppm | grep -vE 'XCURSOR_|XDG_|HOME|PATH|DISPLAY|XAUTHORITY|LC_|LANG'; then echo "the library must not read other environment variables" >&2; bad=1; fi
[ "$bad" = 0 ] && echo "standalone: ok"
exit $bad
