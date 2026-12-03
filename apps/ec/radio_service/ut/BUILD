# cc_test(
#     name = "radio_app_test",
#     srcs = [
#         "radio_app_test.cc"
#     ],
#     visibility = ["//visibility:public"],
#     deps = [
#         "@com_google_googletest//:gtest_main",
#         "//apps/fc/radio_service:radio_app_lib",
#         "//core/uart:mock_uart",
#         "//core/timestamp:mock_timestamp_controller",
#     ],
# )
# TODO(matikrajek42@gmail.com) fix UT

# cc_test(
#     name = "event_data_test",
#     srcs = [
#         "event_data_test.cc",
#     ],
#     visibility = ["//visibility:public"],
#     deps = [
#         "@com_google_googletest//:gtest_main",
#         "//apps/fc/radio_service:radio_app_lib",
#     ],
# )

cc_test(
    name = "radio_controller_test",
    srcs = ["radio_controller_test.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:radio_controller",
        "//core/uart:mock_uart",
    ],
)

cc_test(
    name = "gs_hb_guider_test",
    srcs = ["gs_hb_guider_test.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:gs_hb_guider",
    ],
)

cc_test(
    name = "test_event_data_computer_temp",
    srcs = ["test_event_data_computer_temp.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:event_data",
    ],
)

cc_test(
    name = "test_radio_controller_large_read",
    srcs = ["test_radio_controller_large_read.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:radio_controller",
        "//core/uart:mock_uart",
    ],
)

cc_test(
    name = "test_radio_app_state_change",
    srcs = [
        "test_radio_app_state_change.cc",
        "//apps/ec/radio_service:radio_app.cc",
        "//apps/ec/radio_service:radio_app.h",
    ],
    deps = [
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//apps/ec/radio_service:telemetry_provider",
        "//apps/ec/radio_service:someip_controller",
        "//deployment/apps/radio_app:ara",
        "//apps/ec/radio_service:radio_controller",
        "//apps/ec/radio_service:gs_hb_guider",
        "//core/timestamp:timestamp_controller",
        "@srp_platform//ara/log",
        "//apps/fc/main_service:MainService",
        "//core/onTimerCallback:on_timer_callback_lib",
        "//core/json:simba_json",
        "//core/uart:Iuart_driver",
    ],
)

cc_test(
    name = "handler_guard_test",
    srcs = ["handler_guard_test.cc"],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:handler_guard",
    ],
)

# Same test built with ThreadSanitizer. A cc_binary, so it is not picked up by //..., unittest.sh or coverage.sh
# (they list cc_test targets). Run: bazel run --define build_mode=ut //apps/ec/radio_service/ut:handler_guard_tsan
cc_binary(
    name = "handler_guard_tsan",
    testonly = True,
    srcs = ["handler_guard_test.cc"],
    copts = ["-fsanitize=thread"],
    linkopts = ["-fsanitize=thread"],
    tags = [
        "manual",
        "tsan",
    ],
    deps = [
        "@com_google_googletest//:gtest_main",
        "//apps/ec/radio_service:handler_guard",
    ],
)
