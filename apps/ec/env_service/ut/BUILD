cc_library(
    name = "env_service_sources",
    textual_hdrs = [
        "//apps/ec/env_service:env_service.cpp",
        "//apps/ec/env_service:env_service.hpp",
        "//apps/ec/env_service:service.hpp",
    ],
    deps = [
        "//apps/ec/env_service:int16_saturate",
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/common:condition_lib",
        "@srp_platform//ara/diag:uds_lib",
        "//mw/temp/controller:temp_controller_mw",
        "//deployment/apps/env_service:ara",
        "//deployment/apps/env_service:someip_lib",
        "//communication-core/sockets:socket_ipc",
        "//mw/i2c_service/controller/adcsensor:adc_sensor_controller",
        "//mw/i2c_service/controller/24lc32at/eeprom_config:eeprom_config",
    ],
    testonly = True,
)

cc_test(
    name = "env_service_int16_range_test",
    srcs = ["test_env_service_int16_range.cc"],
    deps = [
        ":env_service_sources",
        "//mw/i2c_service/controller/mock:mock_ads7828",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "int16_saturate_test",
    srcs = ["int16_saturate_test.cc"],
    deps = [
        "//apps/ec/env_service:int16_saturate",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "test_env_service_temp_mutex",
    srcs = [
        "test_env_service_temp_mutex.cc",
        "//apps/ec/env_service:env_service.cpp",
        "//apps/ec/env_service:env_service.hpp",
        "//apps/ec/env_service:service.hpp",
    ],
    deps = [
        "//apps/ec/env_service:int16_saturate",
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
