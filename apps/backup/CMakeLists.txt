cmake_minimum_required(VERSION 3.21)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/GrassfieldVersion.cmake) # VERSION at the repository root
project(grassfield-backup VERSION ${GF_VERSION_NUMERIC} LANGUAGES CXX)
add_compile_definitions(GRASSFIELD_VERSION="${GF_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Qt Core and D-Bus, and libsecret for the Vault (ADR-0104): no window. restic is a program it runs, not a library.
find_package(Qt6 REQUIRED COMPONENTS Core DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)

add_executable(grassfield-backup
    src/main.cpp src/engine.cpp src/engine.h src/logic.cpp src/logic.h src/places.cpp src/places.h
    src/placing.cpp src/placing.h
    src/restic.cpp src/restic.h src/state.cpp src/state.h src/vault.cpp src/vault.h ../ongoing.h)
target_include_directories(grassfield-backup PRIVATE src .. ../../ui/i18n)
target_link_libraries(grassfield-backup PRIVATE Qt6::Core Qt6::DBus PkgConfig::LIBSECRET)

# Run by its units, Settings and Files, never typed by the person: /usr/lib/grassfield, not bin.
install(TARGETS grassfield-backup RUNTIME DESTINATION lib/grassfield)

find_package(GTest)
if(GTest_FOUND)
    enable_testing()
    add_executable(backup-unit-tests ../../tests/unit/backup/tst_logic.cpp ../../tests/unit/backup/tst_placing.cpp
        src/logic.cpp src/placing.cpp)
    target_include_directories(backup-unit-tests PRIVATE src)
    target_link_libraries(backup-unit-tests PRIVATE Qt6::Core GTest::gtest GTest::gtest_main)
    add_test(NAME backup-unit-tests COMMAND backup-unit-tests)
endif()
