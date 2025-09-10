#include <Arduino.h>
#include "Soldered-Microphone.h"
#include "SdFat.h"

// Pin configuration
constexpr int PDM_CLK = 4;
constexpr int PDM_DIN = 27;
constexpr int SD_CS = 5;  // Chip select for SD card

// SD card configuration
#if HAS_SDIO_CLASS
#define SD_CONFIG SdioConfig(FIFO_SDIO)
#elif ENABLE_DEDICATED_SPI
#define SD_CONFIG SdSpiConfig(SD_CS, DEDICATED_SPI, SD_SCK_MHZ(16))
#else
#define SD_CONFIG SdSpiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(16))
#endif

// SD card and file objects
SdFs sd;
FsFile wavFile;

// Microphone object
Microphone mic;

// WAV file parameters
const int sampleRate = 32000;
const int numChannels = 1;
const int bitDepth = 16;
const int numSamples = 512;  // Samples per read

// WAV file header structure
struct WavHeader {
  char riff[4] = {'R', 'I', 'F', 'F'};
  uint32_t chunkSize = 36;
  char wave[4] = {'W', 'A', 'V', 'E'};
  char fmt[4] = {'f', 'm', 't', ' '};
  uint32_t fmtChunkSize = 16;
  uint16_t audioFormat = 1;  // PCM
  uint16_t numChannels = 1;
  uint32_t sampleRate = 32000;
  uint32_t byteRate = 128000;
  uint16_t blockAlign = 4;
  uint16_t bitsPerSample = 32;
  char data[4] = {'d', 'a', 't', 'a'};
  uint32_t dataChunkSize = 0;
};

WavHeader wavHeader;

// Recording state
enum RecState { IDLE, RECORDING, STOPPING };
RecState recState = IDLE;
bool hasSDCard = false;
unsigned long recordingStartTime = 0;
const unsigned long maxRecordingTime = 30000;  // 30 seconds max
char currentFilename[15] = "";


void updateWavHeader() {
  wavHeader.sampleRate = sampleRate;
  wavHeader.numChannels = numChannels;
  wavHeader.bitsPerSample = bitDepth;
  wavHeader.byteRate = sampleRate * numChannels * (bitDepth / 8);
  wavHeader.blockAlign = numChannels * (bitDepth / 8);
}

bool writeWavHeader() {
  if (!wavFile.isOpen()) return false;
  
  updateWavHeader();
  if (!wavFile.seek(0)) {
    Serial.println("Error seeking to file start!");
    return false;
  }
  
  size_t bytesWritten = wavFile.write((uint8_t *)&wavHeader, sizeof(WavHeader));
  if (bytesWritten != sizeof(WavHeader)) {
    Serial.println("Error writing WAV header!");
    return false;
  }
  
  return true;
}

bool startRecording() {
  if (!hasSDCard) {
    Serial.println("No SD card detected!");
    return false;
  }
  
  // Generate filename with incrementing number
  int fileIndex = 0;
  char filename[15];
  
  do {
    snprintf(filename, sizeof(filename), "REC%03d.WAV", fileIndex++);
  } while (sd.exists(filename) && fileIndex < 1000);
  
  // Open file for writing
  if (!wavFile.open(filename, O_RDWR | O_CREAT | O_TRUNC)) {
    Serial.println("Error creating file!");
    return false;
  }
  
  strncpy(currentFilename, filename, sizeof(currentFilename));
  
  // Write initial header
  wavHeader.dataChunkSize = 0;
  wavHeader.chunkSize = 36;
  
  if (!writeWavHeader()) {
    wavFile.close();
    return false;
  }
  
  recState = RECORDING;
  recordingStartTime = millis();
  Serial.printf("Recording started: %s\n", filename);
  return true;
}

void stopRecording() {
  if (recState != RECORDING) return;
  
  recState = STOPPING;
  Serial.println("Stopping recording...");
}

void completeRecording() {
  if (!wavFile.isOpen()) return;
  
  // Update WAV header with correct sizes
  uint32_t fileSize = wavFile.position();
  wavHeader.dataChunkSize = fileSize - sizeof(WavHeader);
  wavHeader.chunkSize = wavHeader.dataChunkSize + 36;
  
  if (!writeWavHeader()) {
    Serial.println("Error updating WAV header!");
  }
  
  wavFile.close();
  Serial.printf("Recording saved: %s (%lu bytes)\n", currentFilename, fileSize);
  recState = IDLE;
}

void setup() {
  Serial.begin(115200);
  delay(1000); // Wait for serial to initialize
  
  Serial.println("\n=== Microphone WAV Recorder ===");
  
  // Initialize SD card with SdFat
  Serial.println("Initializing SD card...");
  
  if (!sd.cardBegin(SD_CONFIG)) {
    Serial.println("SD card initialization failed!");
    hasSDCard = false;
  } else {
    if (!sd.volumeBegin()) {
      Serial.println("Failed to initialize volume!");
      hasSDCard = false;
    } else {
      hasSDCard = true;
      Serial.println("SD Card initialized successfully.");
    }
  }
  
  // Start microphone
  Serial.println("Initializing microphone...");
 mic.begin(PDM_DIN, PDM_CLK, sampleRate, 16, 512);
    Serial.println("Microphone initialization failed!");
    mic.setHPF(true);         // remove DC
    mic.setGainDb(10.0f);     // unity gain
    Serial.println("Microphone initialized.");
  
  updateWavHeader();
  
  Serial.println("Commands:");
  Serial.println("  r - Start/stop recording");
  Serial.println("================================");
}

void loop() {
  // Check for serial commands
  if (Serial.available()) {
    char command = Serial.read();
    
    if (command == 'r' || command == 'R') {
      if (recState == IDLE) {
        startRecording();
      } else if (recState == RECORDING) {
        stopRecording();
      }
  }
  }
  
  // Handle recording state
  if (recState == RECORDING) {
    // Read from microphone
    int16_t samples[numSamples];
    size_t count = mic.read(samples, numSamples);
    
    // Write to file if we have data
    if (count > 0) {
      size_t bytesWritten = wavFile.write((uint8_t *)samples, count * sizeof(int16_t));
      
      if (bytesWritten != count * sizeof(int16_t)) {
        Serial.println("Error writing to file!");
        stopRecording();
      }
    }
    

  } else if (recState == STOPPING) {
    completeRecording();
  }
  
  // Print recording status periodically
  static unsigned long lastStatusUpdate = 0;
  if (millis() - lastStatusUpdate > 1000) {
    lastStatusUpdate = millis();
    
    if (recState == RECORDING) {
      unsigned long elapsed = (millis() - recordingStartTime) / 1000;
      unsigned long remaining = (maxRecordingTime / 1000) - elapsed;
      Serial.printf("Recording: %lu sec, Remaining: %lu sec\n", elapsed, remaining);
    }
  }
  
  // Small delay to allow other operations
  delay(10);
}