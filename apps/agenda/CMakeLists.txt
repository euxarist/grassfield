cmake_minimum_required(VERSION 3.21)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/GrassfieldVersion.cmake) # VERSION at the repository root
project(grassfield-agenda VERSION ${GF_VERSION_NUMERIC} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt Core and Network, libsecret for the Vault, libical for the rules that repeat an event (ADR-0113): no window, no service.
find_package(Qt6 REQUIRED COMPONENTS Core Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
pkg_check_modules(LIBICAL REQUIRED IMPORTED_TARGET libical)

add_executable(grassfield-agenda
    src/main.cpp src/agenda.cpp src/agenda.h src/caldav.cpp src/caldav.h src/child.cpp src/child.h src/dav.cpp src/dav.h src/expand.cpp src/expand.h
    src/ical.cpp src/ical.h src/state.cpp src/state.h src/vault.cpp src/vault.h src/web.cpp src/web.h)
target_include_directories(grassfield-agenda PRIVATE src ..)
target_link_libraries(grassfield-agenda PRIVATE Qt6::Core Qt6::Network PkgConfig::LIBSECRET PkgConfig::LIBICAL)

# Run by the shell and Settings, never typed by the person: /usr/lib/grassfield, not bin.
install(TARGETS grassfield-agenda RUNTIME DESTINATION lib/grassfield)

find_package(GTest)
if(GTest_FOUND)
    enable_testing()
    add_executable(agenda-unit-tests ../../tests/unit/agenda/tst_ical.cpp ../../tests/unit/agenda/tst_expand.cpp ../../tests/unit/agenda/tst_dav.cpp
        ../../tests/unit/agenda/tst_web.cpp
        src/caldav.cpp src/dav.cpp src/expand.cpp src/ical.cpp src/state.cpp src/web.cpp)
    target_include_directories(agenda-unit-tests PRIVATE src ..)
    target_link_libraries(agenda-unit-tests PRIVATE Qt6::Core Qt6::Network PkgConfig::LIBICAL GTest::gtest GTest::gtest_main)
    add_test(NAME agenda-unit-tests COMMAND agenda-unit-tests)
endif()
