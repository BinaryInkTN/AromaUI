# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/home/yassine/Projects/AromaUI/src/../vendors/ffmpeg")
  file(MAKE_DIRECTORY "/home/yassine/Projects/AromaUI/src/../vendors/ffmpeg")
endif()
file(MAKE_DIRECTORY
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/ffmpeg/build"
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/ffmpeg/install"
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/tmp"
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/src/ffmpeg_external-stamp"
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/src"
  "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/src/ffmpeg_external-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/src/ffmpeg_external-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/yassine/Projects/AromaUI/examples/19_ide/build_m3/aroma_sdk/src/ffmpeg_external-prefix/src/ffmpeg_external-stamp${cfgdir}") # cfgdir has leading slash
endif()
