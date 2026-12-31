cmake_minimum_required(VERSION 3.21)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/GrassfieldVersion.cmake) # VERSION at the repository root
project(grassfield-phone-camera VERSION ${GF_VERSION_NUMERIC} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt Core, Gui (pictures and PDF) and Network (HTTPS), libcrypto for the certificate, PipeWire for a camera without the kernel's module
# (ADR-0119): no window, no service.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCRYPTO REQUIRED IMPORTED_TARGET libcrypto)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

set(sources src/certificate.cpp src/code.cpp src/desk.cpp src/documents.cpp src/gate.cpp src/loopback.cpp src/network.cpp src/picture.cpp
    src/request.cpp src/sandbox.cpp src/server.cpp src/show.cpp)

add_executable(grassfield-phone-camera src/main.cpp src/pipewirecamera.cpp ${sources})
target_include_directories(grassfield-phone-camera PRIVATE src ..)
target_link_libraries(grassfield-phone-camera PRIVATE Qt6::Core Qt6::Gui Qt6::Network PkgConfig::LIBCRYPTO PkgConfig::PIPEWIRE)

# Run by the shell, never typed by the person: /usr/lib/grassfield, not bin. The page is read when the program starts.
install(TARGETS grassfield-phone-camera RUNTIME DESTINATION lib/grassfield)
install(FILES page/index.html DESTINATION share/grassfield/phone-camera)

find_package(GTest)
if(GTest_FOUND)
    enable_testing()
    set(tests ../../tests/unit/phone-camera)
    add_executable(phone-camera-unit-tests ${tests}/tst_request.cpp ${tests}/tst_gate.cpp ${tests}/tst_desk.cpp ${tests}/tst_documents.cpp
        ${tests}/tst_picture.cpp ${tests}/tst_system.cpp ${sources})
    target_include_directories(phone-camera-unit-tests PRIVATE src ..)
    target_link_libraries(phone-camera-unit-tests PRIVATE Qt6::Core Qt6::Gui Qt6::Network PkgConfig::LIBCRYPTO GTest::gtest GTest::gtest_main)
    add_test(NAME phone-camera-unit-tests COMMAND phone-camera-unit-tests)
endif()
