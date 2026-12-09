cc_test(
    name = "test_env_service_temp_mutex",
    srcs = [
        "test_env_service_temp_mutex.cc",
        "//apps/ec/env_service:env_service.cpp",
        "//apps/ec/env_service:env_service.hpp",
        "//apps/ec/env_service:service.hpp",
    ],
    deps = [
        "//communication-core/sockets:socket_ipc",
        "//core/common:condition_lib",
        "//deployment/apps/env_service:ara",
        "//deployment/apps/env_service:someip_lib",
        "//mw/i2c_service/controller/24lc32at/eeprom_config:eeprom_config",
        "//mw/i2c_service/controller/adcsensor:adc_sensor_controller",
        "//mw/temp/controller:temp_controller_mw",
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/diag:uds_lib",
        "@srp_platform//ara/exec:adaptive_application_lib",
    ],
    size = "medium",
)
