cmake_minimum_required(VERSION 3.21)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/GrassfieldVersion.cmake) # VERSION at the repository root
project(grassfield-phone VERSION ${GF_VERSION_NUMERIC} LANGUAGES CXX)
add_compile_definitions(GRASSFIELD_VERSION="${GF_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Grassfield Phone (docs/specs/phone.md; ADR-0112): a call placed by a phone; packaged in grassfield-desktop.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
# Qt 6.10+ defines the private module targets (Qt6::GuiPrivate, linked below for windowchrome.h) only when asked for.
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)

# What the answers of grassfield-connect become, and the backend: shared by the app and its tests. The settings a window
# follows are read by Screenshot's own reader.
add_library(grassfield-phone-core STATIC
    src/phonelogic.cpp src/phonelogic.h
    src/phoneapp.cpp src/phoneapp.h
    ../screenshot/src/appearance.cpp ../screenshot/src/appearance.h)
target_include_directories(grassfield-phone-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../screenshot/src ${CMAKE_CURRENT_SOURCE_DIR}/../../ui/i18n)
target_link_libraries(grassfield-phone-core PUBLIC Qt6::Core Qt6::Gui Qt6::DBus)

add_executable(grassfield-phone src/main.cpp src/phoneinstance.h)
# windowchrome.h (ADR-0015): one Qt private header and the three xdg-toplevel-tag requests on libwayland-client.
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
target_link_libraries(grassfield-phone PRIVATE grassfield-phone-core Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)
target_compile_definitions(grassfield-phone PRIVATE
    GRASSFIELD_PHONE_QML_DIR="${CMAKE_INSTALL_PREFIX}/share/grassfield/phone/qml")

install(TARGETS grassfield-phone RUNTIME DESTINATION bin)
install(DIRECTORY qml/ DESTINATION share/grassfield/phone/qml FILES_MATCHING PATTERN "*.qml" PATTERN "*.js")
install(FILES org.grassfield.Phone.desktop DESTINATION share/applications)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../branding/icons/apps/org.grassfield.Phone.svg
    DESTINATION share/icons/hicolor/scalable/apps)

# Unit tests (gtest), also run by scripts/dev/test.sh through build-direct.sh --tests.
find_package(GTest)
if(GTest_FOUND)
    enable_testing()
    add_executable(phone-unit-tests
        ../../tests/unit/phone/tst_phonelogic.cpp
        ../../tests/unit/phone/tst_phoneapp.cpp)
    target_link_libraries(phone-unit-tests PRIVATE grassfield-phone-core GTest::gtest)
    add_test(NAME phone-unit-tests COMMAND phone-unit-tests)
endif()
