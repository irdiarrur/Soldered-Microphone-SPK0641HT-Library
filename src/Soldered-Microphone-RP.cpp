/**
 **************************************************
 *
 * @file        Generic-easyC-SOLDERED-rp2350.cpp
 * @brief       RP2350 adaptation of Microphone class using PDM
 *
 * @copyright   GNU GPL v3.0
 ***************************************************/

#include "Soldered-Microphone.h"

#if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)

#include <PDM.h>   // Arduino Pico core provides this

static volatile bool pdmAvailable = false;

// Callback for PDM library
static void onPDMData() {
    pdmAvailable = true;
}

void Microphone::begin(uint8_t dataPin, uint8_t clockPin,
                       int sampleRate, uint8_t bitDepth, uint16_t bufferSize)
{
    // Configure pins (RP2350 PDM requires both data + clock pins)
    //PDM.setPins(clockPin, dataPin);

    // Configure sample rate and bit depth
    // RP2040 Arduino core only supports 16-bit samples
    currentBitDepth = 16;

    if (!PDM.begin(1, sampleRate)) { // mono = 1 channel
        while (1) {
            // Failed to initialize PDM
        }
    }

    PDM.onReceive(onPDMData);

    currentSampleRate = sampleRate;
    softwareGain      = 1.0f;
    hpfEnabled        = false;
    hpfState          = 0.0f;
    prevSample        = 0.0f;
}

// --------------------- Data Access -------------------------

bool Microphone::available()
{
    return pdmAvailable;
}

size_t Microphone::read(int16_t* dst, size_t samples)
{
    if (!pdmAvailable) return 0;

    int bytesAvailable = PDM.available();
    int16_t buffer[bytesAvailable / 2];
    PDM.read(buffer, bytesAvailable);

    pdmAvailable = false;

    size_t gotSamples = bytesAvailable / sizeof(int16_t);
    if (gotSamples > samples) gotSamples = samples;

    memcpy(dst, buffer, gotSamples * sizeof(int16_t));
    processAudio(dst, gotSamples);
    return gotSamples;
}

size_t Microphone::readNonBlocking(int16_t* dst, size_t samples)
{
    if (!pdmAvailable) return 0;

    int bytesAvailable = PDM.available();
    if (bytesAvailable == 0) return 0;

    int16_t buffer[bytesAvailable / 2];
    PDM.read(buffer, bytesAvailable);

    pdmAvailable = false;

    size_t gotSamples = bytesAvailable / sizeof(int16_t);
    if (gotSamples > samples) gotSamples = samples;

    memcpy(dst, buffer, gotSamples * sizeof(int16_t));
    processAudio(dst, gotSamples);
    return gotSamples;
}

// --------------------- Controls -------------------------

int Microphone::sampleRate() const
{
    return currentSampleRate;
}

void Microphone::setSampleRate(int sr)
{
    // RP2350 PDM Arduino API does not support dynamic change,
    // must stop and restart.
    PDM.end();
    if (!PDM.begin(1, sr)) {
        while (1); // failed
    }
    currentSampleRate = sr;
}

void Microphone::setHPF(bool enable)
{
    hpfEnabled = enable;
    hpfState = 0.0f; // reset
}

void Microphone::setGain(float gain)
{
    softwareGain = gain;
}

// --------------------- DSP / Utils -------------------------

float Microphone::rms(const int16_t* data, size_t samples)
{
    double sum = 0;
    for (size_t i = 0; i < samples; i++) {
        sum += (double)data[i] * data[i];
    }
    return sqrt(sum / samples) / 32768.0f; // normalize
}

int16_t Microphone::peak(const int16_t* data, size_t samples)
{
    int16_t peakVal = 0;
    for (size_t i = 0; i < samples; i++) {
        int16_t v = abs(data[i]);
        if (v > peakVal) peakVal = v;
    }
    return peakVal;
}

float Microphone::dbfs(const int16_t* data, size_t samples)
{
    float r = rms(data, samples);
    return 20.0f * log10f(r + 1e-9f); // avoid log(0)
}

// --------------------- Internal -------------------------

void Microphone::processAudio(int16_t* data, size_t samples)
{
    for (size_t i = 0; i < samples; i++) {
        float x = (float)data[i];

        // HPF (one-pole DC removal)
        if (hpfEnabled) {
            float y = x - hpfState + 0.995f * prevSample;
            hpfState = x;
            prevSample = y;
            x = y;
        }

        // Apply gain
        x *= softwareGain;

        // Clip back to int16
        if (x > 32767.0f) x = 32767.0f;
        if (x < -32768.0f) x = -32768.0f;
        data[i] = (int16_t)x;
    }
}

#endif
