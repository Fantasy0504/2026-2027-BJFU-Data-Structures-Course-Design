#!/usr/bin/env bash
set -euo pipefail
# 查找运行时、加载厂商环境，并为 CMake 指定原生 ASC 软件包。
is_cann_install_path() {
  local path="$1"
  [[ -f "${path}/include/acl/acl.h" || -f "${path}/runtime/include/acl/acl.h" ]]
}

detect_cann_install_path() {
  local arch base candidate
  arch=$(uname -m)
  if [[ -n "${1:-}" ]]; then
    for candidate in "${1}/${arch}-linux" "${1}"; do
      if is_cann_install_path "${candidate}"; then
        printf '%s\n' "${candidate}"
        return 0
      fi
    done
    return 1
  fi
  for base in "${ASCEND_INSTALL_PATH:-}" "${ASCEND_HOME_PATH:-}" \
              "${ASCEND_CANN_PACKAGE_PATH:-}" "${ASCEND_TOOLKIT_HOME:-}" \
              /usr/local/Ascend/cann /usr/local/Ascend/cann/latest \
              /opt/conda/Ascend/cann-* /usr/local/Ascend/ascend-toolkit/latest \
              /usr/local/Ascend/ascend-toolkit/*; do
    [[ -n "${base}" ]] || continue
    for candidate in "${base}/${arch}-linux" "${base}"; do
      if is_cann_install_path "${candidate}"; then
        printf '%s\n' "${candidate}"
        return 0
      fi
    done
  done
  return 1
}

prepare_cann_environment() {
  local path_hint="${1:-}" detected env_file="" candidate config=""
  if ! detected=$(detect_cann_install_path "${path_hint}"); then
    echo "Cannot find CANN. Set ASCEND_INSTALL_PATH to the installation directory." >&2
    return 1
  fi
  for candidate in "${detected}/set_env.sh" "${detected}/../set_env.sh"; do
    if [[ -f "${candidate}" ]]; then env_file="${candidate}"; break; fi
  done
  if [[ -n "${env_file}" ]]; then
    # 厂商脚本可能访问未定义变量，加载期间暂时关闭该检查。
    set +u
    source "${env_file}"
    set -u
  fi
  export ASCEND_INSTALL_PATH="${detected}"
  export ASCEND_CANN_PACKAGE_PATH="${detected}"

  # 同时支持常见的编译器安装布局；也允许使用 set_env.sh 配置的 PATH。
  for candidate in "${detected}/compiler/ccec_compiler/bin" \
                   "${detected}/ccec_compiler/bin" \
                   "${detected}/ascendc_devkit/ccec_compiler/bin"; do
    if [[ -x "${candidate}/bisheng" ]]; then
      export PATH="${candidate}:${PATH}"
      break
    fi
  done
  if ! command -v bisheng >/dev/null 2>&1; then
    echo "Cannot find bisheng. Install/load the CANN ASC development toolchain." >&2
    return 1
  fi

  # ASC_DIR 指向 ASCConfig.cmake 所在目录；未显式指定时在安装目录中查找。
  if [[ -n "${ASC_DIR:-}" ]]; then
    if [[ ! -f "${ASC_DIR}/ASCConfig.cmake" && ! -f "${ASC_DIR}/asc-config.cmake" ]]; then
      echo "ASC_DIR does not contain an ASC CMake package: ${ASC_DIR}" >&2
      return 1
    fi
  else
    config=$(find -L "${detected}" -type f \
      \( -name ASCConfig.cmake -o -name asc-config.cmake \) -print -quit 2>/dev/null || true)
    if [[ -z "${config}" ]]; then
      echo "Cannot find the native ASC CMake package. Install it or set ASC_DIR." >&2
      return 1
    fi
    ASC_DIR=$(dirname "${config}")
  fi
  export ASC_DIR
  export CMAKE_PREFIX_PATH="${detected}:${CMAKE_PREFIX_PATH:-}"
  export LD_LIBRARY_PATH="${detected}/lib64:${detected}/runtime/lib64:${LD_LIBRARY_PATH:-}"
  # Ascend 910B4 对应 dav-2201；其他架构可通过环境变量显式指定。
  export CMAKE_ASC_ARCHITECTURES="${CMAKE_ASC_ARCHITECTURES:-dav-2201}"
  echo "[INFO] ASCEND_INSTALL_PATH=${ASCEND_INSTALL_PATH}"
  echo "[INFO] ASC_DIR=${ASC_DIR}"
  echo "[INFO] CMAKE_ASC_ARCHITECTURES=${CMAKE_ASC_ARCHITECTURES}"
}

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
