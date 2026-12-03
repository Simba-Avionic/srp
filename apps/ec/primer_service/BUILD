cc_binary(
    name = "primer",
    srcs = [
        "main.cc",
    ],
    visibility = ["//deployment:__subpackages__"],
    deps = [
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/common:condition_lib",
        "//deployment/apps/prim_service:ara",
        "//apps/ec/primer_service",
        "//apps/ec/primer_service:primer_app",
        "@srp_platform//ara/diag:uds_lib",
    ],
)

cc_library(
    name = "primer_service",
    deps = [
        "//apps/ec/primer_service/controller:primer_controller",
        "//deployment/apps/prim_service:someip_lib",
        "@srp_platform//ara/diag:uds_lib",
    ],
    srcs = [
    ],
    hdrs = [
        "service.hpp",
    ],
)
cc_library(
    name = "primer_app",
    deps = [
        "//apps/ec/primer_service",
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/common:condition_lib",
        "//mw/gpio_server/controller:gpio_controller",
    ],
    srcs = [
        "app.cpp",
    ],
    hdrs = [
        "app.hpp",
        "primer_did.hpp"
    ],
)

cc_test(
    name = "test_primer_did",
    srcs = ["ut/test_primer_did.cc"],
    deps = [
        ":primer_app",
        "//communication-core/sockets/mock:mock_socket",
        "//mw/i2c_service/controller/mock:mock_i2c_controller",
        "@com_google_googletest//:gtest_main",
    ],
)
