#include <Arduino.h>
#include <cstring>
#include "esp32/LGFX_CrowPanel7.h"

namespace {

constexpr uint8_t FRAME_SIZE = 9;
constexpr int SENSOR_RX_PIN = 43;
constexpr int UART_TX_PIN = 43;
constexpr uint32_t FRAME_TIMEOUT_MS = 5000;
constexpr uint8_t DEBUG_BYTE_COUNT = 9;

LGFX lcd;
uint8_t frame[FRAME_SIZE];
uint8_t frameLength = 0;
uint8_t recentBytes[DEBUG_BYTE_COUNT];
uint8_t recentByteCount = 0;
uint8_t nextRecentByte = 0;
uint32_t validFrameCount = 0;
uint32_t invalidFrameCount = 0;
uint32_t lastValidFrameAt = 0;
uint32_t lastDebugDrawAt = 0;
bool showingTimeout = false;

void drawStatus(const char *message, uint16_t color)
{
    lcd.fillRect(40, 120, 720, 55, TFT_BLACK);
    lcd.setTextColor(color, TFT_BLACK);
    lcd.setTextSize(2);
    lcd.setCursor(40, 135);
    lcd.print(message);
}

void drawConcentration(float ppm)
{
    lcd.fillRect(40, 220, 720, 100, TFT_BLACK);
    lcd.setTextColor(lcd.color565(80, 220, 100), TFT_BLACK);
    lcd.setTextSize(5);
    lcd.setCursor(40, 235);
    lcd.printf("%.1f ppm", ppm);
}

void drawReceiveDebug()
{
    lcd.fillRect(40, 350, 720, 80, TFT_BLACK);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.setTextSize(2);
    lcd.setCursor(40, 355);
    lcd.print("RX bytes:");

    for(uint8_t i = 0; i < recentByteCount; ++i) {
        const uint8_t index =
            (nextRecentByte + DEBUG_BYTE_COUNT - recentByteCount + i) %
            DEBUG_BYTE_COUNT;
        lcd.printf(" %02X", recentBytes[index]);
    }

    lcd.setCursor(40, 395);
    lcd.printf("Valid frames: %lu   Invalid candidates: %lu",
               static_cast<unsigned long>(validFrameCount),
               static_cast<unsigned long>(invalidFrameCount));
}

bool isValidMeasurementFrame()
{
    if(frame[0] != 0xFF || frame[1] != 0x04 ||
       frame[2] != 0x03 || frame[3] != 0x01) {
        return false;
    }

    uint8_t checksum = 0;
    for(uint8_t i = 1; i < FRAME_SIZE; ++i) {
        checksum += frame[i];
    }
    return checksum == 0;
}

void processByte(uint8_t byte)
{
    recentBytes[nextRecentByte] = byte;
    nextRecentByte = (nextRecentByte + 1) % DEBUG_BYTE_COUNT;
    if(recentByteCount < DEBUG_BYTE_COUNT) {
        ++recentByteCount;
    }

    if(frameLength == 0) {
        if(byte == 0xFF) {
            frame[frameLength++] = byte;
        }
        return;
    }

    frame[frameLength++] = byte;
    if(frameLength < FRAME_SIZE) {
        return;
    }

    if(isValidMeasurementFrame()) {
        const uint16_t rawConcentration =
            (static_cast<uint16_t>(frame[4]) << 8) | frame[5];
        drawConcentration(rawConcentration * 0.1f);
        drawStatus("Sensor data received", lcd.color565(80, 220, 100));
        ++validFrameCount;
        lastValidFrameAt = millis();
        showingTimeout = false;
        frameLength = 0;
        return;
    }

    ++invalidFrameCount;
    uint8_t nextStart = 1;
    while(nextStart < FRAME_SIZE && frame[nextStart] != 0xFF) {
        ++nextStart;
    }

    if(nextStart == FRAME_SIZE) {
        frameLength = 0;
        return;
    }

    frameLength = FRAME_SIZE - nextStart;
    memmove(frame, frame + nextStart, frameLength);
}

} // namespace

void setup()
{
    Serial.begin(9600, SERIAL_8N1, SENSOR_RX_PIN, UART_TX_PIN);

    lcd.begin();
    lcd.setBrightness(255);
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.setTextSize(3);
    lcd.setCursor(40, 45);
    lcd.print("ZE07-CO Sensor Test");
    lcd.setTextSize(2);
    lcd.setCursor(40, 85);
    lcd.print("UART0 RX: GPIO43 | 9600 baud");
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.setTextSize(2);
    lcd.setCursor(40, 195);
    lcd.print("CO concentration");
    drawStatus("Waiting for sensor data...", lcd.color565(240, 200, 60));
    lastValidFrameAt = millis();
    drawReceiveDebug();
}

void loop()
{
    while(Serial.available() > 0) {
        processByte(static_cast<uint8_t>(Serial.read()));
    }

    const uint32_t now = millis();
    if(now - lastDebugDrawAt >= 250) {
        drawReceiveDebug();
        lastDebugDrawAt = now;
    }

    if(!showingTimeout && now - lastValidFrameAt >= FRAME_TIMEOUT_MS) {
        drawStatus("No valid ZE07-CO frame received", lcd.color565(240, 80, 80));
        lcd.fillRect(40, 220, 720, 100, TFT_BLACK);
        showingTimeout = true;
    }
}
