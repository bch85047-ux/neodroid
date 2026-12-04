cmake_minimum_required(VERSION 3.20)
project(neodroid LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Werror=return-type")

# 包含目录
include_directories(runtime/include)

# 源文件
set(NEODROID_SRCS
    runtime/src/neodroid_runtime.cpp
    runtime/src/neodroid_elf.cpp
    runtime/src/neodroid_vfs.cpp
    runtime/src/neodroid_runtime.cpp
    runtime/src/guest_runner.cpp
    runtime/src/guest_c.c
    runtime/src/trampoline.S
    runtime/src/binder.cpp
    runtime/src/clipboard.cpp
    runtime/src/jit.cpp
    runtime/src/zygote.cpp
    runtime/src/surfaceflinger.cpp
    runtime/src/windowmanager.cpp
    runtime/src/activitymanager.cpp
    runtime/src/launcher.cpp
    runtime/src/aosp_main.cpp
)

# 库
add_library(neodroid_runtime STATIC ${NEODROID_SRCS})
target_include_directories(neodroid_runtime PUBLIC runtime/include)

add_executable(guest_test tests/guest_program_test.cpp)
target_link_libraries(guest_test neodroid_runtime)

add_executable(runtime_test tests/runtime_test.cpp)
target_link_libraries(runtime_test neodroid_runtime)
target_include_directories(runtime_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include ${CMAKE_CURRENT_SOURCE_DIR}/runtime/art)

# P1 guest 程序
add_executable(guest_program_test tests/guest_program_test.cpp)
target_link_libraries(guest_program_test neodroid_runtime)

# POC loader
add_executable(loader_poc pocs/loader3.c runtime/src/trampoline.S)
target_compile_options(loader_poc PRIVATE -fPIE)
target_link_options(loader_poc PRIVATE -pie)
target_link_libraries(loader_poc)

# Clipboard test
add_executable(clipboard_test tests/clipboard_test.cpp)
target_link_libraries(clipboard_test neodroid_runtime)

# JIT test
add_executable(jit_test tests/jit_test.cpp)
target_link_libraries(jit_test neodroid_runtime)

# 安装目标
install(TARGETS neodroid_runtime ARCHIVE DESTINATION lib)
install(FILES 
    runtime/include/neodroid_runtime.h 
    runtime/include/neodroid_guest.h 
    runtime/include/neodroid_syscalls.h 
    runtime/include/neodroid_vfs.h 
    runtime/include/neodroid_elf.h 
    runtime/include/neodroid_types.h
    runtime/include/neodroid_binder.h
    runtime/include/neodroid_clipboard.h
    runtime/include/neodroid_jit.h
    DESTINATION include
)

# GPU backend sources (Metal on macOS, stub on Linux)
if(APPLE)
    set(GPU_SOURCES
        runtime/src/gpu_metal.mm
        runtime/src/clipboard.cpp
    )
    find_library(METAL_FRAMEWORK Metal)
    find_library(METALKIT_FRAMEWORK MetalKit)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore)
    add_library(neodroid_gpu STATIC ${GPU_SOURCES})
    target_link_libraries(neodroid_gpu PRIVATE neodroid_runtime)
    target_link_libraries(neodroid_gpu PRIVATE ${METAL_FRAMEWORK} ${METALKIT_FRAMEWORK} ${QUARTZCORE_FRAMEWORK})
    target_include_directories(neodroid_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include)
else()
    # Linux: stub implementation
    set(GPU_SOURCES
        runtime/src/clipboard.cpp
        runtime/src/gpu_metal_stub.cpp
    )
    add_library(neodroid_gpu STATIC ${GPU_SOURCES})
    target_link_libraries(neodroid_gpu PRIVATE neodroid_runtime)
    target_include_directories(neodroid_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include)
endif()

# Link to main runtime
target_link_libraries(neodroid_runtime PRIVATE neodroid_gpu)

# ART: 使用 AOSP art_standalone 产物（见 .github/workflows/art-musl.yml）
# 手写实现已移除到 .removed_handwritten_art/
