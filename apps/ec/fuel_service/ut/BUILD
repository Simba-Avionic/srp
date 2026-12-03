cc_test(
    name = "fuel_config_reader_test",
    size = "small",
    srcs = ["fuel_config_reader_test.cc"],
    visibility = ["//visibility:public"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/fuel_service:fuel_config_reader",
    ],
)

cc_test(
    name = "fuel_app_shutdown_test",
    size = "small",
    srcs = [
        "fuel_app_shutdown_test.cc",
        "//apps/ec/fuel_service:fuel_app_srcs",
    ],
    deps = [
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/common:condition_lib",
        "//deployment/apps/fuel_service:ara",
        "//deployment/apps/fuel_service:someip_lib",
        "//apps/ec/fuel_service/controller:refuel_controller",
        "//apps/ec/fuel_service:fuel_config_reader",
    ],
)
