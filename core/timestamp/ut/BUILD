cc_test(
    name = "timestamp_test",
    srcs = [
        "timestamp_driver_test.cc",
    ],
    visibility = ["//visibility:public"],
    deps = [
        "//core/timestamp:timestamp_controller",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "timestamp_audit_bugs_test",
    srcs = ["test_audit_bugs.cc"],
    tags = ["audit_bugs"],
    deps = [
        "//core/timestamp:timestamp_controller",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "timestamp_recovery_test",
    srcs = ["timestamp_recovery_test.cc"],
    deps = [
        "//core/timestamp:timestamp_controller",
        "@srp_platform//ara/core:instance_specifier",
        "@srp_platform//bindings/common/shm:shm_lib",
        "@com_google_googletest//:gtest_main",
    ],
)
