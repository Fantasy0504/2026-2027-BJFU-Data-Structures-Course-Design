cmake_minimum_required(VERSION 3.16)
project(stock_gui LANGUAGES C CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
find_package(Threads REQUIRED)
find_package(CURL 7.85 REQUIRED)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_library(mongoose STATIC third_party/mongoose/mongoose.c)
target_include_directories(mongoose SYSTEM PUBLIC third_party/mongoose)
target_compile_definitions(mongoose PUBLIC MG_ENABLE_IPV6=0 MG_MAX_RECV_SIZE=65536)

add_library(gui_json INTERFACE)
target_include_directories(gui_json SYSTEM INTERFACE third_party)

function(gui_cpp target)
    target_compile_features(${target} PRIVATE cxx_std_17)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endfunction()

function(course_stage target source)
    add_executable(${target} "${REPO_ROOT}/stages/${source}")
    gui_cpp(${target})
endfunction()

course_stage(gui_stage_01 "01_storage/股票基本信息的存储.cpp")
course_stage(gui_stage_02 "02_delete/股票基本信息的删除.cpp")
course_stage(gui_stage_03 "03_modify/股票基本信息的修改.cpp")
course_stage(gui_stage_04 "04_sequential_search/基于顺序查找的股票信息查找.cpp")
course_stage(gui_stage_05 "05_binary_search/基于折半查找的股票信息查找.cpp")
course_stage(gui_stage_06 "06_bst_search/基于二叉排序树的股票信息查找.cpp")
course_stage(gui_stage_07 "07_btree_search/基于B树的股票信息查找.cpp")
course_stage(gui_stage_08 "08_trie_search/基于字典树的股票信息查找.cpp")
course_stage(gui_stage_09 "09_open_addressing/基于开放地址法的股票信息散列查找.cpp")
course_stage(gui_stage_10 "10_chaining/基于链地址法的股票信息散列查找.cpp")
course_stage(gui_stage_11 "11_insertion_sort/基于直接插入排序的股票成交量统计.cpp")
course_stage(gui_stage_12 "12_quick_sort/基于快速排序的股票交易量统计.cpp")
course_stage(gui_stage_13 "13_heap_sort/基于堆排序的股票成交量统计.cpp")
course_stage(gui_stage_14 "14_merge_sort/基于归并排序的股票成交量统计.cpp")

function(ascend_cpu_stage target level algorithm)
    set(source "${REPO_ROOT}/huawei-ascend/level${level}/source")
    add_library(${target}_common STATIC "${source}/src/${algorithm}.cpp" "${source}/src/trade_utils.cpp")
    target_include_directories(${target}_common PUBLIC "${source}/include")
    target_compile_options(${target}_common PRIVATE -O2 -Wall -Wextra)
    add_executable(${target} "${source}/src/cpu_main.cpp")
    target_link_libraries(${target} PRIVATE ${target}_common)
    set_target_properties(${target} ${target}_common PROPERTIES
        CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS YES)
    if(UNIX AND NOT APPLE)
        target_link_libraries(${target}_common PUBLIC rt)
    endif()
endfunction()

ascend_cpu_stage(gui_stage_15 15 seq_list)
ascend_cpu_stage(gui_stage_16 16 bi_tree)
course_stage(gui_stage_17 "15_entity_recognition/基于规则的股票信息实体识别.cpp")
course_stage(gui_stage_18 "16_relation_extraction/基于规则的股票信息关系抽取.cpp")
course_stage(gui_stage_19 "17_knowledge_graph/基于邻接表的股票知识图谱构建.cpp")
course_stage(gui_stage_20 "18_stock_recommendation/基于知识图谱的股票推荐.cpp")

set(LEVEL21_SOURCE "${REPO_ROOT}/stages/21_stock_qa/src")
add_executable(gui_stage_21
    "${LEVEL21_SOURCE}/main.cpp" "${LEVEL21_SOURCE}/graph.cpp" "${LEVEL21_SOURCE}/llm_client.cpp"
    "${LEVEL21_SOURCE}/query.cpp" "${LEVEL21_SOURCE}/qa.cpp")
target_link_libraries(gui_stage_21 PRIVATE CURL::libcurl gui_json)
gui_cpp(gui_stage_21)

add_executable(gui_algorithm_launch src/algorithm_launch.cpp)
target_include_directories(gui_algorithm_launch PRIVATE include)
gui_cpp(gui_algorithm_launch)

add_executable(stock_gui src/main.cpp src/api.cpp src/data.cpp src/algorithm_executor.cpp
    src/parallel_analysis.cpp src/knowledge_graph.cpp src/qa.cpp)
target_include_directories(stock_gui PRIVATE include)
target_link_libraries(stock_gui PRIVATE mongoose gui_json Threads::Threads)
target_compile_definitions(stock_gui PRIVATE
    GUI_REPO_ROOT="${REPO_ROOT}"
    GUI_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
    GUI_BUILD_TYPE="$<CONFIG>")
add_dependencies(stock_gui gui_algorithm_launch
    gui_stage_01 gui_stage_02 gui_stage_03 gui_stage_04 gui_stage_05
    gui_stage_06 gui_stage_07 gui_stage_08 gui_stage_09 gui_stage_10
    gui_stage_11 gui_stage_12 gui_stage_13 gui_stage_14 gui_stage_15 gui_stage_16
    gui_stage_17 gui_stage_18 gui_stage_19 gui_stage_20 gui_stage_21)
gui_cpp(stock_gui)
