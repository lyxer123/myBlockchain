idf_component_register(
  SRCS
    "src/rolling_block_store.cpp"
  INCLUDE_DIRS
    "include"
  REQUIRES
    leapchain
    littlefs
    esp_system
    heap
    log
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)
