# SPDX-License-Identifier: MIT
# darksister - a native Wayland window and Vulkan 2D renderer for Linux applications, as C++23 modules (`import std;`).
#
# Build on its own:      cmake -S . -B build -G Ninja && cmake --build build
# Use in another project (see README.md):
#     include(FetchContent)
#     FetchContent_Declare(darksister GIT_REPOSITORY https://github.com/fus0g/darksister.git GIT_TAG v0.1.0)
#     FetchContent_MakeAvailable(darksister)
#     target_link_libraries(myapp PRIVATE darksister::darksister)
cmake_minimum_required(VERSION 4.3)

# As the top-level project this file sets up what C++ modules with `import std;` need in CMake 4.3. The experimental gate below
# has to be set before the first project() call. A project that uses darksister as a sub-project does the same itself.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
  set(CMAKE_CXX_STANDARD 23)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(CMAKE_CXX_MODULE_STD ON)
endif()

project(darksister VERSION 0.32.0 DESCRIPTION "Wayland + Vulkan UI framework as C++23 modules" LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "darksister is Linux-only (Wayland + Vulkan).")
endif()
if(NOT CMAKE_GENERATOR MATCHES "Ninja")
  message(FATAL_ERROR "C++ modules need a Ninja generator: cmake -G Ninja ...")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES AND PROJECT_IS_TOP_LEVEL)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(DARKSISTER_BUILD_EXAMPLES "Build the example programs" ${PROJECT_IS_TOP_LEVEL})
option(DARKSISTER_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})

find_package(PkgConfig REQUIRED)
find_package(Vulkan REQUIRED)
# GLOBAL: a project that links darksister::darksister must be able to see these targets from its own directory.
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET GLOBAL wayland-client)
pkg_check_modules(WAYLAND_CURSOR REQUIRED IMPORTED_TARGET GLOBAL wayland-cursor)
pkg_check_modules(XKBCOMMON      REQUIRED IMPORTED_TARGET GLOBAL xkbcommon)

set(DARKSISTER_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/gen)   # generated protocol glue and compiled shaders
file(MAKE_DIRECTORY ${DARKSISTER_GEN_DIR})

add_library(darksister_warnings INTERFACE)
target_compile_options(darksister_warnings INTERFACE -Wall -Wextra -Wno-missing-field-initializers)

# ---- Wayland protocols (generated C glue + headers)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
if(NOT WAYLAND_SCANNER)
  find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
endif()
set(PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/wayland)
set(PROTOCOLS xdg-shell xdg-decoration-unstable-v1 ext-background-effect-v1 xdg-toplevel-icon-v1 fractional-scale-v1 viewporter pointer-gestures-unstable-v1)
set(PROTO_SOURCES)
foreach(p IN LISTS PROTOCOLS)
  set(xml ${PROTO_DIR}/${p}.xml)
  add_custom_command(OUTPUT ${DARKSISTER_GEN_DIR}/${p}-protocol.c
    COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${DARKSISTER_GEN_DIR}/${p}-protocol.c
    DEPENDS ${xml} VERBATIM)
  add_custom_command(OUTPUT ${DARKSISTER_GEN_DIR}/${p}-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${DARKSISTER_GEN_DIR}/${p}-client-protocol.h
    DEPENDS ${xml} VERBATIM)
  list(APPEND PROTO_SOURCES ${DARKSISTER_GEN_DIR}/${p}-protocol.c ${DARKSISTER_GEN_DIR}/${p}-client-protocol.h)
endforeach()
add_library(darksister_protocols STATIC ${PROTO_SOURCES})
target_include_directories(darksister_protocols PUBLIC ${DARKSISTER_GEN_DIR})
target_link_libraries(darksister_protocols PUBLIC PkgConfig::WAYLAND_CLIENT)
set_target_properties(darksister_protocols PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- Shaders: glslc when present, otherwise a tiny compiler on top of libshaderc
find_program(GLSLC glslc)
if(NOT GLSLC)
  find_library(SHADERC_LIB NAMES shaderc_shared libshaderc_shared.so.1
               PATHS /usr/lib64 /usr/lib /usr/lib/x86_64-linux-gnu)
  if(NOT SHADERC_LIB)
    message(FATAL_ERROR "Need glslc (shaderc / glslang tools) or libshaderc_shared to compile shaders.")
  endif()
  add_executable(darksister_spvc ${CMAKE_CURRENT_SOURCE_DIR}/tools/spvc.cpp)
  set_target_properties(darksister_spvc PROPERTIES CXX_MODULE_STD OFF)
  target_link_libraries(darksister_spvc PRIVATE ${SHADERC_LIB})
endif()
set(SHADER_INCS)
foreach(sh quad.vert quad.frag glass.frag)
  set(in  ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${sh})
  set(out ${DARKSISTER_GEN_DIR}/${sh}.inc)
  if(GLSLC)
    add_custom_command(OUTPUT ${out}
      COMMAND ${GLSLC} --target-env=vulkan1.3 -mfmt=num -o ${out} ${in}
      DEPENDS ${in} VERBATIM)
  else()
    add_custom_command(OUTPUT ${out}
      COMMAND darksister_spvc ${in} ${out}
      DEPENDS ${in} darksister_spvc VERBATIM)
  endif()
  list(APPEND SHADER_INCS ${out})
endforeach()
add_custom_target(darksister_shaders DEPENDS ${SHADER_INCS})

# ---- HarfBuzz (text shaping), vendored: the single-file build, without FreeType / ICU / glib, as plain C++ (no modules, no exceptions)
add_library(darksister_harfbuzz STATIC third_party/harfbuzz/src/harfbuzz.cc)
set_target_properties(darksister_harfbuzz PROPERTIES CXX_MODULE_STD OFF POSITION_INDEPENDENT_CODE ON)
target_compile_features(darksister_harfbuzz PRIVATE cxx_std_17)
target_include_directories(darksister_harfbuzz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/harfbuzz/src)
target_compile_definitions(darksister_harfbuzz PRIVATE HB_LEAN HB_NO_PAINT)
target_compile_options(darksister_harfbuzz PRIVATE -w -fno-exceptions -fno-rtti)

# ---- the library
add_library(darksister STATIC)
add_library(darksister::darksister ALIAS darksister)
target_sources(darksister
  PUBLIC FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/src FILES
    src/draw.cppm
    src/bidi.cppm
    src/font.cppm
    src/geometry.cppm
    src/icons.cppm
    src/image.cppm
    src/input.cppm
    src/lineedit.cppm
    src/path.cppm
    src/raster.cppm
    src/util.cppm
    src/vulkan.cppm
    src/compose.cppm
    src/damage.cppm
    src/layout.cppm
    src/terminal.cppm
    src/textbuffer.cppm
    src/syntax.cppm
    src/textdocument.cppm
    src/markdown.cppm
    src/mdview.cppm
    src/filetree.cppm
    src/widgets.cppm
    src/dialog.cppm
    src/controls.cppm
    src/panels.cppm
    src/splits.cppm
    src/codeview.cppm
    src/process.cppm
    src/pictures.cppm
    src/pdf.cppm
    src/pdfmarks.cppm
    src/synctex.cppm
    src/spell.cppm
    src/json.cppm
    src/lsp.cppm
    src/search.cppm
    src/git.cppm
    src/toolchain.cppm
    src/update.cppm
    src/projsearch.cppm
    src/filedialog.cppm
    src/x11.cppm
    src/x11window.cppm
    src/wayland.cppm
  PRIVATE
    src/bidi.cpp
    src/draw.cpp
    src/font.cpp
    src/shape.cpp
    src/icons.cpp
    src/stb_impl.cpp
    src/svg_impl.cpp
    src/image.cpp
    src/path.cpp
    src/raster.cpp
    src/util.cpp
    src/json.cpp
    src/lsp.cpp
    src/vulkan.cpp
    src/compose.cpp
    src/damage.cpp
    src/layout.cpp
    src/terminal.cpp
    src/textbuffer.cpp
    src/syntax.cpp
    src/textdocument.cpp
    src/markdown.cpp
    src/mdview.cpp
    src/filetree.cpp
    src/widgets.cpp
    src/dialog.cpp
    src/controls.cpp
    src/panels.cpp
    src/splits.cpp
    src/codeview.cpp
    src/process.cpp
    src/pictures.cpp
    src/pdf.cpp
    src/pdfmarks.cpp
    src/synctex.cpp
    src/spell.cpp
    src/search.cpp
    src/git.cpp
    src/toolchain.cpp
    src/update.cpp
    src/projsearch.cpp
    src/regexbridge.cpp
    src/filedialog.cpp
    src/x11.cpp
    src/x11window.cpp
    src/wayland.cpp)
target_compile_features(darksister PUBLIC cxx_std_23)
target_link_libraries(darksister PRIVATE darksister_warnings darksister_harfbuzz)
target_link_libraries(darksister PUBLIC darksister_protocols Vulkan::Vulkan
  PkgConfig::WAYLAND_CLIENT PkgConfig::WAYLAND_CURSOR PkgConfig::XKBCOMMON)
add_dependencies(darksister darksister_shaders)
set_source_files_properties(src/vulkan.cppm PROPERTIES OBJECT_DEPENDS "${SHADER_INCS}")
target_include_directories(darksister PRIVATE ${DARKSISTER_GEN_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nanosvg)
# Where the icon font is looked for when the program does not say (a build from this source tree).
target_compile_definitions(darksister PRIVATE DARKSISTER_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts")
set_source_files_properties(src/stb_impl.cpp src/svg_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")

# The icon font (Material Design Icons, Apache-2.0) next to the library, for programs that install it with themselves.
set(DARKSISTER_ICON_FONT ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts/materialdesignicons.ttf CACHE INTERNAL "")
if(PROJECT_IS_TOP_LEVEL)
  install(FILES third_party/fonts/materialdesignicons.ttf DESTINATION share/darksister)
  install(FILES third_party/fonts/LICENSE-materialdesignicons.txt LICENSE DESTINATION share/doc/darksister)
endif()

if(DARKSISTER_BUILD_EXAMPLES)
  add_subdirectory(examples/hello)
  add_subdirectory(examples/edit)
endif()
if(DARKSISTER_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
