cmake_minimum_required(VERSION 3.16)
option(BUILD_ASCEND "Build Ascend C NPU program" OFF)

# 只有 NPU 构建才加载 ASC 工具链，CPU 构建不依赖 CANN。
if(BUILD_ASCEND)
  set(CMAKE_ASC_ARCHITECTURES "dav-2201" CACHE STRING "NPU architecture")
  set(CMAKE_ASC_RUN_MODE "npu" CACHE STRING "ASC run mode")
  find_package(ASC REQUIRED)
  project(stock_trading_evaluation_seq LANGUAGES ASC CXX)
else()
  project(stock_trading_evaluation_seq LANGUAGES CXX)
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# 公共库与 CPU 程序可在没有 CANN 的环境中独立构建。
add_library(stock_common STATIC src/seq_list.cpp src/trade_utils.cpp)
target_include_directories(stock_common PUBLIC include)
set_target_properties(stock_common PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS YES)
target_compile_options(stock_common PRIVATE -O2 -Wall -Wextra)
add_executable(stock_vwap_cpu src/cpu_main.cpp)
add_executable(stock_common_test src/test_common.cpp)
foreach(target stock_vwap_cpu stock_common_test)
  target_link_libraries(${target} PRIVATE stock_common)
  set_target_properties(${target} PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS YES)
endforeach()
if(UNIX AND NOT APPLE)
  target_link_libraries(stock_common PUBLIC rt)
endif()

if(BUILD_ASCEND)
  # .asc 由毕昇编译器同时处理 Host 与 Device；通过 ASC 驱动完成链接。
  add_executable(stock_vwap_npu ascend/stock_vwap_npu.asc)
  set_target_properties(stock_vwap_npu PROPERTIES LINKER_LANGUAGE ASC)
  # 将目标 NPU 架构显式传给 ASC 编译器。
  target_compile_options(stock_vwap_npu PRIVATE
    $<$<COMPILE_LANGUAGE:ASC>:--npu-arch=${CMAKE_ASC_ARCHITECTURES}>)
  target_include_directories(stock_vwap_npu PRIVATE include)
  target_link_libraries(stock_vwap_npu PRIVATE stock_common)
endif()
