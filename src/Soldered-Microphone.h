/**
 **************************************************
 *
 * @file        Generic-easyC-SOLDERED.h
 * @brief       Header file for sensor specific code.
 *
 *
 * @copyright GNU General Public License v3.0
 * @authors     @ soldered.com
 ***************************************************/

#ifndef __SENSOR__
#define __SENSOR__

#include "Arduino.h"
#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "driver/i2s_common.h"
#include "driver/gpio.h"
#endif

class Microphone
{
  public:
    void begin(uint8_t dataPin, uint8_t clockPin,
               int sampleRate = 16000,
               uint8_t bitDepth=16,
               uint16_t bufferSize = 512);

    // ---- Data access ----
    bool available();
    size_t read(int16_t* dst, size_t samples);           // blocking
    size_t readNonBlocking(int16_t* dst, size_t samples); // immediate

    // ---- Controls ----
    int sampleRate() const;
    void setSampleRate(int sr);
    void setHPF(bool enable);
    void setGain(float gain);
    void setGainDb(float db) { setGain(powf(10.0f, db / 20.0f)); }

    // ---- DSP Utils ----
    float rms(const int16_t* data, size_t samples);
    int16_t peak(const int16_t* data, size_t samples);
    float dbfs(const int16_t* data, size_t samples);

private:
    // ---- Internal helpers ----
    void processAudio(int16_t* data, size_t samples);

    // ---- State ----
    #if defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
    i2s_chan_config_t chan_cfg;
    i2s_chan_handle_t rx_handle = nullptr;
    i2s_data_bit_width_t currentBitDepth   = I2S_DATA_BIT_WIDTH_16BIT;
    #endif

    int currentSampleRate = 16000;
    float softwareGain    = 1.0f;
    uint8_t currentBitDepth;

    bool hpfEnabled       = false;
    float hpfState        = 0.0f;
    float prevSample      = 0.0f;
};

#endif
