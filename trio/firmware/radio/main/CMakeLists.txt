idf_component_register(SRCS main.c EMBED_TXTFILES page.html
    PRIV_REQUIRES esp_driver_uart esp_event esp_http_server esp_netif esp_wifi)
