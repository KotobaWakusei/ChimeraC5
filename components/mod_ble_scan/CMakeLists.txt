idf_component_register(
    SRCS "mod_ble_scan.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core chimera_settings
    PRIV_REQUIRES bt
)