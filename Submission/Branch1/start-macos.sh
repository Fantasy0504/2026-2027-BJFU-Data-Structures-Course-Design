#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
build="$root/gui/build/backend"
configure=(-S "$root/gui/backend" -B "$build" -DCMAKE_BUILD_TYPE=Release)

if [[ -z ${CURL_ROOT:-} ]] && command -v brew >/dev/null; then
  brew_curl=$(brew --prefix curl)
  if [[ -f "$brew_curl/lib/libcurl.dylib" ]]; then
    export CURL_ROOT="$brew_curl"
  fi
fi
if [[ -n ${CURL_ROOT:-} ]]; then
  configure+=("-DCURL_ROOT=$CURL_ROOT")
fi

cmake "${configure[@]}"
cmake --build "$build" --target stock_gui --parallel "${STOCK_BUILD_JOBS:-3}"

if [[ ${1:-} == --build-only ]]; then
  exit 0
fi
exec python3 -B -u "$root/animation-web/serve.py" "$@"
