#pragma once

namespace vtel {

// Runs an independent FreeRTOS POSIX host experiment and writes a line protocol to stdout.
// This is not the Engine ECU lockstep target and it is not a Cortex-M measurement.
int run_freertos_sched_experiment();

}  // namespace vtel
