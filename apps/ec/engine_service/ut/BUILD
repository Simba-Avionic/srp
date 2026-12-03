cc_test(
    name = "engine_disarm_test",
    srcs = [
        "test_engine_disarm.cc",
        "//apps/ec/engine_service:engine_app.cpp",
        "//apps/ec/engine_service:engine_app.hpp",
        "//apps/ec/engine_service:service.cpp",
        "//apps/ec/engine_service:service.hpp",
    ] + select({
        "//rockets:is_r8": ["//apps/ec/engine_service:engine_reactions_R8.cpp"],
        "//conditions:default": ["//apps/ec/engine_service:engine_reactions_Rurku.cpp"],
    }),
    deps = [
        "//core/common:condition_lib",
        "//core/json:simba_json",
        "//core/rocket_machine_state:rocket_state_base",
        "//deployment/apps/engine_app:ara",
        "//deployment/apps/engine_app:someip_lib",
        "//mw/gpio_server/controller:gpio_controller",
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/com:com_error_domain",
        "@srp_platform//ara/exec:adaptive_application_lib",
    ],
    size = "small",
)

cc_test(
    name = "engine_disarm_primer_test",
    srcs = [
        "test_engine_disarm_primer.cc",
        "//apps/ec/engine_service:engine_app.cpp",
        "//apps/ec/engine_service:engine_app.hpp",
        "//apps/ec/engine_service:service.cpp",
        "//apps/ec/engine_service:service.hpp",
    ] + select({
        "//rockets:is_r8": ["//apps/ec/engine_service:engine_reactions_R8.cpp"],
        "//conditions:default": ["//apps/ec/engine_service:engine_reactions_Rurku.cpp"],
    }),
    deps = [
        "//core/common:condition_lib",
        "//core/json:simba_json",
        "//core/rocket_machine_state:rocket_state_base",
        "//deployment/apps/engine_app:ara",
        "//deployment/apps/engine_app:someip_lib",
        "//mw/gpio_server/controller:gpio_controller",
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/com:com_error_domain",
        "@srp_platform//ara/exec:adaptive_application_lib",
    ],
    size = "small",
)

cc_test(
    name = "engine_launch_test",
    srcs = [
        "test_engine_launch.cc",
        "//apps/ec/engine_service:engine_app.cpp",
        "//apps/ec/engine_service:engine_app.hpp",
        "//apps/ec/engine_service:service.cpp",
        "//apps/ec/engine_service:service.hpp",
    ] + select({
        "//rockets:is_r8": ["//apps/ec/engine_service:engine_reactions_R8.cpp"],
        "//conditions:default": ["//apps/ec/engine_service:engine_reactions_Rurku.cpp"],
    }),
    deps = [
        "//core/common:condition_lib",
        "//core/json:simba_json",
        "//core/rocket_machine_state:rocket_state_base",
        "//deployment/apps/engine_app:ara",
        "//deployment/apps/engine_app:someip_lib",
        "//mw/gpio_server/controller:gpio_controller",
        "@com_google_googletest//:gtest_main",
        "@srp_platform//ara/com:com_error_domain",
        "@srp_platform//ara/exec:adaptive_application_lib",
    ],
    size = "small",
)
