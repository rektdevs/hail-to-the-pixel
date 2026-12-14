cmake_minimum_required(VERSION 3.16)
project(HailToThePixel C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# --- raylib (window, input, audio, GL) -------------------------------------
if(EMSCRIPTEN)
  # Browser build: WebGL 2 (OpenGL ES 3.0)
  set(PLATFORM "Web" CACHE STRING "" FORCE)
  set(OPENGL_VERSION "ES 3.0" CACHE STRING "" FORCE)
endif()
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)
if(EXISTS ${CMAKE_SOURCE_DIR}/external/raylib/CMakeLists.txt)
  add_subdirectory(external/raylib)
else()
  include(FetchContent)
  FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(raylib)
endif()

file(GLOB GAME_SOURCES ${CMAKE_SOURCE_DIR}/src/*.cpp)
add_executable(hail_to_the_pixel ${GAME_SOURCES})

if(EMSCRIPTEN)
  target_link_libraries(hail_to_the_pixel PRIVATE raylib)
  set_target_properties(hail_to_the_pixel PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
  target_link_options(hail_to_the_pixel PRIVATE
    -sUSE_GLFW=3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=1048576
    -sEXPORTED_RUNTIME_METHODS=HEAPF32  # miniaudio (raylib audio) reads Module.HEAPF32
    --preload-file ${CMAKE_SOURCE_DIR}/levels@/levels
    --shell-file ${CMAKE_SOURCE_DIR}/web/shell.html)
  set_property(TARGET hail_to_the_pixel APPEND PROPERTY LINK_DEPENDS
    ${CMAKE_SOURCE_DIR}/web/shell.html ${CMAKE_SOURCE_DIR}/levels/level1.txt
    ${CMAKE_SOURCE_DIR}/levels/level2.txt ${CMAKE_SOURCE_DIR}/levels/level3.txt)
  return()
endif()

find_package(OpenGL REQUIRED)
target_link_libraries(hail_to_the_pixel PRIVATE raylib OpenGL::GL)
if(MSVC)
  target_compile_options(hail_to_the_pixel PRIVATE /W3)
else()
  target_compile_options(hail_to_the_pixel PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter)
endif()

# Levels are plain text files copied next to the executable.
add_custom_command(TARGET hail_to_the_pixel POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_SOURCE_DIR}/levels $<TARGET_FILE_DIR:hail_to_the_pixel>/levels)
