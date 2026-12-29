cmake_minimum_required(VERSION 3.21)

project(virtual_tractor_engineering_lab
    VERSION 0.7.0
    DESCRIPTION "Virtual Tractor Engineering Lab P7 storage and distribution"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VTEL_ENABLE_SANITIZERS
    "Enable AddressSanitizer and UndefinedBehaviorSanitizer on supported compilers"
    OFF)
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

set(FREERTOS_KERNEL_DIR ${CMAKE_SOURCE_DIR}/third_party/freertos-kernel)
add_library(freertos_kernel STATIC
    ${FREERTOS_KERNEL_DIR}/tasks.c
    ${FREERTOS_KERNEL_DIR}/queue.c
    ${FREERTOS_KERNEL_DIR}/list.c
    ${FREERTOS_KERNEL_DIR}/timers.c
    ${FREERTOS_KERNEL_DIR}/event_groups.c
    ${FREERTOS_KERNEL_DIR}/stream_buffer.c
    ${FREERTOS_KERNEL_DIR}/portable/MemMang/heap_4.c
    ${FREERTOS_KERNEL_DIR}/portable/ThirdParty/GCC/Posix/port.c
    ${FREERTOS_KERNEL_DIR}/portable/ThirdParty/GCC/Posix/utils/wait_for_event.c
)
target_include_directories(freertos_kernel SYSTEM PUBLIC
    ${CMAKE_SOURCE_DIR}/embedded/freertos/include
    ${FREERTOS_KERNEL_DIR}/include
    ${FREERTOS_KERNEL_DIR}/portable/ThirdParty/GCC/Posix
)
target_compile_definitions(freertos_kernel PUBLIC _GNU_SOURCE)
target_link_libraries(freertos_kernel PUBLIC Threads::Threads)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    if(VTEL_ENABLE_SANITIZERS)
        target_compile_options(freertos_kernel PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
        )
    endif()
endif()

set(VTEL_INCLUDE_DIRS
    ${CMAKE_SOURCE_DIR}/common/include
    ${CMAKE_SOURCE_DIR}/tractor-simulator/include
    ${CMAKE_SOURCE_DIR}/virtual-hardware/include
    ${CMAKE_SOURCE_DIR}/embedded/common/include
    ${CMAKE_SOURCE_DIR}/embedded/engine-ecu/include
    ${CMAKE_SOURCE_DIR}/embedded/transmission-ecu/include
    ${CMAKE_SOURCE_DIR}/embedded/hydraulic-ecu/include
    ${CMAKE_SOURCE_DIR}/embedded/vehicle-control-unit/include
    ${CMAKE_SOURCE_DIR}/embedded/freertos/include
    ${CMAKE_SOURCE_DIR}/communication/virtual-can/include
    ${CMAKE_SOURCE_DIR}/communication/j1939/include
    ${CMAKE_SOURCE_DIR}/communication/uds/include
    ${CMAKE_SOURCE_DIR}/communication/isobus/include
    ${CMAKE_SOURCE_DIR}/communication/socketcan/include
    ${CMAKE_SOURCE_DIR}/realtime-lab/include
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
    embedded/transmission-ecu/src/transmission_ecu.cpp
    embedded/hydraulic-ecu/src/hydraulic_ecu.cpp
    embedded/vehicle-control-unit/src/vehicle_control_unit.cpp
    embedded/freertos/src/freertos_engine_target.cpp
    communication/virtual-can/src/can_codec.cpp
    communication/virtual-can/src/virtual_can_bus.cpp
    communication/virtual-can/src/protocol_frames.cpp
    communication/j1939/src/j1939.cpp
    communication/uds/src/uds.cpp
    communication/isobus/src/isobus.cpp
    communication/socketcan/src/socketcan_adapter.cpp
    runtime/src/laboratory.cpp
)
target_include_directories(vtel_p1 PUBLIC ${VTEL_INCLUDE_DIRS})
target_link_libraries(vtel_p1 PUBLIC vtel_build_flags freertos_kernel)
target_compile_features(vtel_p1 PUBLIC cxx_std_17)

add_library(vtel_p2
    common/src/json_util.cpp
    common/src/ndjson_transport.cpp
    common/src/storage_path.cpp
    ingest-node/src/ingest_node.cpp
    processing-node/src/processing_node.cpp
    storage-node/sqlite/sqlite_storage.cpp
    storage-node/src/spdk_capability.cpp
    control-center/src/control_center.cpp
    api-gateway/src/api_service.cpp
    api-gateway/src/http_server.cpp
    runtime/src/pipeline_runtime.cpp
    runtime/src/node_process.cpp
    runtime/src/node_supervisor.cpp
    realtime-lab/src/rt_capability.cpp
    realtime-lab/src/scheduler_model.cpp
    realtime-lab/src/inversion_model.cpp
    realtime-lab/src/metrics.cpp
    realtime-lab/src/posix_thread.cpp
    realtime-lab/src/native_experiment.cpp
    realtime-lab/src/freertos_host_experiment.cpp
    realtime-lab/src/experiment_controller.cpp
    realtime-lab/src/lab_runner.cpp
    realtime-lab/src/realtime_report.cpp
)
target_include_directories(vtel_p2 PUBLIC ${VTEL_INCLUDE_DIRS})
target_include_directories(vtel_p2 PRIVATE ${CMAKE_SOURCE_DIR}/realtime-lab/src)
target_link_libraries(vtel_p2 PUBLIC vtel_p1 sqlite3 Threads::Threads)
target_compile_features(vtel_p2 PUBLIC cxx_std_17)

add_executable(engine_scenario runtime/src/engine_scenario.cpp)
target_link_libraries(engine_scenario PRIVATE vtel_p1)

add_executable(lab_runtime runtime/src/lab_runtime.cpp)
target_link_libraries(lab_runtime PRIVATE vtel_p2 Threads::Threads)

add_executable(p4_target_report runtime/src/p4_target_report.cpp)
target_link_libraries(p4_target_report PRIVATE vtel_p1)

add_executable(p5_protocol_report runtime/src/p5_protocol_report.cpp)
target_link_libraries(p5_protocol_report PRIVATE vtel_p1)

add_executable(p6_realtime_report runtime/src/p6_realtime_report.cpp)
target_link_libraries(p6_realtime_report PRIVATE vtel_p2)

add_executable(p7_storage_report runtime/src/p7_storage_report.cpp)
target_link_libraries(p7_storage_report PRIVATE vtel_p2)

add_executable(vtel_ingest_node ingest-node/src/ingest_main.cpp)
target_link_libraries(vtel_ingest_node PRIVATE vtel_p2)

add_executable(vtel_processing_node processing-node/src/processing_main.cpp)
target_link_libraries(vtel_processing_node PRIVATE vtel_p2)

add_executable(vtel_storage_node storage-node/src/storage_main.cpp)
target_link_libraries(vtel_storage_node PRIVATE vtel_p2)

add_executable(p6_freertos_experiment
    runtime/src/p6_freertos_experiment.cpp
    embedded/freertos/src/freertos_sched_experiment.cpp
)
target_include_directories(p6_freertos_experiment PRIVATE ${VTEL_INCLUDE_DIRS})
target_link_libraries(p6_freertos_experiment PRIVATE vtel_build_flags freertos_kernel Threads::Threads pthread)
target_compile_features(p6_freertos_experiment PRIVATE cxx_std_17)

enable_testing()
add_subdirectory(tests)
