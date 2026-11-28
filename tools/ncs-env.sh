# SPDX-License-Identifier: GPL-3.0-only
# Source this to get the nRF Connect SDK build environment (toolchain on PATH, ZEPHYR_BASE set).
# The SDK and its toolchain are located through nrfutil's sdk-manager, so any OS / install location works.
# Optional override: NCS_VERSION (default v3.4.1).
NCS_VERSION=${NCS_VERSION:-v3.4.1}
# Query nrfutil before applying the toolchain environment (which switches to the toolchain's own nrfutil).
NCS_LIST=$(nrfutil sdk-manager list --json 2>/dev/null)
NCS_ENV=$(nrfutil sdk-manager toolchain env --as-script sh --ncs-version "$NCS_VERSION" 2>/dev/null)
if [ -z "$NCS_ENV" ]; then
  echo "error: no nRF Connect SDK $NCS_VERSION toolchain found via nrfutil (install: nrfutil sdk-manager install $NCS_VERSION)" >&2
  return 1 2>/dev/null || exit 1
fi
eval "$NCS_ENV"
NCS_DIR=$(printf '%s\n' "$NCS_LIST" | python3 -c '
import json, sys
for line in sys.stdin:
    try: versions = json.loads(line)["data"]["versions"]
    except (ValueError, KeyError, TypeError): continue
    print(next((v["dirNames"][0] for v in versions if v.get("version") == sys.argv[1] and v.get("dirNames")), ""))
' "$NCS_VERSION")
if [ ! -d "$NCS_DIR/zephyr" ]; then
  echo "error: nRF Connect SDK $NCS_VERSION not found via nrfutil (install: nrfutil sdk-manager install $NCS_VERSION)" >&2
  return 1 2>/dev/null || exit 1
fi
export ZEPHYR_BASE="$NCS_DIR/zephyr"
unset NCS_LIST NCS_ENV NCS_DIR
