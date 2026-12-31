idf_component_register(
    SRCS "cmd_bus.c" "tool_registry.c" "chimera_radio.c" "chimera_led.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_hw_support esp_timer esp_driver_gpio esp_driver_rmt chimera_settings sysmon
)
