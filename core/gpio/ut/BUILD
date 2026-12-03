cc_test(
    name = "gpio_driver_test",
    srcs = ["test_gpio_driver.cpp"],
    deps = [
        "//core/gpio:gpio_drivers",
        "//core/file:mock_file",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "gpio_regression_test",
    srcs = ["test_regression.cpp"],
    deps = [
        "//core/gpio:gpio_drivers",
        "//core/file:mock_file",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "gpio_init_pin_test",
    srcs = ["gpio_init_pin_test.cpp"],
    deps = [
        "//core/gpio:gpio_drivers",
        "//core/file:mock_file",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "gpio_get_value_test",
    srcs = ["gpio_get_value_test.cpp"],
    deps = [
        "//core/gpio:gpio_drivers",
        "//core/file:mock_file",
        "@com_google_googletest//:gtest_main",
    ],
)
