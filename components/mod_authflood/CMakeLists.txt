idf_component_register(
    SRCS "mod_authflood.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core radio_core
    PRIV_REQUIRES esp_wifi chimera_settings sysmon
)
