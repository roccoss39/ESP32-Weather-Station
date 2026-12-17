#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

// Warstwa UI interfejsu dotykowego WiFi: rysowanie + obsługa interakcji dotykowych.
// Logika/stany są zarządzane przez wifi_touch_interface.cpp.

void wifiTouchUI_drawStatusMessage(TFT_eSPI& tft, const String& message);
void wifiTouchUI_drawConnectedScreen(TFT_eSPI& tft);
void wifiTouchUI_drawNetworkList(TFT_eSPI& tft);
void wifiTouchUI_drawPasswordScreen(TFT_eSPI& tft);
void wifiTouchUI_drawKeyboard(TFT_eSPI& tft);
void wifiTouchUI_drawConfigModeScreen(TFT_eSPI& tft);

void wifiTouchUI_drawLocationScreen(TFT_eSPI& tft);
void wifiTouchUI_drawCoordinatesScreen(TFT_eSPI& tft);

void wifiTouchUI_handleTouchInput(int16_t x, int16_t y, TFT_eSPI& tft);
void wifiTouchUI_handleKeyboardTouch(int16_t x, int16_t y, TFT_eSPI& tft);
void wifiTouchUI_handleLocationTouch(int16_t x, int16_t y, TFT_eSPI& tft);
void wifiTouchUI_handleCoordinatesTouch(int16_t x, int16_t y, TFT_eSPI& tft);

// Wizualne funkcje pomocnicze wywoływane z pętli logiki
void wifiTouchUI_updateConfigModeCountdown(TFT_eSPI& tft, int remainingSeconds);
void wifiTouchUI_drawLongPressProgress(TFT_eSPI& tft, int progressPercent);

void wifiTouchUI_drawSettingsMenuScreen(TFT_eSPI& tft);
void wifiTouchUI_handleSettingsMenuTouch(int16_t x, int16_t y, TFT_eSPI& tft);

void wifiTouchUI_drawBrightnessScreen(TFT_eSPI& tft);
void wifiTouchUI_handleBrightnessTouch(int16_t x, int16_t y, TFT_eSPI& tft);

void wifiTouchUI_drawScreenSelectionScreen(TFT_eSPI& tft);
void wifiTouchUI_handleScreenSelectionTouch(int16_t x, int16_t y, TFT_eSPI& tft);

void wifiTouchUI_drawCityNameScreen(TFT_eSPI& tft);
void wifiTouchUI_handleCityNameTouch(int16_t x, int16_t y, TFT_eSPI& tft);