idf_component_register(
  SRCS
    "app_main.cpp"
  INCLUDE_DIRS
    "."
  REQUIRES
    leapchain
    EnergyTrade
    RollingBlockStore
    WifiExchange
    nvs_flash
    esp_system
    heap
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)
