#include <unity.h>
#include "./tests/test_default_profiles.cpp"
#include "./tests/test_inactivity_tracker.cpp"
#include "./tests/test_pid_controller.cpp"
#include "./tests/test_pressure_controller.cpp"
#include "./tests/test_pressure_profiler.cpp"
#include "./tests/test_pump.cpp"
#include "./tests/test_predictive_weight.cpp"
#include "./tests/test_temperature_control.cpp"
#include "./tests/test_temperature_diagnostics.cpp"
#include "./tests/test_pressure_sensor.cpp"
#include "./tests/test_pressure_comparison.cpp"
#include "./tests/test_startup_trace.cpp"
#include "./tests/test_lcd.cpp"
#include "./tests/test_machine_control.cpp"
#include "./tests/test_profile_serializer.cpp"

int main(int argc, char **argv) {
    UNITY_BEGIN();
    runAllDefaultProfileTests();
    runAllInactivityTrackerTests();
    runAllPidControllerTests();
    runAllPressureControllerTests();
    runAllPressureProfilerTests();
    runAllPumpTests();
    runAllPredictiveWeightTests();
    runAllTemperatureControlTests();
    runAllTemperatureDiagnosticsTests();
    runAllPressureSensorTests();
    runAllPressureComparisonTests();
    runAllStartupTraceTests();
    runAllLcdTests();
    runAllMachineControlTests();
    runAllProfileSerializerTests();
    return UNITY_END();
}
