
load("//rockets:rocket.bzl", "rocket_file")

cc_binary(
    name = "engine_service",
    srcs = [
        "main.cpp",
        "engine_app.cpp",
        "engine_app.hpp",
        "service.hpp",
        "service.cpp",
    ] + rocket_file("engine_reactions.cpp"),  # reakcje na stany: engine_reactions_R8.cpp / _Rurku.cpp
    visibility = [
        "//deployment/apps:__subpackages__"
        ],
    deps = [
        "@srp_platform//ara/exec:adaptive_application_lib",
        "//core/common:condition_lib",
        "//core/json:simba_json",
        "//deployment/apps/engine_app:ara",
        "//deployment/apps/engine_app:someip_lib",
        "//mw/gpio_server/controller:gpio_controller",
        "//core/rocket_machine_state:rocket_state_base",
    ],
)

exports_files(
    [
        "engine_app.cpp",
        "engine_app.hpp",
        "engine_reactions_R8.cpp",
        "engine_reactions_Rurku.cpp",
        "service.cpp",
        "service.hpp",
    ],
    visibility = ["//apps/ec/engine_service/ut:__pkg__"],
)
