cmake_minimum_required(VERSION 3.25)
project(UntilTheWorldWakes LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# SDL3 is fetched from source so Windows and Android use the identical version.
# Set UTWW_SDL_SOURCE_DIR to a local checkout to skip the network fetch.
include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
if(ANDROID)
  # SDLActivity loads libSDL3.so then libmain.so, so SDL must be shared on Android.
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
endif()
if(UTWW_SDL_SOURCE_DIR)
  FetchContent_Declare(SDL3 SOURCE_DIR ${UTWW_SDL_SOURCE_DIR})
else()
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.22
    GIT_SHALLOW TRUE)
endif()
FetchContent_MakeAvailable(SDL3)

set(UTWW_SOURCES
  src/main.cpp
  src/platform/input.cpp
  src/render/vulkan_context.cpp)

if(ANDROID)
  add_library(main SHARED ${UTWW_SOURCES})
  target_link_libraries(main PRIVATE SDL3::SDL3 vulkan log android)
else()
  find_package(Vulkan REQUIRED)
  add_executable(UntilTheWorldWakes ${UTWW_SOURCES})
  target_link_libraries(UntilTheWorldWakes PRIVATE SDL3::SDL3 Vulkan::Vulkan)
  set_target_properties(UntilTheWorldWakes PROPERTIES WIN32_EXECUTABLE OFF)
  if(MSVC)
    target_compile_options(UntilTheWorldWakes PRIVATE /W4 /permissive-)
  endif()
endif()

foreach(t main UntilTheWorldWakes)
  if(TARGET ${t})
    target_include_directories(${t} PRIVATE src)
  endif()
endforeach()