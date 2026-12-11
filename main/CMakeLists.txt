idf_component_register(SRCS "main.c" "controle.c" "comando.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES oled wifi my_mqtt nvs_flash driver esp_timer esp_adc mqtt)
