
idf_component_register(
    SRCS "RobotVoice.cpp"
    INCLUDE_DIRS "."
    REQUIRES
        storage
        board_config
        audio_player
        audio_recorder
        audio_file
        buttons
)
