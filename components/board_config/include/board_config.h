
#pragma once

namespace BoardConfig {

    // INMP441 - I2S0
    constexpr int MIC_BCLK = 13;
    constexpr int MIC_WS   = 17;
    constexpr int MIC_SD   = 7;

    // MAX98357A - I2S1
    constexpr int SPK_BCLK = 42;
    constexpr int SPK_LRC  = 15;
    constexpr int SPK_DIN  = 21;

    // Sensores tactiles
    constexpr int TOUCH_1 = 2;
    constexpr int TOUCH_2 = 5;
    constexpr int TOUCH_3 = 41;

    // Actuadores
    constexpr int MOTOR    = 40;
    constexpr int EYES_LED = 9;
    constexpr int BODY_LED = 11;

    // GPIO de reserva
    constexpr int SPARE_1 = 38;
    constexpr int SPARE_2 = 47;

}


