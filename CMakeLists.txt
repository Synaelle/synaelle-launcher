# SPDX-License-Identifier: MIT
# Synaelle Launcher, a game launcher with launch options per game, and
# soverlay, the command that applies those options in any launcher.

cmake_minimum_required(VERSION 3.21)
# above the 2.7 of the Faugus fork that carried this name before, or pacman
# would never offer this one as an update
project(synaelle-launcher VERSION 0.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Network Widgets Svg)

# the options of a game and what they become at launch, without Qt
add_library(profile STATIC
  src/profile/fields.h
  src/profile/files.cpp
  src/profile/files.h
  src/profile/identity.cpp
  src/profile/identity.h
  src/profile/launch.cpp
  src/profile/launch.h
  src/profile/machine.cpp
  src/profile/machine.h
  src/profile/profile.cpp
  src/profile/profile.h
  src/profile/text.cpp
  src/profile/text.h)
target_include_directories(profile PUBLIC src)

add_executable(soverlay src/soverlay/main.cpp)
target_compile_definitions(soverlay PRIVATE APP_VERSION="${PROJECT_VERSION}")
# Steam starts it with its own older libraries in front of the system's, so
# the C++ runtime comes along inside it
target_link_options(soverlay PRIVATE -static-libstdc++ -static-libgcc)
target_link_libraries(soverlay PRIVATE profile)

# the games of Faugus and Steam, and the options they already have
add_library(library STATIC
  src/library/collection.cpp
  src/library/collection.h
  src/library/faugus.cpp
  src/library/faugus.h
  src/library/game.h
  src/library/goverlay.cpp
  src/library/goverlay.h
  src/library/import.cpp
  src/library/import.h
  src/library/launchers.cpp
  src/library/launchers.h
  src/library/playtime.cpp
  src/library/playtime.h
  src/library/releases.cpp
  src/library/releases.h
  src/library/session.cpp
  src/library/session.h
  src/library/shortcut.cpp
  src/library/shortcut.h
  src/library/steam.cpp
  src/library/steam.h
  src/library/tools.cpp
  src/library/tools.h
  src/library/umu.cpp
  src/library/umu.h
  src/library/vdf.cpp
  src/library/vdf.h)
target_link_libraries(library PUBLIC profile Qt6::Core Qt6::Gui Qt6::Network)
set_target_properties(library PROPERTIES AUTOMOC ON)

# the window and its parts, apart from main() so the tests can drive them
add_library(window STATIC
  src/window/controls.cpp
  src/window/controls.h
  src/window/dialogs.cpp
  src/window/dialogs.h
  src/window/gamelist.cpp
  src/window/gamelist.h
  src/window/look.cpp
  src/window/look.h
  src/window/mainwindow.cpp
  src/window/mainwindow.h
  src/window/options.cpp
  src/window/options.h
  src/window/page.cpp
  src/window/page.h
  src/window/placebar.cpp
  src/window/placebar.h
  src/window/prefs.cpp
  src/window/prefs.h
  src/window/preview.cpp
  src/window/preview.h
  src/window/store.cpp
  src/window/store.h)
set_target_properties(window PROPERTIES AUTOMOC ON)
target_link_libraries(window PUBLIC library Qt6::Widgets Qt6::Svg)

add_executable(synaelle-launcher
  resources/resources.qrc
  src/app/commands.cpp
  src/app/commands.h
  src/app/main.cpp)
set_target_properties(synaelle-launcher PROPERTIES AUTORCC ON)
target_compile_definitions(synaelle-launcher PRIVATE APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(synaelle-launcher PRIVATE window)

include(GNUInstallDirs)
install(TARGETS soverlay synaelle-launcher RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/synaelle-launcher.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/synaelle-launcher.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# the fonts and icons inside the program ask for their licences beside it
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/synaelle-launcher)
install(FILES resources/fonts/HankenGrotesk-OFL.txt resources/fonts/UbuntuMono-UFL.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/synaelle-launcher)
install(FILES resources/icons/LICENSE.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/synaelle-launcher
        RENAME Lucide-ISC.txt)

option(BUILD_TESTING "Build the tests" ON)
if(BUILD_TESTING)
  enable_testing()
  find_package(Qt6 REQUIRED COMPONENTS Test)
  foreach(name profile soverlay library session window)
    add_executable(${name}_test tests/${name}_test.cpp)
    set_target_properties(${name}_test PROPERTIES AUTOMOC ON)
    target_link_libraries(${name}_test PRIVATE window Qt6::Test)
    add_test(NAME ${name} COMMAND ${name}_test)
  endforeach()
  target_compile_definitions(soverlay_test PRIVATE SOVERLAY="$<TARGET_FILE:soverlay>")
  add_dependencies(soverlay_test soverlay)
  target_compile_definitions(session_test PRIVATE LAUNCHER="$<TARGET_FILE:synaelle-launcher>")
  add_dependencies(session_test soverlay synaelle-launcher)
  target_sources(window_test PRIVATE resources/resources.qrc)
  set_target_properties(window_test PROPERTIES AUTORCC ON)
  set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
