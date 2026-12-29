idf_component_register(
    SRCS
        "src/state_machine.c"
        "src/switch_debounce.c"
        "src/subnet_check.c"
        "src/config_schema.c"
        "src/http_security.c"
        "src/http_routes.c"
        "src/oled_viewmodel.c"
        "src/event_log.c"
        "src/at_logo_3d.c"
        "src/boot_splash.c"
        "src/profile_defaults.c"
    INCLUDE_DIRS "include"
)
