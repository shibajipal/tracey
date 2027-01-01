cmake_minimum_required(VERSION 3.14)
project(tracey)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenMP REQUIRED)

include(FetchContent)
FetchContent_Declare(
  stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        master
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb)

add_executable(tracey src/main.cc src/stb_image_impl.cc)
target_include_directories(tracey PRIVATE src ${stb_SOURCE_DIR})
target_link_libraries(tracey PRIVATE OpenMP::OpenMP_CXX)

option(BUILD_SANDBOX "Build the SDL2 + ImGui sandbox GUI" ON)

if(BUILD_SANDBOX)
  if(WIN32 AND EXISTS "C:/msys64/ucrt64/lib/cmake/SDL2")
    list(APPEND CMAKE_PREFIX_PATH "C:/msys64/ucrt64")
  endif()

  find_package(SDL2 REQUIRED)

  include(FetchContent)
  FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE
  )
  FetchContent_MakeAvailable(imgui)

  add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
  )
  target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
  )
  target_link_libraries(imgui PUBLIC SDL2::SDL2)

  add_executable(sandbox src/sandbox_main.cc src/stb_image_impl.cc)
  target_include_directories(sandbox PRIVATE src ${stb_SOURCE_DIR})
  target_link_libraries(sandbox PRIVATE imgui SDL2::SDL2main SDL2::SDL2 OpenMP::OpenMP_CXX)

  if(WIN32 AND TARGET SDL2::SDL2)
    add_custom_command(TARGET sandbox POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL2::SDL2>
        $<TARGET_FILE_DIR:sandbox>
    )
  endif()
endif()
