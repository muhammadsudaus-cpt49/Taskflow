cmake_minimum_required(VERSION 3.14)
project(TaskFlow CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 8)
  message(FATAL_ERROR
    "TaskFlow requires GCC 8 or newer (C++17 filesystem and thread support). "
    "Install a current MSYS2/UCRT64 or WinLibs MinGW-w64 toolchain.")
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Threads REQUIRED)
add_executable(taskflow backend/main.cpp)
target_include_directories(taskflow PRIVATE backend/third_party)
target_link_libraries(taskflow Threads::Threads)
if(WIN32)
  target_compile_definitions(taskflow PRIVATE _WIN32_WINNT=0x0A00)
  target_link_libraries(taskflow ws2_32)
endif()
