idf_component_register(
    SRCS "mod_spectrum.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core mod_monitor radio_core
    PRIV_REQUIRES esp_wifi chimera_settings
)
