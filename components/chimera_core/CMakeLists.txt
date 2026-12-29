idf_component_register(
    SRCS "cmd_bus.c" "tool_registry.c" "chimera_radio.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_hw_support esp_timer chimera_settings
)
