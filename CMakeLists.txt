cmake_minimum_required(VERSION 3.16)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" SKINEDITOR_VERSION_STR LIMIT_COUNT 1)
# Discord Rich Presence application id (public, from discord.com/developers). Leave the file empty to ship
# without a built-in id; users can still paste their own in Preferences.
set(SKINEDITOR_DISCORD_ID "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/DISCORD_CLIENT_ID")
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/DISCORD_CLIENT_ID" _discord_line LIMIT_COUNT 1)
  string(STRIP "${_discord_line}" SKINEDITOR_DISCORD_ID)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/DISCORD_CLIENT_ID")
project(SkinEditor VERSION ${SKINEDITOR_VERSION_STR} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(SKINEDITOR_BUILD_APP   "Build the SkinEditor GUI application" ON)
option(SKINEDITOR_BUILD_TESTS "Build the core unit tests"            ON)

# ---------------------------------------------------------------------------------------------
# Core library: image model, layout, documents, history, tools, 3D, file formats (no GUI deps)
# ---------------------------------------------------------------------------------------------
file(GLOB SKCORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp)
add_library(skcore STATIC ${SKCORE_SOURCES})
target_include_directories(skcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Threads REQUIRED)
target_link_libraries(skcore PUBLIC Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(skcore PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

if(SKINEDITOR_BUILD_TESTS)
  enable_testing()
  add_executable(core_tests tests/test_core.cpp)
  target_link_libraries(core_tests PRIVATE skcore)
  add_test(NAME core_tests COMMAND core_tests)
endif()

# ---------------------------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------------------------
if(SKINEDITOR_BUILD_APP)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_WAYLAND  OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS   OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/glfw EXCLUDE_FROM_ALL)

  set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
  add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp ${IMGUI_DIR}/imgui_impl_glfw.cpp ${IMGUI_DIR}/imgui_impl_opengl3.cpp)
  target_include_directories(imgui PUBLIC ${IMGUI_DIR})
  target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DEFINE_MATH_OPERATORS)
  target_link_libraries(imgui PUBLIC glfw)
  if(WIN32)
    target_link_libraries(imgui PUBLIC opengl32 gdi32)
  else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(imgui PUBLIC OpenGL::GL ${CMAKE_DL_LIBS})
  endif()

  file(GLOB APP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
  if(WIN32)
    list(FILTER APP_SOURCES EXCLUDE REGEX "platform_posix\\.cpp$")
    list(APPEND APP_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/assets/app.rc)
  else()
    list(FILTER APP_SOURCES EXCLUDE REGEX "platform_win\\.cpp$")
  endif()

  add_executable(skineditor ${APP_SOURCES})
  target_link_libraries(skineditor PRIVATE skcore imgui)
  target_compile_definitions(skineditor PRIVATE
    SKINEDITOR_VERSION="${PROJECT_VERSION}"
    SKINEDITOR_DISCORD_CLIENT_ID="${SKINEDITOR_DISCORD_ID}"
    SKINEDITOR_REPO="itzzNicholas/skineditor")
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(skineditor PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
  if(WIN32)
    target_link_libraries(skineditor PRIVATE comdlg32 winhttp shell32 ole32 uuid user32 gdi32)
    if(MINGW)
      target_link_options(skineditor PRIVATE -static -mwindows)
      set_target_properties(skineditor PROPERTIES OUTPUT_NAME "SkinEditor")
    else()
      set_target_properties(skineditor PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME "SkinEditor")
    endif()
  endif()
endif()
