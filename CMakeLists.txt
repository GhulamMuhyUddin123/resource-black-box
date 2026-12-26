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
