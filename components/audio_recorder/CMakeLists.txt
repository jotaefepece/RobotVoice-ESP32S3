
idf_component_register(
    SRCS "audio_recorder.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2s board_config
)
