cmake_minimum_required(VERSION 3.16)
project(tailnet VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
option(BUILD_TESTS "Build the tests" OFF)

find_package(Qt5 REQUIRED COMPONENTS Core Gui Network Qml Quick)

add_library(backend STATIC src/status.cpp src/backend.cpp)
target_include_directories(backend PUBLIC src)
target_link_libraries(backend PUBLIC Qt5::Core PRIVATE Qt5::Network)
target_compile_options(backend PRIVATE -Wall -Wextra)

add_executable(tailnet src/main.cpp)
target_link_libraries(tailnet backend Qt5::Gui Qt5::Qml Qt5::Quick)

# A click package is installed flat: everything lives below its root folder.
set(CLICK_ARCH "$ENV{ARCH}")
set(CLICK_FRAMEWORK "$ENV{SDK_FRAMEWORK}")
configure_file(manifest.json.in manifest.json @ONLY)
install(TARGETS tailnet DESTINATION /)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/manifest.json
    tailnet.apparmor tailnet.desktop DESTINATION /)
install(DIRECTORY qml assets DESTINATION /)
install(PROGRAMS helper/service.sh DESTINATION /helper)
if(NOT BUILD_TESTS)
    install(PROGRAMS vendor/tailscale vendor/tailscaled DESTINATION /bin)
    install(FILES vendor/LICENSE.tailscale DESTINATION /)
endif()

if(BUILD_TESTS)
    find_package(Qt5 REQUIRED COMPONENTS Test)
    enable_testing()
    foreach(name status backend)
        add_executable(tst_${name} tests/tst_${name}.cpp)
        target_link_libraries(tst_${name} backend Qt5::Test)
        target_compile_definitions(tst_${name} PRIVATE FAKE_DIR="${CMAKE_SOURCE_DIR}/tests/fake")
        add_test(NAME ${name} COMMAND tst_${name})
    endforeach()
    add_executable(e2e tests/e2e.cpp)
    target_link_libraries(e2e backend)
endif()
