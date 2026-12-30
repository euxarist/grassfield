cmake_minimum_required(VERSION 3.21)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/GrassfieldVersion.cmake) # VERSION at the repository root
project(grassfield-passwords VERSION ${GF_VERSION_NUMERIC} LANGUAGES CXX)
add_compile_definitions(GRASSFIELD_VERSION="${GF_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Grassfield Passwords (docs/specs/passwords.md; ADR-0114): the passwords of the Vault; packaged in grassfield-desktop.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
# Qt 6.10+ defines the private module targets (Qt6::GuiPrivate, linked below for windowchrome.h) only when asked for.
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)

# libsecret: the Vault (the Secret Service).
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
# The KeePass file (ADR-0120): its key, its ciphers and its codes from OpenSSL, its compression from zlib.
pkg_check_modules(CRYPTO REQUIRED IMPORTED_TARGET libcrypto>=3.2)
find_package(ZLIB REQUIRED)

# The rules, the CSV files, the Vault, the confirmation and the backend: shared by the app and its tests. The settings a window
# follows are read by Screenshot's own reader; the list is Messages', and the QR code of a setup key is made as the phone camera's.
add_library(grassfield-passwords-core STATIC
    src/passwordlogic.cpp src/passwordlogic.h
    src/otp.cpp src/otp.h
    src/otpmigration.cpp src/otpmigration.h
    src/otppicture.cpp src/otppicture.h
    src/csv.cpp src/csv.h
    src/vault.h src/secretvault.cpp src/secretvault.h
    src/confirmation.cpp src/confirmation.h
    src/tool.cpp src/tool.h
    src/passkeys.cpp src/passkeys.h
    src/kdbx.cpp src/kdbx.h
    src/kdbxentries.cpp src/kdbxentries.h
    src/syncplan.cpp src/syncplan.h
    src/sync.cpp src/sync.h
    src/synconce.cpp src/synconce.h
    src/devices.cpp src/devices.h
    src/codes.cpp src/codes.h
    src/passwordsapp.cpp src/passwordsapp.h
    ../messages/src/rowmodel.cpp ../messages/src/rowmodel.h
    ../phone-camera/src/code.cpp ../phone-camera/src/code.h
    ../screenshot/src/appearance.cpp ../screenshot/src/appearance.h)
target_include_directories(grassfield-passwords-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../messages/src ${CMAKE_CURRENT_SOURCE_DIR}/../screenshot/src ${CMAKE_CURRENT_SOURCE_DIR}/../../ui/i18n)
target_link_libraries(grassfield-passwords-core PUBLIC Qt6::Core Qt6::Gui Qt6::DBus PkgConfig::LIBSECRET PkgConfig::CRYPTO ZLIB::ZLIB)

add_executable(grassfield-passwords src/main.cpp src/passwordsinstance.h)
# windowchrome.h (ADR-0015): one Qt private header and the three xdg-toplevel-tag requests on libwayland-client.
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
target_link_libraries(grassfield-passwords PRIVATE grassfield-passwords-core Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)
target_compile_definitions(grassfield-passwords PRIVATE
    GRASSFIELD_PASSWORDS_QML_DIR="${CMAKE_INSTALL_PREFIX}/share/grassfield/passwords/qml")

install(TARGETS grassfield-passwords RUNTIME DESTINATION bin)
install(DIRECTORY qml/ DESTINATION share/grassfield/passwords/qml FILES_MATCHING PATTERN "*.qml" PATTERN "*.js")
install(FILES org.grassfield.Passwords.desktop DESTINATION share/applications)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../branding/icons/apps/org.grassfield.Passwords.svg
    DESTINATION share/icons/hicolor/scalable/apps)

# Unit tests (gtest), also run by scripts/dev/test.sh through build-direct.sh --tests.
find_package(GTest)
if(GTest_FOUND)
    enable_testing()
    add_executable(passwords-unit-tests
        ../../tests/unit/passwords/tst_passwordlogic.cpp
        ../../tests/unit/passwords/tst_otp.cpp
        ../../tests/unit/passwords/tst_otpmigration.cpp
        ../../tests/unit/passwords/tst_codes.cpp
        ../../tests/unit/passwords/tst_csv.cpp
        ../../tests/unit/passwords/tst_passwordsapp.cpp
        ../../tests/unit/passwords/tst_confirmation.cpp
        ../../tests/unit/passwords/tst_passkeys.cpp
        ../../tests/unit/passwords/tst_kdbx.cpp
        ../../tests/unit/passwords/tst_syncplan.cpp
        ../../tests/unit/passwords/tst_sync.cpp
        ../../tests/unit/passwords/tst_syncsimulation.cpp
        ../../tests/unit/passwords/tst_devices.cpp
        ../../tests/unit/passwords/tst_secretvault.cpp)
    target_link_libraries(passwords-unit-tests PRIVATE grassfield-passwords-core GTest::gtest)
    add_test(NAME passwords-unit-tests COMMAND passwords-unit-tests)
endif()
