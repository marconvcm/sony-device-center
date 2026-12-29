cmake_minimum_required(VERSION 3.14)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(SonyBridgeTests LANGUAGES CXX)
    include(CTest)
endif()

if(NOT BUILD_TESTING)
    return()
endif()

find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(Catch2
        URL https://codeload.github.com/catchorg/Catch2/tar.gz/refs/tags/v3.8.1
        URL_HASH SHA256=18b3f70ac80fccc340d8c6ff0f339b2ae64944782f8d2fca2bd705cf47cadb79
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

find_package(Threads REQUIRED)
include(Catch)

if(NOT TARGET sony-transport)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../libs/sony-transport" "${CMAKE_CURRENT_BINARY_DIR}/libs/sony-transport")
endif()

if(NOT TARGET sony-protocol)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../libs/sony-protocol" "${CMAKE_CURRENT_BINARY_DIR}/libs/sony-protocol")
endif()

if(NOT TARGET sony-core)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../libs/sony-core" "${CMAKE_CURRENT_BINARY_DIR}/libs/sony-core")
endif()

set(SONYBRIDGE_CLIENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Client")

add_executable(sony-protocol-tests
    protocol/FrameCodecTests.cpp
    protocol/SonyProtocolSessionTests.cpp
    protocol/ProtocolV1Tests.cpp
    protocol/ProtocolV2Tests.cpp
    protocol/DeviceProfileTests.cpp
    protocol/CapabilityDiscoveryTests.cpp
    protocol/DeviceStateTests.cpp
    protocol/DeviceEventDispatcherTests.cpp
    protocol/SonyErrorTests.cpp
    protocol/CommandSerializerTests.cpp
    protocol/BluetoothWrapperTests.cpp
    "${SONYBRIDGE_CLIENT_DIR}/CommandSerializer.cpp"
    "${SONYBRIDGE_CLIENT_DIR}/ByteMagic.cpp"
    "${SONYBRIDGE_CLIENT_DIR}/BluetoothWrapper.cpp"
    "${SONYBRIDGE_CLIENT_DIR}/Headphones.cpp"
)
target_compile_features(sony-protocol-tests PRIVATE cxx_std_20)
target_include_directories(sony-protocol-tests PRIVATE "${SONYBRIDGE_CLIENT_DIR}")
target_link_libraries(sony-protocol-tests PRIVATE Catch2::Catch2WithMain Threads::Threads sony-transport sony-protocol)
catch_discover_tests(sony-protocol-tests PROPERTIES TIMEOUT 10)

add_executable(sony-transport-tests
    transport/FakeTransportTests.cpp
    transport/TransportAdapterTests.cpp
    transport/LoggerTests.cpp
    transport/SonyDeviceFilterTests.cpp
    "${SONYBRIDGE_CLIENT_DIR}/CommandSerializer.cpp"
    "${SONYBRIDGE_CLIENT_DIR}/ByteMagic.cpp"
    "${SONYBRIDGE_CLIENT_DIR}/BluetoothWrapper.cpp"
)
target_compile_features(sony-transport-tests PRIVATE cxx_std_20)
if(APPLE)
    target_sources(sony-transport-tests PRIVATE transport/MacOSBluetoothLifecycleTests.mm)
endif()
target_include_directories(sony-transport-tests PRIVATE "${SONYBRIDGE_CLIENT_DIR}")
target_link_libraries(sony-transport-tests PRIVATE Catch2::Catch2WithMain Threads::Threads sony-transport sony-protocol)
catch_discover_tests(sony-transport-tests PROPERTIES TIMEOUT 10)

add_executable(sony-core-tests
    core/SonyDeviceTests.cpp
    core/IpcProtocolTests.cpp
    core/ReliabilityTests.cpp
    core/ProtocolSafetyTests.cpp
)
target_compile_features(sony-core-tests PRIVATE cxx_std_20)
target_link_libraries(sony-core-tests PRIVATE Catch2::Catch2WithMain Threads::Threads sony-transport sony-protocol sony-core)
# V1 lifecycle cases intentionally leave some queries unanswered and spend
# about nine seconds in protocol timeouts. Allow headroom on slower runners
# (see #62); the protocol's own request deadlines remain unchanged.
catch_discover_tests(sony-core-tests PROPERTIES TIMEOUT 30)

# Exercise native Linux socket ownership and SIGPIPE without a Bluetooth adapter.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(sony-ipc-accept-tests core/IpcAcceptFailureTests.cpp)
    target_link_libraries(sony-ipc-accept-tests PRIVATE sony-core)
    target_link_options(sony-ipc-accept-tests PRIVATE "-Wl,--wrap=accept")
    add_test(NAME IpcAcceptExhaustionRecovery COMMAND sony-ipc-accept-tests)
    set_tests_properties(IpcAcceptExhaustionRecovery PROPERTIES TIMEOUT 10)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NATIVE_DBUS QUIET dbus-1)
    endif()
    find_library(NATIVE_BLUETOOTH_LIB NAMES bluetooth)
    if(NATIVE_DBUS_FOUND AND NATIVE_BLUETOOTH_LIB)
        add_executable(sony-linux-socket-tests
            transport/LinuxBluetoothConnectorTests.cpp
            "${SONYBRIDGE_CLIENT_DIR}/linux/LinuxBluetoothConnector.cpp")
        target_compile_features(sony-linux-socket-tests PRIVATE cxx_std_20)
        target_include_directories(sony-linux-socket-tests PRIVATE
            "${SONYBRIDGE_CLIENT_DIR}" ${NATIVE_DBUS_INCLUDE_DIRS})
        target_link_libraries(sony-linux-socket-tests PRIVATE ${NATIVE_BLUETOOTH_LIB})
        target_link_options(sony-linux-socket-tests PRIVATE
            "-Wl,--wrap=socket,--wrap=bind,--wrap=connect,--wrap=setsockopt")
        add_test(NAME LinuxBluetoothSocketSafety COMMAND sony-linux-socket-tests)
        set_tests_properties(LinuxBluetoothSocketSafety PROPERTIES TIMEOUT 10)

        add_executable(sony-linux-adapter-tests
            transport/LinuxAdapterSelectionTests.cpp
            "${SONYBRIDGE_CLIENT_DIR}/linux/DBusHelper.cpp")
        target_compile_features(sony-linux-adapter-tests PRIVATE cxx_std_20)
        target_include_directories(sony-linux-adapter-tests PRIVATE
            "${SONYBRIDGE_CLIENT_DIR}" ${NATIVE_DBUS_INCLUDE_DIRS})
        target_link_libraries(sony-linux-adapter-tests PRIVATE
            ${NATIVE_BLUETOOTH_LIB} ${NATIVE_DBUS_LINK_LIBRARIES})
        target_link_options(sony-linux-adapter-tests PRIVATE
            "-Wl,--wrap=hci_for_each_dev,--wrap=hci_open_dev,--wrap=hci_close_dev"
            "-Wl,--wrap=hci_devba,--wrap=ioctl,--wrap=sdp_connect")
        add_test(NAME LinuxBluetoothAdapterSelection COMMAND sony-linux-adapter-tests)
        set_tests_properties(LinuxBluetoothAdapterSelection PROPERTIES TIMEOUT 10)
    endif()
endif()
