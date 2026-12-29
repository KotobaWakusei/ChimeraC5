idf_component_register(
    SRCS "radio_core.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_wifi esp_netif esp_event chimera_settings
)