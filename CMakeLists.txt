cmake_minimum_required(VERSION 3.21)
project(wirebench VERSION 0.12.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB wirebench_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM wirebench_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(wirebench_core STATIC ${wirebench_sources})
target_include_directories(wirebench_core PUBLIC src)
target_compile_definitions(wirebench_core PUBLIC WIREBENCH_VERSION="${PROJECT_VERSION}")
target_link_libraries(wirebench_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(wirebench_core PUBLIC -Wall -Wextra)

add_executable(wirebench src/main.cpp src/resources.qrc)
target_link_libraries(wirebench PRIVATE wirebench_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(wirebench_tests tests/wirebench_tests.cpp src/resources.qrc)
target_link_libraries(wirebench_tests PRIVATE wirebench_core Qt6::Test)
add_test(NAME wirebench_tests COMMAND wirebench_tests)
set_tests_properties(wirebench_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME matrix COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/matrix.py $<TARGET_FILE:wirebench>)
  add_test(NAME names COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/names.py $<TARGET_FILE:wirebench>)
  add_test(NAME hipot COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/hipot.py
           $<TARGET_FILE:wirebench> ${CMAKE_CURRENT_SOURCE_DIR}/tests/hipot-example.txt)
  add_test(NAME ctl COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/ctl.py $<TARGET_FILE:wirebench>)
  find_program(LUA51 lua5.1)
  if(LUA51)
    add_test(NAME capture COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/capture.py
             $<TARGET_FILE:wirebench> ${CMAKE_CURRENT_SOURCE_DIR}/tests/example.txt)
    add_test(NAME coils COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/coils.py
             $<TARGET_FILE:wirebench> ${CMAKE_CURRENT_SOURCE_DIR}/tests/example.txt)
  endif()
endif()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS wirebench RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/wirebench.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/wirebench.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
install(FILES share/wirebench.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/wirebench)
install(FILES standalone/WBCOIL.CMP standalone/WBREAD.LUA HARDWARE.md DESTINATION ${CMAKE_INSTALL_DATADIR}/wirebench)
