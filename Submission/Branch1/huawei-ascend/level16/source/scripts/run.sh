#!/usr/bin/env bash
set -euo pipefail
# 环境加载与项目运行分别组织，便于单独检查。
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
source "${ROOT}/scripts/cann_environment.sh"

# 构建目录单独保存 ASC 工程的配置和编译产物。
run_experiment_main() {
  local ROOT BUILD_DIR
  ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
  BUILD_DIR="${ROOT}/build_asc"
  prepare_cann_environment "${ASCEND_INSTALL_PATH:-}"
  cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_ASCEND=ON -DCMAKE_ASC_RUN_MODE=npu \
    -DCMAKE_ASC_ARCHITECTURES="${CMAKE_ASC_ARCHITECTURES}" -DASC_DIR="${ASC_DIR}"
  cmake --build "${BUILD_DIR}" -j 4
  mkdir -p "${ROOT}/results"
  "${BUILD_DIR}/stock_vwap_npu" "$@"
}
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then run_experiment_main "$@"; fi
