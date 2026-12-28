cmake_minimum_required(VERSION 3.21)

project(virtual_tractor_engineering_lab
    VERSION 0.3.0
    DESCRIPTION "Virtual Tractor Engineering Lab P3 Firefox laboratory"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VTEL_ENABLE_SANITIZERS
    "Enable AddressSanitizer and UndefinedBehaviorSanitizer on supported compilers"
    ON)
option(VTEL_WARNINGS_AS_ERRORS
    "Treat compiler warnings as errors"
    ON)

add_library(vtel_build_flags INTERFACE)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(vtel_build_flags INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
    )

    if(VTEL_WARNINGS_AS_ERRORS)
        target_compile_options(vtel_build_flags INTERFACE -Werror)
    endif()

    if(VTEL_ENABLE_SANITIZERS)
        target_compile_options(vtel_build_flags INTERFACE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
        )
        target_link_options(vtel_build_flags INTERFACE
            -fsanitize=address,undefined
        )
    endif()
endif()

add_library(sqlite3 STATIC third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3 SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party/sqlite)
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION)
find_package(Threads REQUIRED)
target_link_libraries(sqlite3 PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

set(VTEL_INCLUDE_DIRS
    ${CMAKE_SOURCE_DIR}/common/include
    ${CMAKE_SOURCE_DIR}/tractor-simulator/include
    ${CMAKE_SOURCE_DIR}/virtual-hardware/include
    ${CMAKE_SOURCE_DIR}/embedded/engine-ecu/include
    ${CMAKE_SOURCE_DIR}/communication/virtual-can/include
    ${CMAKE_SOURCE_DIR}/runtime/include
    ${CMAKE_SOURCE_DIR}/ingest-node/include
    ${CMAKE_SOURCE_DIR}/processing-node/include
    ${CMAKE_SOURCE_DIR}/storage-node/include
    ${CMAKE_SOURCE_DIR}/control-center/include
    ${CMAKE_SOURCE_DIR}/api-gateway/include
)

add_library(vtel_p1
    tractor-simulator/src/plant.cpp
    virtual-hardware/src/hal.cpp
    embedded/engine-ecu/src/engine_ecu.cpp
    communication/virtual-can/src/can_codec.cpp
    communication/virtual-can/src/virtual_can_bus.cpp
    runtime/src/laboratory.cpp
)
target_include_directories(vtel_p1 PUBLIC ${VTEL_INCLUDE_DIRS})
target_link_libraries(vtel_p1 PUBLIC vtel_build_flags)
target_compile_features(vtel_p1 PUBLIC cxx_std_17)

add_library(vtel_p2
    common/src/json_util.cpp
    ingest-node/src/ingest_node.cpp
    processing-node/src/processing_node.cpp
    storage-node/sqlite/sqlite_storage.cpp
    control-center/src/control_center.cpp
    api-gateway/src/api_service.cpp
    api-gateway/src/http_server.cpp
    runtime/src/pipeline_runtime.cpp
)
target_include_directories(vtel_p2 PUBLIC ${VTEL_INCLUDE_DIRS})
target_link_libraries(vtel_p2 PUBLIC vtel_p1 sqlite3)
target_compile_features(vtel_p2 PUBLIC cxx_std_17)

add_executable(engine_scenario runtime/src/engine_scenario.cpp)
target_link_libraries(engine_scenario PRIVATE vtel_p1)

add_executable(lab_runtime runtime/src/lab_runtime.cpp)
target_link_libraries(lab_runtime PRIVATE vtel_p2 Threads::Threads)

enable_testing()
add_subdirectory(tests)
