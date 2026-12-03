cc_test(
    name = "primer_config_test",
    srcs = ["primer_config_test.cpp"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/primer_service/controller:primer_controller",
    ],
)

cc_test(
    name = "primer_ctor_test",
    srcs = ["primer_ctor_test.cpp"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/primer_service/controller:primer_controller",
    ],
)

cc_test(
    name = "test_primer_fired_state",
    srcs = ["test_primer_fired_state.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/primer_service/controller:primer_controller",
        "//communication-core/sockets/mock:mock_socket",
        "//mw/i2c_service/controller/mock:mock_i2c_controller",
    ],
)

cc_test(
    name = "test_primer_adc_log",
    srcs = ["test_primer_adc_log.cc"],
    deps = [
        "//apps/ec/primer_service/controller:primer_controller",
        "//mw/i2c_service/controller/mock:mock_i2c_controller",
        "@com_google_googletest//:gtest_main",
    ],
)
