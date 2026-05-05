idf_component_register(
  SRCS
    "src/wifi_exchange.cpp"
  INCLUDE_DIRS
    "include"
  REQUIRES
    esp_wifi
    esp_netif
    esp_event
    nvs_flash
    lwip
    freertos
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)
