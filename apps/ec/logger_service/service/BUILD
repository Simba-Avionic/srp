cc_library(
    name = "log_filename",
    srcs = ["log_filename.cpp"],
    hdrs = ["log_filename.hpp"],
    visibility = ["//apps/ec/logger_service:__subpackages__"],
    deps = [
        "//core/time:sys_time_change_lib",
    ],
)

cc_binary(
    name = "logger_service",
    srcs = [
        "logger_service.cpp",
        "logger_service.hpp",
        "main.cc",
        "service.hpp",
        "logger_builder.hpp",
        "logger_did.hpp",
    ],
    visibility = ["//deployment:__subpackages__"],
    deps = [
        "@srp_platform//ara/exec:adaptive_application_lib",
        "@srp_platform//ara/log",
        "//core/binary_file_writer:binary_file_lib",
        "//core/clock:clock",
        "//core/common:condition_lib",
        "//core/json:simba_json",
        "//deployment/apps/logger_service:someip_lib",
        "//deployment/apps/logger_service:ara",
        "//core/timestamp:timestamp_controller",
        "//core/csvdriver",
        "//apps/ec/logger_service:logger_data_type_lib",
        ":log_filename",
        "//core/time:sys_time_change_lib",
        "@srp_platform//ara/diag:uds_lib",
        "//mw/gpio_server/controller:gpio_controller",
    ],
)

exports_files(
    [
        "logger_builder.hpp",
        "logger_did.hpp",
        "logger_service.cpp",
        "logger_service.hpp",
        "service.hpp",
    ],
    visibility = ["//apps/ec/logger_service/tests:__pkg__"],
)
