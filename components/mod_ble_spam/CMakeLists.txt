idf_component_register(
    SRCS "mod_ble_spam.c"
    INCLUDE_DIRS "include"
    REQUIRES chimera_core mod_ble_scan
    PRIV_REQUIRES bt chimera_settings sysmon
)
