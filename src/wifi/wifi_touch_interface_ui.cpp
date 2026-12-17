#include "wifi/wifi_touch_interface_ui.h"
#include "wifi/wifi_touch_interface_internal.h"

#include "display/display_utils.h"
#include "config/timing_config.h"
#include "config/hardware_config.h"
#include "managers/ScreenManager.h"
#include "managers/MotionSensorManager.h"
#include "config/location_config.h"
#include "wifi/offline_mode_pref.h"
#include "weather/weather_data.h"
#include "weather/forecast_data.h"
#include "managers/GithubUpdateManager.h" // <-- DODANE
#include "managers/SystemManager.h"

// Temporary debug for location/custom GPS rendering
#ifndef DEBUG_LOCATION_UI
#define DEBUG_LOCATION_UI 1
#endif

// ZMIENNE DO OBSŁUGI PRZEWIJANIA LISTY SIECI WIFI
static int networkScrollOffset = 0;       // Do głównego ekranu sieci
static int configNetworkScrollOffset = 0; // Do trybu konfiguracji

// Colors duplicated from original file (UI concern)
#define BLACK   0x0000
#define BLUE    0x001F
#define RED     0xF800
#define GREEN   0x07E0
#define DARK_GREEN 0x0340
#define ORANGE 0xFD20
#define DARK_BLUE 0x001F
#define CYAN    0x07FF
#define MAGENTA 0xF81F
#define PURPLE  0xF81F
#define YELLOW  0xFFE0
#define WHITE   0xFFFF
#define GRAY    0x8410
#define DARKGRAY 0x4208
#define COLOR_BACKGROUND 0x0000

extern bool isOfflineMode;
extern void onWiFiConnectedTasks();
extern void forceScreenRefresh(TFT_eSPI& tft);
extern SystemManager sysManager;

static void saveTouchCalibrationToNvs(const uint16_t calData[5]) {
  Preferences touchPrefs;
  if (!touchPrefs.begin("touch_cal", false)) {
    Serial.println("❌ [TOUCH CAL] Nie mozna otworzyc NVS namespace 'touch_cal'.");
    return;
  }

  for (int i = 0; i < 5; ++i) {
    const String key = "c" + String(i);
    touchPrefs.putUShort(key.c_str(), calData[i]);
  }
  touchPrefs.putBool("cal_done", true);
  touchPrefs.end();
}

static void runTouchCalibrationFromMenu(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(WHITE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.println("KALIBRACJA DOTYKU");
  tft.setTextSize(1);
  tft.setCursor(10, 45);
  tft.println("Dotknij krzyzyki w rogach.");
  tft.setCursor(10, 62);
  tft.println("Wykonaj to precyzyjnie.");
  delay(700);

  uint16_t calData[5] = {0, 0, 0, 0, 0};
  tft.calibrateTouch(calData, TFT_MAGENTA, TFT_BLACK, 15);

  uint16_t* activeCal = getTouchCalibration();
  if (activeCal != nullptr) {
    for (int i = 0; i < 5; ++i) activeCal[i] = calData[i];
  }
  tft.setTouch(calData);
  saveTouchCalibrationToNvs(calData);

  Serial.printf("✅ [TOUCH CAL] Zapisano: [%u, %u, %u, %u, %u]\n",
                calData[0], calData[1], calData[2], calData[3], calData[4]);

  tft.fillScreen(BLACK);
  tft.setTextColor(GREEN);
  tft.setTextSize(2);
  tft.setCursor(10, 85);
  tft.println("KALIBRACJA OK");
  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setCursor(10, 120);
  tft.println("Dane zapisane trwale (NVS).");
  tft.setCursor(10, 140);
  tft.println("Nowe ustawienia aktywne od razu.");
  delay(1200);
}

// ===== Public API wrappers =====

void drawStatusMessage(TFT_eSPI& tft, String message) { wifiTouchUI_drawStatusMessage(tft, message); }
void drawConnectedScreen(TFT_eSPI& tft) { wifiTouchUI_drawConnectedScreen(tft); }
void drawNetworkList(TFT_eSPI& tft) { wifiTouchUI_drawNetworkList(tft); }
void drawPasswordScreen() { wifiTouchUI_drawPasswordScreen(tft); }
void drawKeyboard() { wifiTouchUI_drawKeyboard(tft); }
void drawConfigModeScreen() { wifiTouchUI_drawConfigModeScreen(tft); }

void drawLocationScreen(TFT_eSPI& tft) { wifiTouchUI_drawLocationScreen(tft); }
void handleLocationTouch(int16_t x, int16_t y, TFT_eSPI& tft) { wifiTouchUI_handleLocationTouch(x, y, tft); }
void enterLocationSelectionMode(TFT_eSPI& tft); 

void drawCoordinatesScreen(TFT_eSPI& tft) { wifiTouchUI_drawCoordinatesScreen(tft); }
void handleCoordinatesTouch(int16_t x, int16_t y, TFT_eSPI& tft) { wifiTouchUI_handleCoordinatesTouch(x, y, tft); }
void enterCoordinatesMode(TFT_eSPI& tft); 

void handleTouchInput(int16_t x, int16_t y) { wifiTouchUI_handleTouchInput(x, y, tft); }
void handleKeyboardTouch(int16_t x, int16_t y) { wifiTouchUI_handleKeyboardTouch(x, y, tft); }

// ===== Drawing functions =====

void wifiTouchUI_drawStatusMessage(TFT_eSPI& tft, const String& message) {
  tft.fillScreen(BLACK);
  tft.setTextColor(WHITE);
  tft.setTextSize(2);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(message, tft.width() / 2, tft.height() / 2);
}

void wifiTouchUI_drawConnectedScreen(TFT_eSPI& tft) {
  tft.fillScreen(DARK_BLUE);

  if (wifiLostDetected || WiFi.status() != WL_CONNECTED) {
    tft.setTextColor(ORANGE);
    tft.setTextSize(2);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("UTRACONO POLACZENIE WIFI!", 160, 41);
  } else {
    tft.setTextColor(WHITE);
    tft.setTextSize(2);
    tft.setCursor(30, 50);
    tft.println("POLACZONY!");
  }

  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setCursor(10, 100);
  tft.println("Network: " + WiFi.SSID());
  tft.setCursor(10, 120);
  if (WiFi.status() == WL_CONNECTED) tft.println("IP: " + WiFi.localIP().toString());
  else tft.println("IP: ---.---.---.---");

  tft.setCursor(10, 140);
  tft.println("Signal: " + String(WiFi.RSSI()) + " dBm");

  if (wifiLostDetected) {
    unsigned long elapsed = millis() - wifiLostTime;
    int remaining = (WIFI_LOSS_TIMEOUT - elapsed) / 1000;
    if (remaining > 0) {
      tft.fillRect(10, 160, 300, 20, RED);
      tft.setTextColor(WHITE);
      tft.setCursor(15, 165);
      tft.printf("Brak WiFi! Polacz za: %d sek (auto. proba: 9s)", remaining);
    }
  }
}

void wifiTouchUI_drawNetworkList(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(WHITE, BLACK);
  tft.setTextSize(1);
  tft.setFreeFont(NULL);

  tft.setCursor(10, 5);
  tft.println("Wybierz siec WiFi:");

  int yPos = 30;
  // Pokazujemy 6 na raz, żeby było widać scrolla
  int maxVisible = 6;
  
  for (int i = 0; i < min(maxVisible, networkCount - networkScrollOffset); i++) {
    int netIdx = i + networkScrollOffset;
    
    if (netIdx == selectedNetworkIndex) tft.fillRect(0, yPos - 2, 240, 30, BLUE);

    tft.setTextColor(WHITE);
    tft.setCursor(10, yPos + 5);
    if (networkSecure[netIdx]) tft.print("[*] ");
    else tft.print("[ ] ");

    String displayName = networkNames[netIdx];
    if (displayName.length() > 22) displayName = displayName.substring(0, 22) + "..";
    tft.print(displayName);

    tft.setCursor(200, yPos + 5);
    tft.print(networkRSSI[netIdx]);

    yPos += 30;
  }

  // --- PRAWE MENU PRZYCISKÓW ---
  tft.setTextDatum(MC_DATUM);

  // 1. UP
  tft.fillRect(240, 10, 75, 30, DARKGRAY);
  tft.setTextColor(WHITE);
  tft.drawString("GORA", 240 + 75 / 2, 10 + 30 / 2);

  // 2. OFFLINE
  tft.fillRect(240, 60, 75, 30, ORANGE);
  tft.setTextColor(BLACK);
  tft.drawString("OFFLINE", 240 + 75 / 2, 60 + 30 / 2);

  // 3. ODSWIEZ
  tft.fillRect(240, 110, 75, 30, BLUE);
  tft.setTextColor(WHITE);
  tft.drawString("ODSWIEZ", 240 + 75 / 2, 110 + 30 / 2);

  // 4. DOWN
  tft.fillRect(240, 160, 75, 30, DARKGRAY);
  tft.setTextColor(WHITE);
  tft.drawString("DOL", 240 + 75 / 2, 160 + 30 / 2);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_drawKeyboard(TFT_eSPI& tft) {
  String keys[4][12];

  if (specialMode) {
    String specialKeys[4][12] = {
      {"!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+"},
      {"{", "}", "|", "\\", ":", "\"", "<", ">", "?", "~", "`", "="},
      {"[", "]", ";", "'", ",", ".", "/", "-", "€", "£", "¥", "§"},
      {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "±", "×"}
    };
    for (int i = 0; i < 4; i++) for (int j = 0; j < 12; j++) keys[i][j] = specialKeys[i][j];
  } else {
    String normalKeys[4][12] = {
      {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "@", "#"},
      {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "!", "?"},
      {"a", "s", "d", "f", "g", "h", "j", "k", "l", ".", "_", "-"},
      {"z", "x", "c", "v", "b", "n", "m", ",", ";", ":", "&", "*"}
    };
    for (int i = 0; i < 4; i++) for (int j = 0; j < 12; j++) keys[i][j] = normalKeys[i][j];
  }

  int keyWidth = 25;
  int keyHeight = 28;
  int startY = 85;

  for (int row = 0; row < 4; row++) {
    for (int col = 0; col < 12; col++) {
      if (keys[row][col] != "") {
        int x = col * (keyWidth + 1) + 2;
        int y = row * (keyHeight + 1) + startY;

        tft.fillRect(x, y, keyWidth, keyHeight, DARKGRAY);
        tft.drawRect(x, y, keyWidth, keyHeight, WHITE);

        String keyLabel = keys[row][col];
        if (!specialMode && capsLock && keyLabel.length() == 1 && keyLabel[0] >= 'a' && keyLabel[0] <= 'z') keyLabel.toUpperCase();

        tft.setTextColor(WHITE);
        tft.setTextSize(1);
        tft.setCursor(x + 8, y + 12);
        tft.print(keyLabel);
      }
    }
  }

  int specialY = startY + 4 * (keyHeight + 1);

  if (specialMode) {
    tft.fillRect(2, specialY, 35, keyHeight, MAGENTA);
    tft.drawRect(2, specialY, 35, keyHeight, WHITE);
    tft.setTextColor(WHITE);
    tft.setCursor(8, specialY + 10);
    tft.print("ABC");
  } else {
    tft.fillRect(2, specialY, 35, keyHeight, capsLock ? BLUE : DARKGRAY);
    tft.drawRect(2, specialY, 35, keyHeight, WHITE);
    tft.setTextColor(WHITE);
    tft.setCursor(10, specialY + 10);
    tft.print("CAPS");
  }

  tft.fillRect(40, specialY, 35, keyHeight, specialMode ? CYAN : DARKGRAY);
  tft.drawRect(40, specialY, 35, keyHeight, WHITE);
  tft.setTextColor(WHITE);
  tft.setCursor(48, specialY + 10);
  tft.print("!@#");

  tft.fillRect(80, specialY, 60, keyHeight, DARKGRAY);
  tft.drawRect(80, specialY, 60, keyHeight, WHITE);
  tft.setCursor(100, specialY + 10);
  tft.print("SPACE");

  tft.fillRect(145, specialY, 35, keyHeight, DARKGRAY);
  tft.drawRect(145, specialY, 35, keyHeight, WHITE);
  tft.setCursor(155, specialY + 10);
  tft.print("DEL");

  tft.fillRect(185, specialY, 50, keyHeight, GREEN);
  tft.drawRect(185, specialY, 50, keyHeight, WHITE);
  tft.setCursor(195, specialY + 10);
  tft.print("CONN");

  tft.fillRect(240, specialY, 75, keyHeight, RED);
  tft.drawRect(240, specialY, 75, keyHeight, WHITE);
  tft.setTextColor(WHITE);
  tft.setCursor(255, specialY + 10);
  tft.print("COFNIJ");
}

void wifiTouchUI_drawPasswordScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setCursor(10, 10);
  tft.println("Wpisz haslo dla:");
  tft.setCursor(10, 25);
  tft.println(networkNames[selectedNetworkIndex]);

  tft.drawRect(10, 50, 220, 25, WHITE);
  tft.fillRect(11, 51, 218, 23, BLACK);
  tft.setCursor(15, 58);

  String displayPassword = "";
  if (showPassword) displayPassword = enteredPassword;
  else for (int i = 0; i < enteredPassword.length(); i++) displayPassword += "*";
  tft.print(displayPassword);

  tft.fillRect(240, 50, 75, 25, showPassword ? GREEN : GRAY);
  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setCursor(250, 58);
  tft.print(showPassword ? "UKRYJ" : "POKAZ");

  wifiTouchUI_drawKeyboard(tft);
}

static void drawGearIcon(TFT_eSPI& tft, int cx, int cy, uint16_t fgColor, uint16_t bgColor) {
  // 8 zębów wokół tarczy
  const int dx[8] = { 0,  7, 10,  7,  0, -7, -10, -7 };
  const int dy[8] = {-10, -7,  0,  7, 10,  7,   0, -7 };
  for (int i = 0; i < 8; i++) {
    tft.fillRect(cx + dx[i] - 1, cy + dy[i] - 1, 3, 3, fgColor);
  }
  // Korpus koła i otwór osi
  tft.fillCircle(cx, cy, 8, fgColor);
  tft.fillCircle(cx, cy, 3, bgColor);
}

void wifiTouchUI_drawConfigModeScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 8);
  tft.println("MENU");

  // Przycisk z ikoną koła zębatego (prawy górny róg: x=274..314, y=3..33)
  tft.fillRoundRect(274, 3, 40, 30, 4, DARKGRAY);
  tft.drawRoundRect(274, 3, 40, 30, 4, WHITE);
  drawGearIcon(tft, 294, 18, WHITE, DARKGRAY);

  tft.setTextDatum(TL_DATUM);

  // Strzałki nawigacji WiFi
  if (networkCount > 5) {
    tft.fillRect(275, 50, 40, 35, DARKGRAY);
    tft.setTextColor(WHITE);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("UP", 275 + 20, 50 + 17);

    tft.fillRect(275, 110, 40, 35, DARKGRAY);
    tft.drawString("DN", 275 + 20, 110 + 17);
    tft.setTextDatum(TL_DATUM);
  }

  int yPos = 35;
  for (int i = 0; i < min(5, networkCount - configNetworkScrollOffset); i++) {
    int netIdx = i + configNetworkScrollOffset;
    
    tft.setTextColor(WHITE);
    tft.setCursor(10, yPos + 5);

    if (networkSecure[netIdx]) tft.print("[*] ");
    else tft.print("[ ] ");

    String displayName = networkNames[netIdx];
    if (displayName.length() > 22) displayName = displayName.substring(0, 22) + "...";
    tft.print(displayName);

    tft.setCursor(240, yPos + 5);
    tft.print(networkRSSI[netIdx]);

    yPos += 25;
  }

  int btnY = 190;
  int btnH = 45;
  int btnW = 75;
  int gap = 3;

  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);

  tft.fillRect(2, btnY, btnW, btnH, BLUE);
  tft.setTextColor(WHITE);
  tft.drawString("ODSWIEZ", 2 + btnW / 2, btnY + btnH / 2);

  tft.fillRect(2 + btnW + gap, btnY, btnW, btnH, MAGENTA);
  tft.setTextColor(WHITE);
  tft.drawString("MIASTO", 2 + btnW + gap + btnW / 2, btnY + btnH / 2);

  if (isOfflineMode) {
    tft.fillRect(2 + 2 * (btnW + gap), btnY, btnW, btnH, GREEN);
    tft.setTextColor(BLACK);
    tft.drawString("ONLINE", 2 + 2 * (btnW + gap) + btnW / 2, btnY + btnH / 2);
  } else {
    tft.fillRect(2 + 2 * (btnW + gap), btnY, btnW, btnH, ORANGE);
    tft.setTextColor(BLACK);
    tft.drawString("OFFLINE", 2 + 2 * (btnW + gap) + btnW / 2, btnY + btnH / 2);
  }

  tft.fillRect(2 + 3 * (btnW + gap), btnY, btnW, btnH, DARKGRAY);
  tft.setTextColor(WHITE);
  tft.drawString("WYJSCIE", 2 + 3 * (btnW + gap) + btnW / 2, btnY + btnH / 2);

  tft.setTextDatum(TL_DATUM);
}

// ===== Settings submenu (Gear icon) =====

void wifiTouchUI_drawSettingsMenuScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 8);
  tft.println("USTAWIENIA");

  // Przycisk POWROT w prawym górnym rogu
  tft.fillRect(230, 4, 82, 28, RED);
  tft.drawRect(230, 4, 82, 28, WHITE);
  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("POWROT", 230 + 41, 4 + 14);

  const int itemX = 12;
  const int itemW = 296;
  const int itemH = 42;
  const int gap = 6;
  int y = 42;

  // 1. JASNOŚĆ EKRANU
  tft.fillRect(itemX, y, itemW, itemH, DARK_BLUE);
  tft.drawRect(itemX, y, itemW, itemH, CYAN);
  tft.setTextDatum(ML_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("Jasnosc ekranu", itemX + 10, y + itemH / 2);

  tft.setTextDatum(MR_DATUM);
  tft.setTextSize(1);
  if (sysManager.isManualBrightnessEnabled()) {
    int pct = map(sysManager.getManualBrightnessValue(), 15, 255, 5, 100);
    tft.setTextColor(YELLOW);
    tft.drawString(String(pct) + "%", itemX + itemW - 10, y + itemH / 2);
  } else {
    tft.setTextColor(GREEN);
    tft.drawString("AUTO", itemX + itemW - 10, y + itemH / 2);
  }
  y += itemH + gap;

  // 2. AKTYWNE EKRANY
  tft.fillRect(itemX, y, itemW, itemH, DARKGRAY);
  tft.drawRect(itemX, y, itemW, itemH, WHITE);
  tft.setTextDatum(ML_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("Wybor ekranow", itemX + 10, y + itemH / 2);

  tft.setTextDatum(MR_DATUM);
  tft.setTextSize(1);
  tft.setTextColor(GREEN);
  String scrCountLabel = String(getScreenManager().getEnabledScreensCount()) + "/" + String(TOTAL_SCREEN_COUNT);
  tft.drawString(scrCountLabel, itemX + itemW - 10, y + itemH / 2);
  y += itemH + gap;

  // 3. KALIBRACJA DOTYKU
  tft.fillRect(itemX, y, itemW, itemH, DARK_GREEN);
  tft.drawRect(itemX, y, itemW, itemH, WHITE);
  tft.setTextDatum(ML_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("Kalibracja dotyku", itemX + 10, y + itemH / 2);
  y += itemH + gap;

  // 4. AKTUALIZACJA SYSTEMU (OTA)
  tft.fillRect(itemX, y, itemW, itemH, BLUE);
  tft.drawRect(itemX, y, itemW, itemH, WHITE);
  tft.setTextDatum(ML_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("Aktualizuj system", itemX + 10, y + itemH / 2);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleSettingsMenuTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  // POWROT (prawy górny róg)
  if (y >= 0 && y <= 36 && x >= 225 && x <= 318) {
    currentState = STATE_CONFIG_MODE;
    drawConfigModeScreen();
    return;
  }

  if (x < 12 || x > 308) return;

  // 1. Jasność ekranu (y: 42..84)
  if (y >= 42 && y <= 84) {
    tft.fillRect(12, 42, 296, 42, YELLOW);
    delay(120);
    enterBrightnessSettingsMode(tft);
    return;
  }

  // 2. Wybór ekranów (y: 90..132)
  if (y >= 90 && y <= 132) {
    tft.fillRect(12, 90, 296, 42, YELLOW);
    delay(120);
    enterScreenSelectionMode(tft);
    return;
  }

  // 3. Kalibracja dotyku (y: 138..180)
  if (y >= 138 && y <= 180) {
    tft.fillRect(12, 138, 296, 42, YELLOW);
    delay(150);
    runTouchCalibrationFromMenu(tft);
    wifiTouchUI_drawSettingsMenuScreen(tft);
    return;
  }

  // 4. Aktualizacja systemu OTA (y: 186..228)
  if (y >= 186 && y <= 228) {
    tft.fillRect(12, 186, 296, 42, YELLOW);
    delay(150);

    tft.fillScreen(BLACK);
    tft.setTextColor(WHITE);
    tft.setTextSize(2);
    tft.setTextDatum(MC_DATUM);

    if (isOfflineMode) {
      tft.drawString("Wylacz tryb OFFLINE!", 160, 120);
      delay(2500);
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }

    tft.drawString("Laczenie z WiFi...", 160, 100);
    tft.setTextSize(1);

    Preferences p;
    p.begin("wifi", true);
    String savedSSID = p.getString("ssid", "");
    String savedPass = p.getString("password", "");
    p.end();

    if (savedSSID.length() == 0) {
      tft.drawString("Najpierw polacz sie", 160, 140);
      tft.drawString("z domowa siecia!", 160, 160);
      delay(2500);
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }

    tft.drawString(savedSSID, 160, 130);
    WiFi.begin(savedSSID.c_str(), savedPass.c_str());

    int wait = 0;
    while (WiFi.status() != WL_CONNECTED && wait < 30) {
      delay(500);
      yield();
      wait++;
    }

    if (WiFi.status() == WL_CONNECTED) {
      GithubUpdateManager updateMgr;
      updateMgr.checkForUpdate(true);
    } else {
      tft.fillScreen(BLACK);
      tft.setTextColor(RED);
      tft.setTextSize(2);
      tft.drawString("Blad polaczenia", 160, 100);
      tft.drawString("z WiFi!", 160, 140);
      delay(2500);
    }

    WiFi.disconnect();
    scanNetworks();
    wifiTouchUI_drawSettingsMenuScreen(tft);
    return;
  }
}

// ===== Brightness settings screen =====

static void drawBrightnessSliderOnly(TFT_eSPI& tft, bool manualEn, uint8_t val) {
  const int barX = 20;
  const int barY = 112;
  const int barW = 280;
  const int barH = 26;

  tft.fillRect(10, 88, 300, 96, BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextSize(1);

  if (!manualEn) {
    tft.setTextColor(GRAY);
    tft.setCursor(15, 94);
    tft.print("Tryb automatyczny aktywny (dzien / wieczor / noc)");

    tft.drawRect(barX, barY, barW, barH, DARKGRAY);
    tft.fillRect(barX + 2, barY + 2, barW - 4, barH - 4, 0x18E3);

    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(GRAY);
    tft.drawString("Zaznacz checkbox powyzej, aby odblokowac suwak", 160, barY + barH / 2);
    tft.setTextDatum(TL_DATUM);
    return;
  }

  int pct = map(val, 15, 255, 5, 100);
  tft.setTextColor(CYAN);
  tft.setCursor(15, 92);
  tft.printf("Moc podswietlenia: %d%%  (PWM: %u/255)", pct, val);

  tft.drawRect(barX, barY, barW, barH, WHITE);
  int fillW = map(val, 15, 255, 4, barW - 4);
  fillW = constrain(fillW, 4, barW - 4);

  tft.fillRect(barX + 2, barY + 2, fillW, barH - 4, YELLOW);
  if (fillW < barW - 4) {
    tft.fillRect(barX + 2 + fillW, barY + 2, (barW - 4) - fillW, barH - 4, DARKGRAY);
  }

  tft.fillRect(20, 148, 55, 30, DARKGRAY);
  tft.drawRect(20, 148, 55, 30, WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("-", 47, 163);

  tft.setTextSize(1);
  tft.setTextColor(GRAY);
  tft.drawString("Dotknij lub przesun po pasku", 160, 163);

  tft.fillRect(245, 148, 55, 30, DARKGRAY);
  tft.drawRect(245, 148, 55, 30, WHITE);
  tft.setTextSize(2);
  tft.setTextColor(WHITE);
  tft.drawString("+", 272, 163);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_drawBrightnessScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 6);
  tft.println("JASNOSC EKRANU");

  bool manualEn = sysManager.isManualBrightnessEnabled();
  uint8_t val = sysManager.getManualBrightnessValue();

  // Checkbox (y: 38..78)
  tft.drawRect(10, 38, 300, 40, manualEn ? GREEN : GRAY);
  tft.fillRect(18, 46, 24, 24, manualEn ? GREEN : BLACK);
  tft.drawRect(18, 46, 24, 24, WHITE);

  if (manualEn) {
    tft.setTextColor(BLACK);
    tft.setTextSize(2);
    tft.setCursor(24, 51);
    tft.print("X");
  }

  tft.setTextColor(WHITE);
  tft.setTextSize(2);
  tft.setCursor(52, 51);
  tft.print("Stala jasnosc");

  drawBrightnessSliderOnly(tft, manualEn, val);

  // Dolne przyciski: ZAPISZ i POWROT (y: 192..232)
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(2);

  tft.fillRect(10, 192, 140, 40, GREEN);
  tft.drawRect(10, 192, 140, 40, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("ZAPISZ", 80, 212);

  tft.fillRect(170, 192, 140, 40, RED);
  tft.drawRect(170, 192, 140, 40, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("POWROT", 240, 212);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleBrightnessTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  bool manualEn = sysManager.isManualBrightnessEnabled();
  uint8_t val = sysManager.getManualBrightnessValue();

  // 1. Checkbox (y: 36..80)
  if (y >= 36 && y <= 80 && x >= 10 && x <= 310) {
    manualEn = !manualEn;
    sysManager.setManualBrightnessPreview(manualEn, val);
    wifiTouchUI_drawBrightnessScreen(tft);
    return;
  }

  // 2. Suwak i przyciski "-" / "+" (aktywne po zaznaczeniu checkboxa)
  if (manualEn) {
    if (y >= 100 && y <= 144 && x >= 10 && x <= 310) {
      int clampedX = constrain(x, 20, 300);
      uint8_t newVal = (uint8_t)map(clampedX, 20, 300, 15, 255);
      if (newVal != val) {
        sysManager.setManualBrightnessPreview(true, newVal);
        drawBrightnessSliderOnly(tft, true, newVal);
      }
      return;
    }

    if (y >= 148 && y <= 182 && x >= 15 && x <= 80) {
      uint8_t newVal = (val > 27) ? (val - 12) : 15;
      if (newVal != val) {
        sysManager.setManualBrightnessPreview(true, newVal);
        drawBrightnessSliderOnly(tft, true, newVal);
      }
      return;
    }

    if (y >= 148 && y <= 182 && x >= 240 && x <= 305) {
      uint8_t newVal = (val < 243) ? (val + 12) : 255;
      if (newVal != val) {
        sysManager.setManualBrightnessPreview(true, newVal);
        drawBrightnessSliderOnly(tft, true, newVal);
      }
      return;
    }
  }

  // 3. ZAPISZ / POWROT (y: 192..232)
  if (y >= 192 && y <= 235) {
    if (x >= 10 && x <= 150) {
      sysManager.saveBrightnessSettings(manualEn, val);
      tft.fillRect(10, 192, 140, 40, YELLOW);
      tft.setTextColor(BLACK);
      tft.setTextDatum(MC_DATUM);
      tft.setTextSize(2);
      tft.drawString("ZAPISANO", 80, 212);
      tft.setTextDatum(TL_DATUM);
      delay(250);

      currentState = STATE_SETTINGS_MENU;
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }

    if (x >= 170 && x <= 310) {
      sysManager.loadBrightnessSettings();
      sysManager.restoreCorrectBrightness();
      currentState = STATE_SETTINGS_MENU;
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }
  }
}

// ===== Location screen =====

void wifiTouchUI_drawLocationScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 5);

  if (currentMenuState == MENU_MAIN) {
    tft.println("WYBIERZ MIASTO");
  } else {
    tft.printf("DZIELNICE: %s", mainMenuOptions[selectedCityIndex]);
  }

  const WeatherLocation* cityList = nullptr;
  int cityCount = 0;

  if (currentMenuState == MENU_MAIN) {
    cityCount = 5; 
  } else if (currentMenuState == MENU_DISTRICTS) {
    if (selectedCityIndex == 0) {
      cityList = SZCZECIN_DISTRICTS;
      cityCount = SZCZECIN_DISTRICTS_COUNT;
    } else if (selectedCityIndex == 1) {
      cityList = POZNAN_DISTRICTS;
      cityCount = POZNAN_DISTRICTS_COUNT;
    } else if (selectedCityIndex == 2) {
      cityList = ZLOCIENIEC_AREAS;
      cityCount = ZLOCIENIEC_AREAS_COUNT;
    } else if (selectedCityIndex == 3) {
      cityList = KATOWICE_DISTRICTS;
      cityCount = KATOWICE_DISTRICTS_COUNT;
    }
  }

  WeatherLocation currentLoc = locationManager.getCurrentLocation();

  tft.fillRect(0, 28, tft.width(), 24, BLACK);
  tft.setTextColor(YELLOW, BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 35);
  tft.printf("Aktualna: %s", currentLoc.displayName.c_str());

  tft.setTextColor(WHITE);
  int yPos = 60;
  const int maxVisibleItems = 5;

  int scrollOffset = 0;
  if (currentLocationIndex >= maxVisibleItems) {
    scrollOffset = currentLocationIndex - maxVisibleItems + 1;
  }

  for (int i = 0; i < min(cityCount, maxVisibleItems); i++) {
    int itemIndex = i + scrollOffset;
    if (itemIndex >= cityCount) break;

    bool isSelected = (itemIndex == currentLocationIndex);
    uint16_t bgColor = isSelected ? BLUE : BLACK;

    tft.fillRect(10, yPos - 2, 300, 22, bgColor);
    tft.setTextColor(WHITE);
    tft.setCursor(15, yPos + 2);

    if (currentMenuState == MENU_MAIN) {
      if (isSelected) tft.print("-> ");
      else tft.print("  ");
      tft.printf("%s", mainMenuOptions[itemIndex]);
    } else if (currentMenuState == MENU_DISTRICTS) {
      bool isCurrent = (String(cityList[itemIndex].displayName) == String(currentLoc.displayName));

      if (isCurrent) {
        tft.fillRect(10, yPos - 2, 300, 22, GREEN);
        tft.print("[x] ");
      } else if (isSelected) {
        tft.print("-> ");
      } else {
        tft.print("  ");
      }

      tft.printf("%s", cityList[itemIndex].displayName);
      tft.setCursor(200, yPos + 2);
      tft.printf("%.4f,%.4f", cityList[itemIndex].latitude, cityList[itemIndex].longitude);
    }

    yPos += 25;
  }

  // Navigation buttons
  tft.fillRect(10, 210, 50, 25, DARKGRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(25, 218);
  tft.print("UP");

  tft.fillRect(70, 210, 50, 25, DARKGRAY);
  tft.setCursor(80, 218);
  tft.print("DOWN");

  // Action buttons
  tft.fillRect(130, 210, 60, 25, GREEN);
  tft.setCursor(145, 218);
  tft.print("WYBIERZ");

  tft.fillRect(200, 210, 50, 25, RED);
  tft.setCursor(213, 218);
  tft.print("POWROT");

  tft.fillRect(260, 210, 55, 25, ORANGE);
  tft.setCursor(270, 218);
  tft.print("ZAPISZ");

  if (cityCount > 5) {
    tft.setTextColor(DARKGRAY);
    tft.setTextSize(1);
    tft.setCursor(10, 185);
    if (currentMenuState == MENU_MAIN) tft.printf("(5 opcji - uzyj UP/DOWN)");
    else tft.printf("(%d dzielnic - uzyj UP/DOWN)", cityCount);
  
  }

  // Custom coordinates button
  tft.fillRect(10, 240, 100, 25, PURPLE);
  tft.setCursor(25, 248);
  tft.print("CUSTOM GPS");
}

void wifiTouchUI_handleLocationTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  if (y >= 60 && y <= 185) {
    int clickedIndex = (y - 60) / 25;

    int scrollOffset = 0;
    if (currentLocationIndex >= 5) scrollOffset = currentLocationIndex - 5 + 1;

    int realIndex = clickedIndex + scrollOffset;

    if (currentMenuState == MENU_MAIN) {
      if (realIndex >= 0 && realIndex < 5) { 
        currentLocationIndex = realIndex;
        selectedCityIndex = realIndex;

        if (realIndex == 4) { 
          return;
        }

        currentMenuState = MENU_DISTRICTS;
        currentLocationIndex = 0;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }
    } else if (currentMenuState == MENU_DISTRICTS) {
      int maxItems = 0;
      if (selectedCityIndex == 0) maxItems = SZCZECIN_DISTRICTS_COUNT;
      else if (selectedCityIndex == 1) maxItems = POZNAN_DISTRICTS_COUNT;
      else if (selectedCityIndex == 2) maxItems = ZLOCIENIEC_AREAS_COUNT;
      else if (selectedCityIndex == 3) maxItems = KATOWICE_DISTRICTS_COUNT;

      if (realIndex >= 0 && realIndex < maxItems) {
        currentLocationIndex = realIndex;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }
    }
  }

  if (y >= 210 && y <= 235) {
    if (x >= 10 && x <= 60) {
      if (currentLocationIndex > 0) {
        currentLocationIndex--;
        wifiTouchUI_drawLocationScreen(tft);
      }
      return;
    }

    if (x >= 70 && x <= 120) {
      int maxItems = 0;
      if (currentMenuState == MENU_MAIN) maxItems = 5;
      else if (currentMenuState == MENU_DISTRICTS) {
        if (selectedCityIndex == 0) maxItems = SZCZECIN_DISTRICTS_COUNT;
        else if (selectedCityIndex == 1) maxItems = POZNAN_DISTRICTS_COUNT;
        else if (selectedCityIndex == 2) maxItems = ZLOCIENIEC_AREAS_COUNT;
        else if (selectedCityIndex == 3) maxItems = KATOWICE_DISTRICTS_COUNT;
      }

      if (currentLocationIndex < maxItems - 1) {
        currentLocationIndex++;
        wifiTouchUI_drawLocationScreen(tft);
      }
      return;
    }

    if (x >= 130 && x <= 190) {
      if (currentMenuState == MENU_MAIN) {
        if (currentLocationIndex == 4) {
          enterCoordinatesMode(tft);
          return;
        }

        selectedCityIndex = currentLocationIndex;
        currentMenuState = MENU_DISTRICTS;
        currentLocationIndex = 0;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }

      if (currentMenuState == MENU_DISTRICTS) {
        const WeatherLocation* cityList = nullptr;
        if (selectedCityIndex == 0) cityList = SZCZECIN_DISTRICTS;
        else if (selectedCityIndex == 1) cityList = POZNAN_DISTRICTS;
        else if (selectedCityIndex == 2) cityList = ZLOCIENIEC_AREAS;
        else if (selectedCityIndex == 3) cityList = KATOWICE_DISTRICTS;

        if (cityList) {
          WeatherLocation selectedLocation = cityList[currentLocationIndex];
          locationManager.setLocation(selectedLocation);
          isLocationSavePending = true;

          weather.isValid = false;
          weeklyForecast.isValid = false;
          forecast.isValid = false;

          tft.fillRect(130, 210, 60, 25, YELLOW);
          tft.setTextColor(BLACK);
          tft.setCursor(145, 218);
          tft.print("SET!");
          delay(150);

          extern unsigned long lastWeatherCheckGlobal;
          extern unsigned long lastForecastCheckGlobal;
          extern unsigned long lastWeeklyUpdate;
          extern bool weatherErrorModeGlobal;
          extern bool forecastErrorModeGlobal;
          extern bool weeklyErrorModeGlobal;

          weatherErrorModeGlobal = true;
          forecastErrorModeGlobal = true;
          weeklyErrorModeGlobal = true;
          lastWeatherCheckGlobal = millis() - 20000;
          lastForecastCheckGlobal = millis() - 20000;
          lastWeeklyUpdate = millis() - 15000000;

          extern bool isWeatherRefreshInProgress;
          extern unsigned long weatherRefreshStartMs;
          isWeatherRefreshInProgress = true;
          weatherRefreshStartMs = millis();
          extern unsigned long weatherRefreshTimeoutMs;
          weatherRefreshTimeoutMs = 10000UL;

          wifiTouchUI_drawLocationScreen(tft);
        }
        return;
      }
    }

    if (x >= 200 && x <= 250) {
      if (currentMenuState == MENU_DISTRICTS) {
        currentMenuState = MENU_MAIN;
        currentLocationIndex = selectedCityIndex;
        wifiTouchUI_drawLocationScreen(tft);
      } else {
        currentState = STATE_CONFIG_MODE;
        drawConfigModeScreen();
      }
      return;
    }

    if (x >= 260 && x <= 315) {
      tft.fillRect(260, 210, 55, 25, YELLOW);
      tft.setTextColor(BLACK);
      tft.setCursor(270, 218);
      tft.print("ZAPISANO");
      delay(100);
      currentState = STATE_CONFIG_MODE;
      drawConfigModeScreen();
      return;
    }
  }

  if (y >= 240 && y <= 265 && x >= 10 && x <= 110) {
    tft.fillRect(10, 240, 100, 25, YELLOW);
    tft.setTextColor(BLACK);
    tft.setCursor(25, 248);
    tft.print("OPENING");
    delay(100);
    enterCoordinatesMode(tft);
  }
}

// ===== Coordinates screen =====

void wifiTouchUI_drawCoordinatesScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextColor(WHITE);
  tft.setTextSize(2);
  tft.setCursor(10, 5);
  tft.println("WLASNE WSPOLRZEDNE");

  tft.setTextColor(YELLOW);
  tft.setTextSize(1);
  tft.setCursor(10, 35);
  tft.println("Wpisz wspolrzedne GPS (dok. 4 miejsca po przecinku):");

  WeatherLocation currentLoc = locationManager.getCurrentLocation();
  tft.setTextColor(GRAY);
  tft.setCursor(10, 50);
  tft.printf("Current: %.4f, %.4f", currentLoc.latitude, currentLoc.longitude);

  uint16_t latColor = editingLatitude ? CYAN : WHITE;
  tft.setTextColor(latColor);
  tft.setTextSize(1);
  tft.setCursor(10, 80);
  tft.print("Szer. geogr. (N/S): ");

  tft.fillRect(130, 75, 100, 20, editingLatitude ? BLUE : DARKGRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(135, 80);
  tft.print(customLatitude);

  if (editingLatitude && (millis() / 500) % 2) {
    int cursorX = 135 + coordinatesCursorPos * 6;
    tft.drawLine(cursorX, 95, cursorX + 5, 95, WHITE);
  }

  uint16_t lonColor = !editingLatitude ? CYAN : WHITE;
  tft.setTextColor(lonColor);
  tft.setCursor(10, 110);
  tft.print("Dlug. geogr. (E/W): ");

  tft.fillRect(130, 105, 100, 20, !editingLatitude ? BLUE : DARKGRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(135, 110);
  tft.print(customLongitude);

  if (!editingLatitude && (millis() / 500) % 2) {
    int cursorX = 135 + coordinatesCursorPos * 6;
    tft.drawLine(cursorX, 125, cursorX + 5, 125, WHITE);
  }

  tft.fillRect(250, 80, 60, 45, PURPLE);
  tft.setTextColor(WHITE);
  tft.setCursor(255, 95);
  tft.print(editingLatitude ? "DO DLG" : "DO SZR");

  int keyW = 28;
  int keyH = 25;
  int gap = 4;
  int startX = 5;

  int row1[3] = {1, 2, 3};
  for (int i = 0; i < 3; i++) {
    int x = startX + i * (keyW + gap);
    int y = 140;
    tft.fillRect(x, y, keyW, keyH, DARKGRAY);
    tft.setTextColor(WHITE);
    tft.setCursor(x + 10, y + 8);
    tft.print(row1[i]);
  }

  int row2[4] = {4, 5, 6, 0};
  for (int i = 0; i < 4; i++) {
    int x = startX + i * (keyW + gap);
    int y = 170;
    tft.fillRect(x, y, keyW, keyH, DARKGRAY);
    tft.setTextColor(WHITE);
    tft.setCursor(x + 10, y + 8);
    tft.print(row2[i]);
  }

  int row3[3] = {7, 8, 9};
  for (int i = 0; i < 3; i++) {
    int x = startX + i * (keyW + gap);
    int y = 200;
    tft.fillRect(x, y, keyW, keyH, DARKGRAY);
    tft.setTextColor(WHITE);
    tft.setCursor(x + 10, y + 8);
    tft.print(row3[i]);
  }

  int dotX = startX + 3 * (keyW + gap);
  tft.fillRect(dotX, 200, keyW, keyH, DARKGRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(dotX + 10, 208);
  tft.print(".");

  int minusX = startX + 4 * (keyW + gap);
  tft.fillRect(minusX, 200, keyW, keyH, DARKGRAY);
  tft.setCursor(minusX + 10, 208);
  tft.print("-");

  int funcX = 175;
  int funcW = 65;
  int backX = 245;
  int backW = 70;

  tft.fillRect(backX, 140, backW, 25, RED);
  tft.setTextColor(WHITE);
  tft.setCursor(backX + 10, 148);
  tft.print("WYCZYSC");

  tft.fillRect(funcX, 170, funcW, 25, GRAY);
  tft.setCursor(funcX + 10, 178);
  tft.print("WYJSCIE");

  tft.fillRect(backX, 170, backW, 25, ORANGE);
  tft.setCursor(backX + 15, 178);
  tft.print("COFNIJ");

  tft.fillRect(funcX, 200, funcW, 25, YELLOW);
  tft.setTextColor(BLACK);
  tft.setCursor(funcX + 20, 208);
  tft.print("TEST");

  tft.fillRect(backX, 200, backW, 25, GREEN);
  tft.setTextColor(WHITE);
  tft.setCursor(backX + 20, 208);
  tft.print("USTAW");

  tft.setTextColor(GREEN);
  tft.setTextSize(1);
  tft.setCursor(10, 230);
  tft.print("Format np. 53.4242");
}

void wifiTouchUI_handleCoordinatesTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  if (y >= 75 && y <= 95 && x >= 130 && x <= 230) {
    editingLatitude = true;
    coordinatesCursorPos = customLatitude.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }

  if (y >= 105 && y <= 125 && x >= 130 && x <= 230) {
    editingLatitude = false;
    coordinatesCursorPos = customLongitude.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }

  if (y >= 80 && y <= 125 && x >= 250 && x <= 310) {
    editingLatitude = !editingLatitude;
    String& currentField = editingLatitude ? customLatitude : customLongitude;
    coordinatesCursorPos = currentField.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }

  String& currentField = editingLatitude ? customLatitude : customLongitude;

  int keyW = 28;
  int gap = 4;
  int startX = 5;

  auto getCol = [&](int tx) -> int {
    if (tx < startX) return -1;
    return (tx - startX) / (keyW + gap);
  };

  if (y >= 140 && y <= 165) {
    int col = getCol(x);
    if (col >= 0 && col <= 2 && x <= startX + col * (keyW + gap) + keyW) {
      currentField += String(col + 1);
      coordinatesCursorPos = currentField.length();
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= 245 && x <= 315) {
      currentField = "";
      coordinatesCursorPos = 0;
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
  } else if (y >= 170 && y <= 195) {
    int col = getCol(x);
    if (col >= 0 && col <= 3 && x <= startX + col * (keyW + gap) + keyW) {
      if (col == 3) currentField += "0";
      else currentField += String(col + 4);
      coordinatesCursorPos = currentField.length();
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= 175 && x <= 240) {
      tft.fillRect(175, 170, 65, 25, YELLOW);
      delay(200);
      currentState = STATE_SELECT_LOCATION;
      wifiTouchUI_drawLocationScreen(tft);
      return;
    }
    if (x >= 245 && x <= 315) {
      tft.fillRect(245, 170, 70, 25, YELLOW);
      delay(200);
      currentState = STATE_SELECT_LOCATION;
      wifiTouchUI_drawLocationScreen(tft);
      return;
    }
  } else if (y >= 200 && y <= 225) {
    int col = getCol(x);
    if (col >= 0 && col <= 2 && x <= startX + col * (keyW + gap) + keyW) {
      currentField += String(col + 7);
      coordinatesCursorPos = currentField.length();
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= startX + 3 * (keyW + gap) && x <= startX + 3 * (keyW + gap) + keyW) {
      currentField += ".";
      coordinatesCursorPos = currentField.length();
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= startX + 4 * (keyW + gap) && x <= startX + 4 * (keyW + gap) + keyW) {
      currentField += "-";
      coordinatesCursorPos = currentField.length();
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }

    if (x >= 175 && x <= 240) {
      tft.fillRect(175, 200, 65, 25, YELLOW);
      delay(200);
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= 245 && x <= 315) {
      tft.fillRect(245, 200, 70, 25, YELLOW);
      delay(200);

      double lat = customLatitude.toDouble();
      double lon = customLongitude.toDouble();

      WeatherLocation customLoc;
      const char latHem = (lat >= 0.0) ? 'N' : 'S';
      const char lonHem = (lon >= 0.0) ? 'E' : 'W';
      const double latAbs = fabs(lat);
      const double lonAbs = fabs(lon);
      customLoc.displayName = String("GPS ") + String(latAbs, 4) + latHem + ", " + String(lonAbs, 4) + lonHem;
      customLoc.latitude = lat;
      customLoc.longitude = lon;

      locationManager.setLocation(customLoc);
      isLocationSavePending = true;

      weather.isValid = false;
      weeklyForecast.isValid = false;
      forecast.isValid = false;

      extern unsigned long lastWeatherCheckGlobal;
      extern unsigned long lastForecastCheckGlobal;
      extern unsigned long lastWeeklyUpdate;
      extern bool weatherErrorModeGlobal;
      extern bool forecastErrorModeGlobal;
      extern bool weeklyErrorModeGlobal;

      weatherErrorModeGlobal = true;
      forecastErrorModeGlobal = true;
      weeklyErrorModeGlobal = true;
      lastWeatherCheckGlobal = millis() - 20000;
      lastForecastCheckGlobal = millis() - 20000;
      lastWeeklyUpdate = millis() - 15000000;

      extern bool isWeatherRefreshInProgress;
      extern unsigned long weatherRefreshStartMs;
      isWeatherRefreshInProgress = true;
      weatherRefreshStartMs = millis();
      extern unsigned long weatherRefreshTimeoutMs;
      weatherRefreshTimeoutMs = 10000UL;

      currentState = STATE_SELECT_LOCATION;
      wifiTouchUI_drawLocationScreen(tft);
      return;
    }
  }
}

void wifiTouchUI_updateConfigModeCountdown(TFT_eSPI& tft, int remainingSeconds) {
  tft.fillRect(240, 222, 72, 12, DARKGRAY);
  tft.setTextColor(YELLOW, DARKGRAY);
  tft.setTextSize(1);
  tft.setCursor(242, 224);
  tft.printf("Exit:%d", remainingSeconds);
}

void wifiTouchUI_drawLongPressProgress(TFT_eSPI& tft, int progressPercent) {
  tft.fillRect(10, 10, 300, 20, BLACK);
  tft.drawRect(10, 10, 300, 20, WHITE);
  if (progressPercent > 0) tft.fillRect(12, 12, (progressPercent * 296) / 100, 16, YELLOW);
  tft.setTextColor(WHITE);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("Trzymaj...", 130, 35);
}

// ===== Touch handlers =====

void wifiTouchUI_handleKeyboardTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  (void)tft;
  int keyWidth = 25;
  int keyHeight = 28;
  int startY = 85;

  if (y >= 50 && y <= 75 && x >= 240 && x <= 315) {
    showPassword = !showPassword;
    tft.fillRect(240, 50, 75, 25, YELLOW);
    tft.setTextColor(BLACK);
    tft.setCursor(255, 58);
    tft.print("TOGGLE");
    delay(200);
    drawPasswordScreen();
    return;
  }

  if (y >= startY && y <= startY + 4 * (keyHeight + 1)) {
    int row = (y - startY) / (keyHeight + 1);
    int col = (x - 2) / (keyWidth + 1);

    if (row >= 0 && row < 4 && col >= 0 && col < 12) {
      String keys[4][12];

      if (specialMode) {
        String specialKeys[4][12] = {
          {"!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+"},
          {"{", "}", "|", "\\", ":", "\"", "<", ">", "?", "~", "`", "="},
          {"[", "]", ";", "'", ",", ".", "/", "-", "€", "£", "¥", "§"},
          {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "±", "×"}
        };
        for (int i = 0; i < 4; i++) for (int j = 0; j < 12; j++) keys[i][j] = specialKeys[i][j];
      } else {
        String normalKeys[4][12] = {
          {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "@", "#"},
          {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "!", "?"},
          {"a", "s", "d", "f", "g", "h", "j", "k", "l", ".", "_", "-"},
          {"z", "x", "c", "v", "b", "n", "m", ",", ";", ":", "&", "*"}
        };
        for (int i = 0; i < 4; i++) for (int j = 0; j < 12; j++) keys[i][j] = normalKeys[i][j];
      }

      String key = keys[row][col];
      if (key != "") {
        if (!specialMode && capsLock && key.length() == 1 && key[0] >= 'a' && key[0] <= 'z') {
          key.toUpperCase();
        }
        enteredPassword += key;
        drawPasswordScreen();
      }
    }
    return;
  }

  if (y >= startY + 4 * (keyHeight + 1) && y <= startY + 5 * (keyHeight + 1)) {
    if (x >= 2 && x <= 37) {
      if (specialMode) specialMode = false;
      else capsLock = !capsLock;
      drawPasswordScreen();
      return;
    }

    if (x >= 40 && x <= 75) {
      specialMode = !specialMode;
      drawPasswordScreen();
      return;
    }

    if (x >= 80 && x <= 140) {
      enteredPassword += " ";
      drawPasswordScreen();
      return;
    }

    if (x >= 145 && x <= 180) {
      if (enteredPassword.length() > 0) {
        enteredPassword.remove(enteredPassword.length() - 1);
        drawPasswordScreen();
      }
      return;
    }

    if (x >= 185 && x <= 235) {
      connectToWiFi();
      return;
    }

    if (x >= 240 && x <= 315) {
      currentState = STATE_SCAN_NETWORKS;
      scanNetworks();
      drawNetworkList(tft);
      return;
    }
  }
}

// ===== Screen selection submenu =====

static uint8_t tempScreenMask = ALL_SCREENS_MASK;
static bool tempScreenMaskInitialized = false;

static const char* SCREEN_LABELS[TOTAL_SCREEN_COUNT] = {
  "Pogoda i zegar",
  "Prognoza godzinowa",
  "Prognoza 5-dniowa",
  "Czujniki lokalne",
  "Wykres cisnienia",
  "Zdjecia NASA"
};

static void getScreenRowLayout(int& startY, int& rowStep, int& rowH, int& textSize) {
  if (TOTAL_SCREEN_COUNT <= 6) {
    startY = 32;
    rowStep = 26;
    rowH = 23;
    textSize = 2;
  } else if (TOTAL_SCREEN_COUNT == 7) {
    startY = 30;
    rowStep = 23;
    rowH = 20;
    textSize = 2;
  } else {
    startY = 28;
    rowStep = 20;
    rowH = 18;
    textSize = 1;
  }
}

void wifiTouchUI_drawScreenSelectionScreen(TFT_eSPI& tft) {
  if (!tempScreenMaskInitialized) {
    tempScreenMask = getScreenManager().getEnabledScreensMask();
    tempScreenMaskInitialized = true;
  }

  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 6);
  tft.println("WYBOR EKRANOW");

  tft.setTextColor(GRAY);
  tft.setTextSize(1);
  tft.setCursor(220, 12);
  tft.print("Min. 1 aktywny");

  int startY, rowStep, rowH, textSize;
  getScreenRowLayout(startY, rowStep, rowH, textSize);

  const int rowX = 12;
  const int rowW = 296;
  const int boxSize = rowH - 6;

  for (int i = 0; i < TOTAL_SCREEN_COUNT; i++) {
    int y = startY + i * rowStep;
    bool enabled = (tempScreenMask & (1U << i)) != 0;

    tft.fillRect(rowX, y, rowW, rowH, enabled ? 0x0924 : BLACK);
    tft.drawRect(rowX, y, rowW, rowH, enabled ? GREEN : DARKGRAY);

    // Checkbox
    tft.fillRect(rowX + 5, y + 3, boxSize, boxSize, enabled ? GREEN : BLACK);
    tft.drawRect(rowX + 5, y + 3, boxSize, boxSize, WHITE);
    if (enabled) {
      tft.setTextColor(BLACK);
      tft.setTextSize(textSize);
      tft.setTextDatum(MC_DATUM);
      tft.drawString("X", rowX + 5 + boxSize / 2, y + 3 + boxSize / 2);
    }

    // Nazwa ekranu
    const char* label = (SCREEN_LABELS[i] != nullptr) ? SCREEN_LABELS[i] : "Ekran";
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(enabled ? WHITE : GRAY);
    tft.setTextSize(textSize);
    tft.drawString(label, rowX + 12 + boxSize, y + rowH / 2);
  }

  // Dolne przyciski: ZAPISZ i POWROT (y: 194..234)
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(2);

  tft.fillRect(10, 194, 140, 40, GREEN);
  tft.drawRect(10, 194, 140, 40, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("ZAPISZ", 80, 214);

  tft.fillRect(170, 194, 140, 40, RED);
  tft.drawRect(170, 194, 140, 40, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("POWROT", 240, 214);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleScreenSelectionTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  if (!tempScreenMaskInitialized) {
    tempScreenMask = getScreenManager().getEnabledScreensMask();
    tempScreenMaskInitialized = true;
  }

  int startY, rowStep, rowH, textSize;
  getScreenRowLayout(startY, rowStep, rowH, textSize);
  int listBottomY = startY + TOTAL_SCREEN_COUNT * rowStep;

  // 1. Kliknięcie w wiersz listy ekranów
  if (x >= 10 && x <= 310 && y >= startY && y <= listBottomY) {
    int idx = (y - startY) / rowStep;
    if (idx >= 0 && idx < TOTAL_SCREEN_COUNT) {
      uint8_t bit = static_cast<uint8_t>(1U << idx);
      if (tempScreenMask & bit) {
        uint8_t nextMask = tempScreenMask & ~bit;
        if (nextMask == 0) {
          tft.fillRect(10, 4, 300, 22, RED);
          tft.setTextColor(WHITE);
          tft.setTextSize(1);
          tft.setTextDatum(MC_DATUM);
          tft.drawString("Minimum 1 ekran musi byc aktywny!", 160, 15);
          tft.setTextDatum(TL_DATUM);
          delay(700);
          wifiTouchUI_drawScreenSelectionScreen(tft);
          return;
        }
        tempScreenMask = nextMask;
      } else {
        tempScreenMask |= bit;
      }
      wifiTouchUI_drawScreenSelectionScreen(tft);
    }
    return;
  }

  // 2. Dolne przyciski ZAPISZ / POWROT (y: 194..234)
  if (y >= 194 && y <= 235) {
    // ZAPISZ
    if (x >= 10 && x <= 150) {
      getScreenManager().saveScreenSettings(tempScreenMask);
      tempScreenMaskInitialized = false;

      tft.fillRect(10, 194, 140, 40, YELLOW);
      tft.setTextColor(BLACK);
      tft.setTextDatum(MC_DATUM);
      tft.setTextSize(2);
      tft.drawString("ZAPISANO", 80, 214);
      tft.setTextDatum(TL_DATUM);
      delay(250);

      currentState = STATE_SETTINGS_MENU;
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }

    // POWROT (odrzuca niezapisane zmiany)
    if (x >= 170 && x <= 310) {
      tempScreenMaskInitialized = false;
      currentState = STATE_SETTINGS_MENU;
      wifiTouchUI_drawSettingsMenuScreen(tft);
      return;
    }
  }
}


void wifiTouchUI_handleTouchInput(int16_t x, int16_t y, TFT_eSPI& tft) {
  if (currentState == STATE_SCAN_NETWORKS) {
    tft.fillCircle(x, y, 5, YELLOW);
    delay(50);

    // --- PRAWE PRZYCISKI W MENU SKANOWANIA ---
    if (x >= 240 && x <= 315) {
      // 1. GÓRA (UP)
      if (y >= 10 && y <= 45) {
        if (networkScrollOffset > 0) {
          networkScrollOffset--;
          wifiTouchUI_drawNetworkList(tft);
        }
        return;
      }
      // 2. OFFLINE
      if (y >= 60 && y <= 95) {
        tft.fillRect(240, 60, 75, 30, YELLOW);
        tft.setTextColor(BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("OK!", 240 + 75/2, 60 + 15);
        tft.setTextDatum(TL_DATUM);
        delay(500);

        isOfflineMode = true;
        saveOfflineModePref(true);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);

        currentState = STATE_CONNECTED;
        tft.fillScreen(BLACK);
        wifiLostDetected = false;

        clearAndShowMessage(tft, "Podlacz jednorazowo WiFi do synchro. czasu");
        delay(2000);

        extern ScreenManager& getScreenManager();
        getScreenManager().setCurrentScreen(SCREEN_LOCAL_SENSORS);
        getScreenManager().resetScreenTimer();
        forceScreenRefresh(tft);
        return;
      }
      // 3. ODSWIEZ
      if (y >= 110 && y <= 145) {
        tft.fillRect(240, 110, 75, 30, GREEN);
        tft.setTextColor(WHITE);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("SCANNING", 240 + 75/2, 110 + 15);
        tft.setTextDatum(TL_DATUM);
        delay(500);

        selectedNetworkIndex = -1;
        networkScrollOffset = 0; // Reset scrolla po odświeżeniu
        scanNetworks();

        if (networkCount > 0) {
          drawNetworkList(tft);
        } else {
          drawStatusMessage(tft, "Brak sieci - Sprobuj ponownie");
          delay(2000);
          scanNetworks();
          drawNetworkList(tft);
        }
        return;
      }
      // 4. DÓŁ (DOWN)
      if (y >= 160 && y <= 195) {
        if (networkScrollOffset + 6 < networkCount) {
          networkScrollOffset++;
          wifiTouchUI_drawNetworkList(tft);
        }
        return;
      }
    }

    // --- KLIKNIĘCIE W SIEĆ ---
    if (x < 240 && y >= 25 && y <= 210) {
      int displayIndex = (y - 30) / 30;

      if (displayIndex >= 0 && displayIndex < 6) {
        int realIndex = displayIndex + networkScrollOffset;
        
        if (realIndex < networkCount) {
          selectedNetworkIndex = realIndex;
          currentSSID = networkNames[realIndex];

          tft.fillRect(0, 30 + displayIndex * 30 - 2, 240, 30, GREEN);
          delay(300);

          if (networkSecure[realIndex]) {
            currentState = STATE_ENTER_PASSWORD;
            enteredPassword = "";
            drawPasswordScreen();
          } else {
            connectToWiFi();
          }
        }
      }
    }
    return;
  }

  if (currentState == STATE_ENTER_PASSWORD) {
    wifiTouchUI_handleKeyboardTouch(x, y, tft);
    return;
  }

  if (currentState == STATE_CONNECTED) {
    if (y >= 280 && y <= 310) {
      WiFi.disconnect();
      currentState = STATE_SCAN_NETWORKS;
      scanNetworks();
      drawNetworkList(tft);
    }
    return;
  }

  if (currentState == STATE_FAILED) {
    currentState = STATE_SCAN_NETWORKS;
    drawNetworkList(tft);
    return;
  }

  if (currentState == STATE_SELECT_LOCATION) {
    wifiTouchUI_handleLocationTouch(x, y, tft);
    return;
  }

  if (currentState == STATE_ENTER_COORDINATES) {
    wifiTouchUI_handleCoordinatesTouch(x, y, tft);
    return;
  }

  if (currentState == STATE_SETTINGS_MENU) {
  wifiTouchUI_handleSettingsMenuTouch(x, y, tft);
  return;
  }

  if (currentState == STATE_BRIGHTNESS_SETTINGS) {
    wifiTouchUI_handleBrightnessTouch(x, y, tft);
    return;
  }

  if (currentState == STATE_SCREEN_SELECTION) {
    wifiTouchUI_handleScreenSelectionTouch(x, y, tft);
    return;
  }
  

  if (currentState == STATE_CONFIG_MODE) {

    // KLIKNIĘCIE W IKONĘ KOŁA ZĘBATEGO (prawy górny róg)
if (y >= 0 && y <= 38 && x >= 268 && x <= 318) {
  tft.fillRoundRect(274, 3, 40, 30, 4, YELLOW);
  drawGearIcon(tft, 294, 18, BLACK, YELLOW);
  delay(120);
  enterSettingsMenuMode(tft);
  return;
}

    // STRZAŁKI W TRYBIE KONFIGURACJI
    if (x >= 270 && x <= 320) {
      if (y >= 45 && y <= 90) { // UP
        if (configNetworkScrollOffset > 0) {
          configNetworkScrollOffset--;
          drawConfigModeScreen();
        }
        return;
      }
      if (y >= 100 && y <= 150) { // DOWN
        if (configNetworkScrollOffset + 5 < networkCount) {
          configNetworkScrollOffset++;
          drawConfigModeScreen();
        }
        return;
      }
    }

    // KLIKANIE SIECI (ograniczone X by nie wejść na przyciski przewijania)
    if (x < 270 && y >= 35 && y <= 160) {
      int displayIndex = (y - 35) / 25;
      
      if (displayIndex >= 0 && displayIndex < 5) {
        int realIndex = displayIndex + configNetworkScrollOffset;
        
        if (realIndex < networkCount) {
          selectedNetworkIndex = realIndex;
          currentSSID = networkNames[realIndex];

          tft.fillRect(0, 35 + displayIndex * 25, 270, 25, GREEN);
          delay(300);

          if (networkSecure[realIndex]) {
            currentState = STATE_ENTER_PASSWORD;
            enteredPassword = "";
            drawPasswordScreen();
          } else {
            connectToWiFi();
          }
        }
      }
      return;
    }

    if (y >= 190 && y <= 240) {
      int btnW = 75;
      int gap = 3;

      if (x >= 2 && x <= 2 + btnW) {
        tft.fillRect(2, 190, btnW, 45, YELLOW);
        tft.setTextColor(BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("SCAN...", 2 + btnW / 2, 190 + 22);
        tft.setTextDatum(TL_DATUM);
        delay(300);

        selectedNetworkIndex = -1;
        configNetworkScrollOffset = 0; // Reset scrolla po skanowaniu
        scanNetworks();
        drawConfigModeScreen();
        return;
      }

      if (x >= 2 + btnW + gap && x <= 2 + 2 * btnW + gap) {
        tft.fillRect(2 + btnW + gap, 190, btnW, 45, YELLOW);
        delay(300);
        enterLocationSelectionMode(tft);
        return;
      }

      if (x >= 2 + 2 * (btnW + gap) && x <= 2 + 3 * btnW + 2 * gap) {
        if (isOfflineMode) {
          tft.fillRect(2 + 2 * (btnW + gap), 190, btnW, 45, GREEN);
          tft.setTextColor(BLACK);
          tft.setTextDatum(MC_DATUM);
          tft.drawString("WIFI ON", 2 + 2 * (btnW + gap) + btnW / 2, 190 + 22);
          delay(200);

          isOfflineMode = false;
          saveOfflineModePref(false);
          WiFi.mode(WIFI_STA);

          Preferences p;
          p.begin("wifi", false);
          String savedSSID = p.getString("ssid", "");
          String savedPass = p.getString("password", "");
          p.end();

          if (savedSSID.length() > 0) {
            tft.fillScreen(BLACK);
            tft.setTextColor(WHITE);
            tft.setTextSize(2);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("Wznawianie WiFi...", tft.width() / 2, tft.height() / 2 - 20);
            tft.setTextSize(1);
            tft.drawString(savedSSID, tft.width() / 2, tft.height() / 2 + 10);

            WiFi.begin(savedSSID.c_str(), savedPass.c_str());

            int wait = 0;
            while (WiFi.status() != WL_CONNECTED && wait < 30) {
              delay(500);
              yield(); // ZMIANA: Karmimy psa w trakcie czekania!
              wait++;
            }

            if (WiFi.status() == WL_CONNECTED) {
              onWiFiConnectedTasks();
              currentState = STATE_CONNECTED;
              tft.fillScreen(COLOR_BACKGROUND);
              wifiLostDetected = false;

              extern ScreenManager& getScreenManager();
              getScreenManager().resetScreenTimer();
              getScreenManager().forceScreenRefresh(tft);
              return;
            }

            currentState = STATE_SCAN_NETWORKS;
            scanNetworks();
            drawNetworkList(tft);

            tft.fillRect(10, 210, 300, 25, RED);
            tft.setTextColor(WHITE);
            tft.setCursor(20, 220);
            tft.print("Blad polaczenia - wybierz siec");
            return;
          }

          currentState = STATE_SCAN_NETWORKS;
          scanNetworks();
          drawNetworkList(tft);
          return;
        }

        tft.fillRect(2 + 2 * (btnW + gap), 190, btnW, 45, ORANGE);
        tft.setTextColor(BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("OFF..", 2 + 2 * (btnW + gap) + btnW / 2, 190 + 22);
        delay(500);

        isOfflineMode = true;
        saveOfflineModePref(true);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);

        currentState = STATE_CONNECTED;
        tft.fillScreen(BLACK);
        wifiLostDetected = false;

        extern ScreenManager& getScreenManager();
        getScreenManager().resetScreenTimer();
        getScreenManager().setCurrentScreen(SCREEN_LOCAL_SENSORS);
        forceScreenRefresh(tft);
        return;
      }

      if (x >= 2 + 3 * (btnW + gap)) {
        tft.fillRect(2 + 3 * (btnW + gap), 190, btnW, 45, YELLOW);
        delay(100);

        Preferences p;
        p.begin("wifi", false);
        String savedSSID = p.getString("ssid", "");
        String savedPass = p.getString("password", "");
        p.end();

        if (savedSSID.length() > 0) {
          tft.fillScreen(BLACK);
          tft.setTextColor(WHITE);
          tft.setTextSize(2);
          tft.setTextDatum(MC_DATUM);
          tft.drawString("Wznawianie...", tft.width() / 2, tft.height() / 2 - 20);
          tft.setTextSize(1);
          tft.drawString(savedSSID, tft.width() / 2, tft.height() / 2 + 10);

          WiFi.begin(savedSSID.c_str(), savedPass.c_str());

          int wait = 0;
          // ZMIANA: Wydłużamy czas oczekiwania z 4 (wait < 8) do 15 sekund (wait < 30)
          while (WiFi.status() != WL_CONNECTED && wait < 30) {
            delay(500);
            yield(); // ZMIANA: Karmimy psa w trakcie czekania!
            wait++;
          }
        }

        currentState = STATE_CONNECTED;
        tft.fillScreen(BLACK);

        if (WiFi.status() == WL_CONNECTED) {
          wifiLostDetected = false;
          wifiLostTime = 0;
          reconnectAttemptInProgress = false;
          backgroundReconnectActive = false;

          extern bool isWeatherRefreshInProgress;
          extern unsigned long weatherRefreshStartMs;
          extern unsigned long weatherRefreshTimeoutMs;
          isWeatherRefreshInProgress = true;
          weatherRefreshStartMs = millis();
          weatherRefreshTimeoutMs = 5000UL;

          extern ScreenManager& getScreenManager();
          getScreenManager().resetScreenTimer();
          getScreenManager().forceScreenRefresh(tft);
        } else {
          wifiLostDetected = true;
          wifiLostTime = millis();
          lastReconnectAttempt = millis();
          wifiWasConnected = true;
        }
        return;
      }
    }
  }
}