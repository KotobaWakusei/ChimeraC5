idf_component_register(
    SRCS "mod_monitor.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core radio_core chimera_settings
    PRIV_REQUIRES esp_wifi esp_timer
)