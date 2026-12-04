cc_test(
    name = "data_type_test",
    srcs = ["data_type_test.cc"],
    deps = [
        "//apps/ec/logger_service:logger_data_type_lib",
        "@com_google_googletest//:gtest_main",
    ],
    size = "medium",
)

cc_test(
    name = "test_logger_service_save_thread",
    srcs = [
        "test_logger_service_save_thread.cc",
        "//apps/ec/logger_service/service:logger_builder.hpp",
        "//apps/ec/logger_service/service:logger_did.hpp",
        "//apps/ec/logger_service/service:logger_service.cpp",
        "//apps/ec/logger_service/service:logger_service.hpp",
        "//apps/ec/logger_service/service:service.hpp",
    ],
    deps = [
        "//apps/ec/logger_service:logger_data_type_lib",
        "//apps/ec/logger_service/service:log_filename",
        "//core/common:condition_lib",
        "//core/csvdriver",
        "//core/time:sys_time_change_lib",
        "//core/timestamp:timestamp_controller",
        "//deployment/apps/logger_service:ara",
        "//deployment/apps/logger_service:someip_lib",
        "//mw/gpio_server/controller:gpio_controller",
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/diag:uds_lib",
        "@srp_platform//ara/exec:adaptive_application_lib",
        "@srp_platform//ara/log",
    ],
    size = "medium",
)

cc_test(
    name = "log_filename_test",
    srcs = ["log_filename_test.cc"],
    deps = [
        "//apps/ec/logger_service/service:log_filename",
        "@com_google_googletest//:gtest_main",
    ],
)
