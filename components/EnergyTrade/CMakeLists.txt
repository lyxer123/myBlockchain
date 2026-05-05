idf_component_register(
  SRCS
    "src/energy_trade.cpp"
  INCLUDE_DIRS
    "include"
  REQUIRES
    esp_timer
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)
