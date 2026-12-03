cc_test(
    name = "core_test",
    srcs = [
        "common.cc",
        "time.cc",
        "json.cc",
    ],
    visibility = ["//visibility:public"],
    deps = [
        "//core/common:common_converter",
        "//core/common:common_types",
        "@com_google_googletest//:gtest_main",
        "//core/time:sys_time_change_lib",
        "//core/json:simba_json",
    ],
)

cc_test(
    name = "crc_16",
    srcs = ["test_crc_16.cc"],
    deps = [
        "//core/common:crc_lib",
        "@com_google_googletest//:gtest_main",
    ],
    size = "medium",
)

cc_test(
    name = "wait_queue_test",
    srcs = ["wait_queue.cc"],
    deps = [
        "//core/common:wait_queue",
        "@com_google_googletest//:gtest_main",
    ],
    size = "medium",
)
cc_test(
    name = "condition_test",
    srcs = ["condition_test.cc"],
    deps = [
        "//core/common:condition_lib",
        "@com_google_googletest//:gtest_main",
    ],
)

cc_test(
    name = "gpio_driver_test",
    srcs = ["test_gpio_driver.cpp"],
    deps = [
        "//core/gpio:gpio_drivers",
        "//core/file:mock_file",
        "@com_google_googletest//:gtest_main",
    ],
)

# WaitQueue lost wake-up / data race (S-A8-01); runs without a sanitizer
cc_test(
    name = "wait_queue_race_test",
    srcs = ["wait_queue_race_test.cc"],
    deps = [
        "//core/common:wait_queue",
        "@com_google_googletest//:gtest_main",
    ],
    size = "medium",
)

# Same test built with ThreadSanitizer (reports the data race on std::queue). Not part of //..., unittest.sh
# or coverage.sh (they list cc_test targets explicitly, so this is a cc_binary, not a cc_test). Run:
#   bazel run --define build_mode=ut //core/ut:wait_queue_race_tsan
cc_binary(
    name = "wait_queue_race_tsan",
    testonly = True,
    srcs = ["wait_queue_race_test.cc"],
    copts = ["-fsanitize=thread"],
    linkopts = ["-fsanitize=thread"],
    tags = [
        "manual",
        "tsan",
    ],
    deps = [
        "//core/common:wait_queue",
        "@com_google_googletest//:gtest_main",
    ],
)
