cmake_minimum_required(VERSION 3.22)
project(PonponNative VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(PonponNative WIN32
  src/main.cpp
  src/dx11_renderer.cpp
  src/ponpon_poses.cpp
  src/pet_controllers.cpp
  src/pet_eyes.cpp
  src/pet_state_machine.cpp
  src/file_drawer.cpp
  src/win_ole_drag.cpp
  src/win_drawer_ui.cpp
  src/break_together.cpp
  src/win_break_ui.cpp
  src/anti_distraction.cpp
  src/win_extension_bridge.cpp
  src/win_anti_distraction_ui.cpp
  src/reminders.cpp
  src/win_reminders_ui.cpp
  src/first_arrival.cpp
  src/win_first_arrival_ui.cpp
  resources/ponpon.rc
)

target_include_directories(PonponNative PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(PonponNative PRIVATE
  UNICODE
  _UNICODE
  WINVER=0x0A00
  _WIN32_WINNT=0x0A00
)

if(MINGW)
  target_compile_options(PonponNative PRIVATE
    -Wall
    -Wextra
    -Wno-missing-field-initializers
  )
  target_link_options(PonponNative PRIVATE
    -static
    -static-libgcc
    -static-libstdc++
    -mwindows
  )
elseif(MSVC)
  target_compile_options(PonponNative PRIVATE
    /W4
    /utf-8
  )
endif()

target_link_libraries(PonponNative PRIVATE
  d3d11
  dxgi
  dcomp
  dwmapi
  user32
  gdi32
  ole32
  ws2_32
  bcrypt
  uuid
  shell32
  advapi32
)

# Copy HLSL next to the executable for live shader iteration (also embedded in RCDATA 101)
add_custom_command(TARGET PonponNative POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PonponNative>/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/ponpon.hlsl"
    "$<TARGET_FILE_DIR:PonponNative>/shaders/ponpon.hlsl"
  COMMENT "Copying ponpon.hlsl alongside PonponNative.exe"
)
