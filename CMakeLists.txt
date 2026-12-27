cmake_minimum_required(VERSION 3.10)
project(ResourceBlackBox LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(test_server_limiter
    src/ServerLimiter.cpp
    tests/test_server_limiter.cpp
)
target_include_directories(test_server_limiter PRIVATE include)
target_compile_options(test_server_limiter PRIVATE -Wall -Wextra)
target_link_libraries(test_server_limiter PRIVATE Threads::Threads)

add_executable(test_client_limiter
    src/ClientLimiter.cpp
    tests/test_client_limiter.cpp
)
target_include_directories(test_client_limiter PRIVATE include)
target_compile_options(test_client_limiter PRIVATE -Wall -Wextra)
target_link_libraries(test_client_limiter PRIVATE Threads::Threads)

add_executable(test_resource_recorder
    src/ResourceRecorder.cpp
    tests/test_resource_recorder.cpp
)
target_include_directories(test_resource_recorder PRIVATE include)
target_compile_options(test_resource_recorder PRIVATE -Wall -Wextra)
target_link_libraries(test_resource_recorder PRIVATE Threads::Threads)

add_executable(test_analyzer src/Analyzer.cpp tests/test_analyzer.cpp)
add_executable(test_report src/Analyzer.cpp src/Report.cpp tests/test_report.cpp)
add_executable(test_host src/HostCheck.cpp tests/test_host.cpp)
foreach(t test_analyzer test_report test_host)
    target_include_directories(${t} PRIVATE include)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
endforeach()

add_executable(rbb_analyze src/rbb_analyze.cpp src/Analyzer.cpp src/Report.cpp
    src/HostCheck.cpp src/ClientLimiter.cpp src/ResourceRecorder.cpp)
target_include_directories(rbb_analyze PRIVATE include)
target_compile_options(rbb_analyze PRIVATE -Wall -Wextra)
target_link_libraries(rbb_analyze PRIVATE Threads::Threads)

# Unit tests that need no root; the limiter/recorder tests are run by hand with sudo.
enable_testing()
add_test(NAME analyzer COMMAND test_analyzer)
add_test(NAME report COMMAND test_report)
add_test(NAME host COMMAND test_host)
