cmake_minimum_required(VERSION 3.20)
project(P2UNLOCK VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    set(P2UNLOCK_SOURCE_MODULES
        src/cli/format.hpp
        src/cli/common.inc
        src/cli/status.inc
        src/cli/gen2.inc
        src/cli/width.inc
        src/cli/bandwidth.inc
        src/cli/install.inc
        src/cli/tui.inc
        src/service_creation.hpp)
    set_source_files_properties(${P2UNLOCK_SOURCE_MODULES}
        PROPERTIES HEADER_FILE_ONLY TRUE)

    if(NOT EXISTS "${PROJECT_SOURCE_DIR}/drivers/SvIoCtrlx64.sys")
        message(FATAL_ERROR "Missing bundled driver: drivers/SvIoCtrlx64.sys")
    endif()

    add_executable(P2UNLOCK src/main.cpp src/p2unlock.cpp ${P2UNLOCK_SOURCE_MODULES})
    target_compile_definitions(P2UNLOCK PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(P2UNLOCK PRIVATE bcrypt advapi32 setupapi cfgmgr32)
    set(p2_target P2UNLOCK)

    add_custom_command(TARGET P2UNLOCK POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:P2UNLOCK>/drivers"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/drivers/SvIoCtrlx64.sys"
            "$<TARGET_FILE_DIR:P2UNLOCK>/drivers/SvIoCtrlx64.sys"
        COMMENT "Copying bundled Seavo driver next to P2UNLOCK.exe")

    if(MINGW)
        target_link_options(P2UNLOCK PRIVATE -municode)
        get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_dll libc++.dll libunwind.dll libwinpthread-1.dll)
            if(EXISTS "${compiler_bin}/${runtime_dll}")
                add_custom_command(TARGET P2UNLOCK POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${compiler_bin}/${runtime_dll}"
                        "$<TARGET_FILE_DIR:P2UNLOCK>/${runtime_dll}")
            endif()
        endforeach()
    endif()
else()
    # Non-Windows: only the portable core is compiled (used by CI as a sanity check).
    add_library(p2unlock_core STATIC src/p2unlock.cpp)
    set(p2_target p2unlock_core)
endif()

if(MSVC)
    target_compile_options(${p2_target} PRIVATE /W4 /permissive-)
else()
    target_compile_options(${p2_target} PRIVATE -Wall -Wextra -Wpedantic)
endif()
