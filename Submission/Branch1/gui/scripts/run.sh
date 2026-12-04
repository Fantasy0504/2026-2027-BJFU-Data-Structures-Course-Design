#!/usr/bin/env bash
set -euo pipefail

gui_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
backend_build="$gui_dir/build/backend"
frontend_dir="$gui_dir/frontend"
mode=${1:-production}
if (($#)); then shift; fi

export npm_config_cache="${npm_config_cache:-$gui_dir/build/npm-cache}"
export GUI_BACKEND_PORT="${GUI_BACKEND_PORT:-8080}"
frontend_env=(env -u LLM_BASE_URL -u LLM_API_KEY -u LLM_MODEL)

build_backend() {
  cmake -S "$gui_dir/backend" -B "$backend_build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$backend_build" --parallel
}

install_frontend() {
  "${frontend_env[@]}" npm --prefix "$frontend_dir" ci --no-audit --no-fund
}

build_frontend() {
  install_frontend
  "${frontend_env[@]}" npm --prefix "$frontend_dir" run build
}

server=("$backend_build/stock_gui" --port "$GUI_BACKEND_PORT" "$@")

case "$mode" in
  production|build)
    build_backend
    build_frontend
    if [[ "$mode" == production ]]; then exec "${server[@]}"; fi
    ;;
  start)
    exec "${server[@]}"
    ;;
  dev)
    build_backend
    install_frontend
    "${server[@]}" &
    backend_pid=$!
    frontend_pid=
    cleanup() {
      if [[ -n "$frontend_pid" ]]; then kill "$frontend_pid" 2>/dev/null || true; fi
      kill "$backend_pid" 2>/dev/null || true
      if [[ -n "$frontend_pid" ]]; then wait "$frontend_pid" 2>/dev/null || true; fi
      wait "$backend_pid" 2>/dev/null || true
    }
    trap cleanup EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM

    ready=false
    for ((attempt = 0; attempt < 50; ++attempt)); do
      if ! kill -0 "$backend_pid" 2>/dev/null; then break; fi
      if curl --silent --fail --max-time 1 "http://127.0.0.1:$GUI_BACKEND_PORT/api/health" >/dev/null; then
        ready=true
        break
      fi
      sleep 0.1
    done
    if [[ "$ready" == false ]]; then
      printf 'Stock Analytics API did not start on port %s.\n' "$GUI_BACKEND_PORT" >&2
      exit 1
    fi
    (cd "$frontend_dir" && exec "${frontend_env[@]}" node node_modules/vite/bin/vite.js) &
    frontend_pid=$!
    while kill -0 "$backend_pid" 2>/dev/null && kill -0 "$frontend_pid" 2>/dev/null; do sleep 0.5; done
    if kill -0 "$backend_pid" 2>/dev/null; then
      wait "$frontend_pid"
    else
      wait "$backend_pid"
    fi
    ;;
  *)
    printf 'Usage: %s [production|build|start|dev] [backend flags]\n' "$0" >&2
    exit 2
    ;;
esac
