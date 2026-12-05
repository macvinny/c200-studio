cmake_minimum_required(VERSION 3.21)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
file(STRINGS VERSION C200_STUDIO_VERSION LIMIT_COUNT 1)
project(c200-studio VERSION "${C200_STUDIO_VERSION}" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Concurrent Gui Multimedia Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB c200-studio_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM c200-studio_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(c200-studio_core STATIC ${c200-studio_sources}
  vendor/c200/c200_controls.c vendor/c200/c200_fov.c vendor/c200/c200_vendor.c)
target_include_directories(c200-studio_core PUBLIC src PRIVATE vendor/c200)
target_link_libraries(c200-studio_core PUBLIC
  Qt6::Core Qt6::Concurrent Qt6::Gui Qt6::Multimedia Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(c200-studio_core PUBLIC -Wall -Wextra)

add_executable(c200-studio src/main.cpp src/resources.qrc)
target_compile_definitions(c200-studio PRIVATE C200_STUDIO_VERSION="${PROJECT_VERSION}")
target_link_libraries(c200-studio PRIVATE c200-studio_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_test(NAME papercraft_tests COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/papercraft_tests.sh"
  "${CMAKE_CURRENT_SOURCE_DIR}/share/install-papercraft")
set_tests_properties(papercraft_tests PROPERTIES SKIP_RETURN_CODE 77)
foreach(suite IN ITEMS camera desktop window)
  add_executable(${suite}_tests tests/${suite}_tests.cpp src/resources.qrc)
  target_link_libraries(${suite}_tests PRIVATE c200-studio_core Qt6::Test)
  add_test(NAME ${suite}_tests COMMAND ${suite}_tests)
  set_tests_properties(${suite}_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endforeach()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS c200-studio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/c200-studio.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/c200-studio.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES share/install-papercraft share/c200-studio.svg.tpl DESTINATION ${CMAKE_INSTALL_DATADIR}/c200-studio)
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/c200-studio)
install(FILES vendor/c200/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/c200-studio RENAME LICENSE-c200-tools)
