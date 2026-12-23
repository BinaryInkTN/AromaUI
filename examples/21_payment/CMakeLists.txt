cmake_minimum_required(VERSION 3.15)

project(21_payment C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED ENABLE_GLFW)
    option(ENABLE_GLFW "Use GLFW instead of GLPS for windowing" OFF)
endif()

if(DEFINED ENV{AROMA_SDK_PATH})
    set(AROMA_DIR "$ENV{AROMA_SDK_PATH}")
else()
    get_filename_component(AROMA_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
endif()

if(NOT TARGET aroma)
    add_subdirectory("${AROMA_DIR}" aroma_sdk)
endif()

add_executable(21_payment src/main.c)
target_link_libraries(21_payment PRIVATE aroma)

if(NOT EMSCRIPTEN AND NOT ANDROID)
    target_link_libraries(21_payment PRIVATE pthread)
endif()

if(NOT EMSCRIPTEN)
    find_package(Vulkan QUIET)
    if(Vulkan_FOUND)
        target_link_libraries(21_payment PRIVATE Vulkan::Vulkan)
    endif()
endif()

if(EMSCRIPTEN)
    set_target_properties(21_payment PROPERTIES SUFFIX ".html")
    target_link_options(21_payment PRIVATE
        "-sMIN_WEBGL_VERSION=1"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sASYNCIFY=1"
        "-sALLOW_MEMORY_GROWTH=1"
    )
endif()
