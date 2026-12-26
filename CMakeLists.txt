# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.21)
project(bunnymix VERSION 1.4.1 LANGUAGES C CXX)
# Shown in the app next to the version number; empty for a stable release.
set(BM_RELEASE_LABEL "" CACHE STRING "Pre-release label shown after the version (empty for a stable release)")
if(BM_RELEASE_LABEL)
  set(BM_DISPLAY_VERSION "${PROJECT_VERSION}-${BM_RELEASE_LABEL}")
else()
  set(BM_DISPLAY_VERSION "${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(BM_BUILD_GUI   "Build the Qt Quick user interface" ON)
option(BM_BUILD_TESTS "Build unit tests" ON)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3>=1.0)
pkg_check_modules(RNNOISE QUIET IMPORTED_TARGET rnnoise>=0.2)
if(NOT RNNOISE_FOUND)
  # Arch builds rnnoise from git, and its rnnoise.pc says "Version: unknown",
  # which no version check can pass. Accept any rnnoise then: the build still
  # needs the 0.2 API (rnnoise_get_frame_size) and fails clearly without it.
  pkg_check_modules(RNNOISE REQUIRED IMPORTED_TARGET rnnoise)
  message(STATUS "rnnoise version '${RNNOISE_VERSION}' cannot be compared; using it as is")
endif()
find_package(nlohmann_json 3.10 REQUIRED)
find_package(Threads REQUIRED)

set(BM_WARNINGS -Wall -Wextra -Wno-missing-field-initializers)

# ---- DSP + mixer core: no PipeWire, no Qt (unit-testable) -------------------
add_library(bm_core STATIC
  src/dsp/denoise.cpp
  src/dsp/voice_chain.cpp
  src/core/params.cpp
  src/core/default_device.cpp
  src/core/mixer.cpp
  src/core/session.cpp
  src/core/mic_scope.cpp)
target_include_directories(bm_core PUBLIC src)
target_link_libraries(bm_core PUBLIC PkgConfig::RNNOISE nlohmann_json::nlohmann_json)
target_compile_options(bm_core PRIVATE ${BM_WARNINGS})
set_target_properties(bm_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- PipeWire engine ----------------------------------------------------------
add_library(bm_engine STATIC src/core/pw_engine.cpp)
target_link_libraries(bm_engine PUBLIC bm_core PkgConfig::PIPEWIRE Threads::Threads)
target_compile_options(bm_engine PRIVATE ${BM_WARNINGS} -Wno-pedantic)

# ---- Headless engine / CLI -----------------------------------------------------
add_executable(bunnymix-engine src/tools/headless_main.cpp)
target_link_libraries(bunnymix-engine PRIVATE bm_engine)
target_compile_options(bunnymix-engine PRIVATE ${BM_WARNINGS})

# ---- Offline processor (WAV in -> WAV out through a voice chain) ----------------
add_executable(bunnymix-offline src/tools/offline_main.cpp src/tools/wav.cpp)
target_link_libraries(bunnymix-offline PRIVATE bm_core)
target_compile_options(bunnymix-offline PRIVATE ${BM_WARNINGS})

# Measures the real delay of an audio path in the PipeWire graph.
add_executable(bunnymix-latency src/tools/latency_main.cpp)
target_link_libraries(bunnymix-latency PRIVATE PkgConfig::PIPEWIRE)

install(TARGETS bunnymix-engine bunnymix-offline bunnymix-latency RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# ---- GUI ------------------------------------------------------------------------
if(BM_BUILD_GUI)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
  if(BM_BUILD_TESTS)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  endif()
  qt_standard_project_setup()
  # All dependencies live in system library paths; no RPATH in installed binaries.
  set(CMAKE_SKIP_INSTALL_RPATH ON)
  set(CMAKE_AUTORCC ON)
  qt_add_executable(bunnymix
    src/app/main.cpp
    src/app/controller.cpp
    src/app/controller.h
    src/app/mic_visualizer.cpp
    src/app/mic_visualizer.h
    src/app/tray.cpp
    src/app/tray.h
    src/app/theme_store.cpp
    src/app/theme_store.h
    src/app/frame_item.cpp
    src/app/frame_item.h
    src/app/pattern_provider.h
    resources.qrc)
  target_link_libraries(bunnymix PRIVATE bm_engine Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)
  target_compile_options(bunnymix PRIVATE ${BM_WARNINGS})
  target_compile_definitions(bunnymix PRIVATE BM_VERSION="${BM_DISPLAY_VERSION}")
  install(TARGETS bunnymix RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  # SweetCandy is the app's name; the binary keeps its old name so scripts and
  # saved autostart entries go on working, and `sweetcandy` is a link to it.
  install(CODE "file(CREATE_LINK bunnymix \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/sweetcandy\" SYMBOLIC)")
  install(FILES packaging/sweetcandy.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES assets/icons/sweetcandy.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  foreach(px 16 24 32 48 64 128 256 512)   # for launchers that do not draw SVG icons
    install(FILES packaging/icons/${px}x${px}/sweetcandy.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${px}x${px}/apps)
  endforeach()
endif()

install(FILES packaging/systemd/bunnymix-engine.service DESTINATION lib/systemd/user)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/bunnymix OPTIONAL)

# ---- Tests ------------------------------------------------------------------------
if(BM_BUILD_TESTS)
  enable_testing()
  add_executable(test_dsp tests/test_dsp.cpp)
  target_include_directories(test_dsp PRIVATE tests)
  target_link_libraries(test_dsp PRIVATE bm_core)
  add_test(NAME dsp COMMAND test_dsp)

  add_executable(test_mixer tests/test_mixer.cpp)
  target_include_directories(test_mixer PRIVATE tests)
  target_link_libraries(test_mixer PRIVATE bm_core)
  add_test(NAME mixer COMMAND test_mixer)

  add_executable(test_desktop tests/test_desktop.cpp)
  target_include_directories(test_desktop PRIVATE tests)
  target_link_libraries(test_desktop PRIVATE bm_core)
  add_test(NAME desktop COMMAND test_desktop)

  add_executable(test_scope tests/test_scope.cpp)
  target_include_directories(test_scope PRIVATE tests)
  target_link_libraries(test_scope PRIVATE bm_core)
  add_test(NAME scope COMMAND test_scope)

  if(BM_BUILD_GUI)
    add_executable(test_controller tests/test_controller.cpp src/app/controller.cpp src/app/controller.h tests/test_icon.qrc)
    target_include_directories(test_controller PRIVATE tests src)
    target_link_libraries(test_controller PRIVATE bm_engine Qt6::Core Qt6::Gui Qt6::Qml)
    target_compile_definitions(test_controller PRIVATE BM_VERSION="${BM_DISPLAY_VERSION}")
    add_test(NAME controller COMMAND test_controller)

    add_executable(test_theme tests/test_theme.cpp src/app/theme_store.cpp src/app/theme_store.h)
    target_include_directories(test_theme PRIVATE tests src)
    target_link_libraries(test_theme PRIVATE bm_core Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus Qt6::Test)
    target_compile_definitions(test_theme PRIVATE BM_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME theme COMMAND test_theme)

    # the whole window, offscreen: every page, size and option of the look
    add_executable(test_ui tests/test_ui.cpp src/app/controller.cpp src/app/controller.h src/app/mic_visualizer.cpp src/app/mic_visualizer.h
                   src/app/theme_store.cpp src/app/theme_store.h src/app/frame_item.cpp src/app/frame_item.h resources.qrc)
    target_include_directories(test_ui PRIVATE src)
    target_link_libraries(test_ui PRIVATE bm_engine Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Test)
    target_compile_definitions(test_ui PRIVATE BM_VERSION="${BM_DISPLAY_VERSION}")
    foreach(part pages sizes scaled looks1 looks2 looks3)
      add_test(NAME ui-${part} COMMAND test_ui ${part})
      set_tests_properties(ui-${part} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
  endif()
endif()
