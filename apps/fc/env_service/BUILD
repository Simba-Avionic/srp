load("@srp_platform//tools/model_generator/ara:adaptive_application.bzl", "adaptive_application", "ara_runtime_lib", "ara_someip_lib")

ara_runtime_lib(
    name = "ara",
    model_src = ["//deployment/apps/fc/env_service:instance"],
    visibility = ["//apps/fc/env_service:__subpackages__"],
)

ara_someip_lib(
    name = "someip_lib",
    model_src = ["//deployment/apps/fc/env_service:instance"],
    visibility = ["//apps/fc/env_service:__subpackages__"],
)

cc_binary(
    name = "env_service_fc",
    srcs = [
        "main.cpp",
        "env_service.cpp",
        "env_service.hpp",
    ],
    visibility = [
        "//deployment/apps:__subpackages__"
        ],
    deps = [
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/clock:clock",
        "//core/common:condition_lib",
        "//mw/temp/controller:temp_controller_mw",
        "//deployment/apps/fc/env_service:ara",
        "//deployment/apps/fc/env_service:someip_lib",
        "//mw/i2c_service/controller/bme280:bme280_controller",
        "//core/json:simba_json",
        "//mw/i2c_service/controller/24lc32at/eeprom_config:eeprom_config",
        "//mw/i2c_service/controller/LSM6DSOX:LSM6DSOX_controller",
    ],
)