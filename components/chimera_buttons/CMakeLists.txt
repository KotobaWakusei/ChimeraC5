idf_component_register(
    SRCS "chimera_buttons.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core chimera_settings esp_driver_gpio esp_timer esp_wifi mod_scan mod_beacon mod_ble_scan
)
