idf_component_register(
    SRCS "sysmon.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_timer heap freertos esp_system esp_driver_tsens esp_wifi chimera_settings
)
