cmake_minimum_required(VERSION 3.20)

project(GFWL_Fatality
    VERSION 0.1.0
    DESCRIPTION "Local-profile xlive.dll shim for Mortal Kombat Arcade Kollection"
    LANGUAGES CXX
)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "GFWL Fatality must be built as 32-bit x86 because MKAK is a 32-bit game.")
endif()

add_library(xlive SHARED
    src/xlive.cpp
    src/xlive.def
)

target_compile_features(xlive PRIVATE cxx_std_17)
target_compile_definitions(xlive PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    set_property(TARGET xlive PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )
    target_compile_options(xlive PRIVATE
        /W4
        /permissive-
        /GR-
        /sdl
    )
    target_link_options(xlive PRIVATE /MACHINE:X86)
endif()

set_target_properties(xlive PROPERTIES
    OUTPUT_NAME xlive
)
