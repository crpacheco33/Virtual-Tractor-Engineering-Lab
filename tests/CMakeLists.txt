add_executable(p0_smoke smoke/p0_smoke.cpp)
target_link_libraries(p0_smoke PRIVATE vtel_build_flags)
target_compile_features(p0_smoke PRIVATE cxx_std_17)
add_test(NAME p0_smoke COMMAND p0_smoke)

add_executable(vtel_unit_tests
    unit/test_main.cpp
    unit/test_clock_and_plant.cpp
    unit/test_hal_and_can.cpp
    unit/test_ecu_and_isolation.cpp
    unit/test_p2_pipeline.cpp
    unit/test_p4_embedded.cpp
    unit/test_p5_protocols.cpp
    unit/test_p6_realtime.cpp
    unit/test_p7_distribution.cpp
)
target_link_libraries(vtel_unit_tests PRIVATE vtel_p2)
target_include_directories(vtel_unit_tests SYSTEM PRIVATE
    ${CMAKE_SOURCE_DIR}/third_party/doctest
)
add_test(NAME vtel_unit_tests COMMAND vtel_unit_tests)

add_test(NAME engine_scenario COMMAND engine_scenario)

add_test(NAME p2_vertical_slice COMMAND lab_runtime --self-test --db ${CMAKE_BINARY_DIR}/p2_vertical_slice.sqlite)

add_test(NAME p4_freertos_host COMMAND p4_target_report)
add_test(NAME p4_qemu_cortex_m COMMAND p4_target_report --qemu)
set_tests_properties(p4_qemu_cortex_m PROPERTIES SKIP_RETURN_CODE 77)

add_test(NAME p5_socketcan_vcan COMMAND p5_protocol_report --socketcan)
set_tests_properties(p5_socketcan_vcan PROPERTIES SKIP_RETURN_CODE 77)

add_test(NAME p6_sched_fifo COMMAND p6_realtime_report --fifo)
set_tests_properties(p6_sched_fifo PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME p6_preempt_rt COMMAND p6_realtime_report --preempt-rt)
set_tests_properties(p6_preempt_rt PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME p6_freertos_experiment COMMAND p6_freertos_experiment)

add_test(NAME p7_sqlite_benchmark COMMAND p7_storage_report --benchmark)
add_test(NAME p7_nvme_guard COMMAND p7_storage_report --nvme-guard)
add_test(NAME p7_spdk COMMAND p7_storage_report --spdk)
set_tests_properties(p7_spdk PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME p7_qemu_nvme COMMAND p7_storage_report --qemu)
set_tests_properties(p7_qemu_nvme PROPERTIES SKIP_RETURN_CODE 77)
