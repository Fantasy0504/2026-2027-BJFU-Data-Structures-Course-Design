cmake_minimum_required(VERSION 3.24)
project(stock_qa LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
find_package(CURL 7.85 REQUIRED)
find_package(nlohmann_json 3.11.3 CONFIG QUIET)
if(NOT TARGET nlohmann_json::nlohmann_json)
    include(FetchContent)
    set(LEVEL21_JSON_ARCHIVE "https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz"
        CACHE STRING "Official nlohmann/json v3.12.0 archive URL or absolute local path")
    set(JSON_BuildTests OFF CACHE INTERNAL "Build only the library dependency")
    FetchContent_Declare(nlohmann_json
        URL "${LEVEL21_JSON_ARCHIVE}"
        URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        TLS_VERIFY TRUE)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

add_library(stock_qa_core src/graph.cpp src/llm_client.cpp src/query.cpp src/qa.cpp)
target_include_directories(stock_qa_core PUBLIC src)
target_link_libraries(stock_qa_core PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
target_compile_features(stock_qa_core PUBLIC cxx_std_17)

add_executable(stock_qa src/main.cpp)
target_link_libraries(stock_qa PRIVATE stock_qa_core)

function(enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endfunction()
enable_warnings(stock_qa_core)
enable_warnings(stock_qa)

include(CTest)
if(BUILD_TESTING)
    set(LEVEL21_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../demo-data" CACHE PATH "Sample graph data")
    add_executable(stock_qa_tests tests/test_qa.cpp)
    target_link_libraries(stock_qa_tests PRIVATE stock_qa_core nlohmann_json::nlohmann_json)
    enable_warnings(stock_qa_tests)
    add_test(NAME stock_qa_unit COMMAND stock_qa_tests)
    add_test(NAME stock_qa_course_data COMMAND stock_qa_tests --course-data "${LEVEL21_DATA_DIR}")
    set_tests_properties(stock_qa_course_data PROPERTIES SKIP_RETURN_CODE 77)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME stock_qa_http COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_http.py" "$<TARGET_FILE:stock_qa>")
        set_tests_properties(stock_qa_http PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)
    endif()
endif()
