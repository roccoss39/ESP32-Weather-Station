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
  tft.setTextFont(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 8);
  tft.println("MENU");

  // Przycisk z ikoną koła zębatego (prawy górny róg: x=274..314, y=3..33)
  tft.fillRoundRect(274, 3, 40, 30, 4, DARKGRAY);
  tft.drawRoundRect(274, 3, 40, 30, 4, WHITE);
  drawGearIcon(tft, 294, 18, WHITE, DARKGRAY);

  // Strzałki nawigacji WiFi (pokazują się tylko przy > 5 sieciach)
  if (networkCount > 5) {
    tft.fillRect(275, 50, 40, 35, DARKGRAY);
    tft.setTextColor(WHITE);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("UP", 275 + 20, 50 + 17);

    tft.fillRect(275, 110, 40, 35, DARKGRAY);
    tft.drawString("DN", 275 + 20, 110 + 17);
  }

  // Lista sieci WiFi — pośredni rozmiar (Font 2 size 1) lub fallback na Font 1 size 1
#ifdef LOAD_FONT2
  tft.setTextFont(2);
  tft.setTextSize(1);
#else
  tft.setTextFont(1);
  tft.setTextSize(1);
#endif

  int yPos = 35;
  for (int i = 0; i < min(5, networkCount - configNetworkScrollOffset); i++) {
    int netIdx = i + configNetworkScrollOffset;
    int rowCenterY = yPos + 12;

    String prefix = networkSecure[netIdx] ? "[*] " : "[ ] ";
    String displayName = networkNames[netIdx];

    const int maxTextW = 220;
    String fullText = prefix + displayName;
    if (tft.textWidth(fullText) > maxTextW) {
      while (displayName.length() > 0 && tft.textWidth(prefix + displayName + "...") > maxTextW) {
        displayName.remove(displayName.length() - 1);
      }
      fullText = prefix + displayName + "...";
    }

    tft.setTextColor(WHITE);
    tft.setTextDatum(ML_DATUM);
    tft.drawString(fullText, 10, rowCenterY);

    tft.setTextColor(WHITE);
    tft.setTextDatum(MR_DATUM);
    tft.drawString(String(networkRSSI[netIdx]), 268, rowCenterY);

    yPos += 25;
  }

  // Przywróć Font 1 dla dolnych przycisków
  int btnY = 190;
  int btnH = 45;
  int btnW = 75;
  int gap = 3;

  tft.setTextFont(1);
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

// ===== Settings submenu (Dark-mode Card UI) =====

static const uint16_t SETTINGS_HEADER_BG    = 0x1082;
static const uint16_t SETTINGS_CARD_BG      = 0x18E4;
static const uint16_t SETTINGS_CARD_PRESSED = 0x2967;
static const uint16_t SETTINGS_BORDER       = 0x31A7;
static const uint16_t SETTINGS_BACK_BG      = 0x2126;
static const uint16_t SETTINGS_BACK_BORDER  = 0x4A69;
static const uint16_t SETTINGS_TEXT_MUTED   = 0x9CD3;

static const uint16_t SETTINGS_AMBER_BG     = 0x4140;
static const uint16_t SETTINGS_AMBER_FG     = 0xFEC0;
static const uint16_t SETTINGS_CYAN_BG      = 0x0249;
static const uint16_t SETTINGS_CYAN_FG      = 0x4EFF;
static const uint16_t SETTINGS_GREEN_BG     = 0x0264;
static const uint16_t SETTINGS_GREEN_FG     = 0x3693;
static const uint16_t SETTINGS_BLUE_BG      = 0x118C;
static const uint16_t SETTINGS_BLUE_FG      = 0x653E;

enum SettingsIconType {
  ICON_SUN = 0,
  ICON_SCREENS = 1,
  ICON_TOUCH = 2,
  ICON_UPDATE = 3
};

static void drawChevronRight(TFT_eSPI& tft, int cx, int cy, uint16_t color) {
  tft.drawLine(cx - 2, cy - 5, cx + 3, cy, color);
  tft.drawLine(cx - 2, cy - 4, cx + 2, cy, color);
  tft.drawLine(cx + 3, cy, cx - 2, cy + 5, color);
  tft.drawLine(cx + 2, cy, cx - 2, cy + 4, color);
}

static void drawSettingsIcon(TFT_eSPI& tft, SettingsIconType type, int cx, int cy, uint16_t fg, uint16_t bg) {
  switch (type) {
    case ICON_SUN:
      tft.fillCircle(cx, cy, 4, fg);
      tft.drawFastVLine(cx, cy - 9, 3, fg);
      tft.drawFastVLine(cx, cy + 7, 3, fg);
      tft.drawFastHLine(cx - 9, cy, 3, fg);
      tft.drawFastHLine(cx + 7, cy, 3, fg);
      tft.drawLine(cx - 6, cy - 6, cx - 4, cy - 4, fg);
      tft.drawLine(cx + 4, cy - 4, cx + 6, cy - 6, fg);
      tft.drawLine(cx - 6, cy + 6, cx - 4, cy + 4, fg);
      tft.drawLine(cx + 4, cy + 4, cx + 6, cy + 6, fg);
      break;

    case ICON_SCREENS:
      tft.drawRect(cx - 4, cy - 8, 12, 10, fg);
      tft.fillRect(cx - 8, cy - 4, 13, 11, bg);
      tft.drawRect(cx - 8, cy - 4, 13, 11, fg);
      tft.fillRect(cx - 6, cy - 2, 9, 2, fg);
      break;

    case ICON_TOUCH:
      tft.drawCircle(cx, cy, 7, fg);
      tft.fillCircle(cx, cy, 2, fg);
      tft.drawFastVLine(cx, cy - 10, 5, fg);
      tft.drawFastVLine(cx, cy + 6, 5, fg);
      tft.drawFastHLine(cx - 10, cy, 5, fg);
      tft.drawFastHLine(cx + 6, cy, 5, fg);
      break;

    case ICON_UPDATE:
      tft.fillRect(cx - 1, cy - 8, 3, 8, fg);
      tft.fillTriangle(cx - 5, cy - 1, cx + 5, cy - 1, cx, cy + 4, fg);
      tft.fillRect(cx - 7, cy + 7, 15, 2, fg);
      tft.fillRect(cx - 7, cy + 4, 2, 4, fg);
      tft.fillRect(cx + 6, cy + 4, 2, 4, fg);
      break;
  }
}

static void drawSettingsCard(
    TFT_eSPI& tft,
    int y,
    SettingsIconType icon,
    uint16_t badgeBg,
    uint16_t accentFg,
    const char* title,
    const char* subtitle,
    const String& pillText,
    uint16_t pillBg,
    uint16_t pillFg,
    bool pressed = false) {

  const int cardX = 10;
  const int cardW = 300;
  const int cardH = 42;
  const int radius = 7;

  uint16_t bgColor = pressed ? SETTINGS_CARD_PRESSED : SETTINGS_CARD_BG;
  uint16_t borderColor = pressed ? accentFg : SETTINGS_BORDER;

  tft.fillRoundRect(cardX, y, cardW, cardH, radius, bgColor);
  tft.drawRoundRect(cardX, y, cardW, cardH, radius, borderColor);

  // Kafelek ikony po lewej
  int iconX = cardX + 8;
  int iconY = y + 6;
  tft.fillRoundRect(iconX, iconY, 30, 30, 6, badgeBg);
  drawSettingsIcon(tft, icon, iconX + 15, iconY + 15, accentFg, badgeBg);

  // Tytuł
  int textX = cardX + 48;
  tft.setTextDatum(ML_DATUM);
#ifdef LOAD_FONT2
  tft.setTextFont(2);
  tft.setTextSize(1);
#else
  tft.setTextFont(1);
  tft.setTextSize(1);
#endif
  tft.setTextColor(WHITE, bgColor);
  tft.drawString(title, textX, y + 14);

  // Podtytuł
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(SETTINGS_TEXT_MUTED, bgColor);
  tft.drawString(subtitle, textX, y + 30);

  // Opcjonalna pigułka statusu (np. AUTO, 78%, 2/6, OFFLINE)
  if (pillText.length() > 0) {
    int pillW = max(38, tft.textWidth(pillText) + 12);
    int pillH = 18;
    int pillX = cardX + cardW - 22 - pillW;
    int pillY = y + (cardH - pillH) / 2;

    tft.fillRoundRect(pillX, pillY, pillW, pillH, 5, pillBg);
    tft.drawRoundRect(pillX, pillY, pillW, pillH, 5, pillFg);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(pillFg, pillBg);
    tft.drawString(pillText, pillX + pillW / 2, pillY + pillH / 2);
  }

  // Strzałka nawigacji po prawej
  drawChevronRight(tft, cardX + cardW - 12, y + cardH / 2, pressed ? WHITE : SETTINGS_TEXT_MUTED);
  tft.setTextDatum(TL_DATUM);
}

static void drawSettingsBackButton(TFT_eSPI& tft, bool pressed = false) {
  const int btnX = 238;
  const int btnY = 6;
  const int btnW = 72;
  const int btnH = 24;

  uint16_t bg = pressed ? SETTINGS_CARD_PRESSED : SETTINGS_BACK_BG;
  uint16_t border = pressed ? SETTINGS_CYAN_FG : SETTINGS_BACK_BORDER;

  tft.fillRoundRect(btnX, btnY, btnW, btnH, 6, bg);
  tft.drawRoundRect(btnX, btnY, btnW, btnH, 6, border);

  // Mała strzałka "<"
  int ay = btnY + btnH / 2;
  tft.drawLine(btnX + 10, ay, btnX + 15, ay - 4, WHITE);
  tft.drawLine(btnX + 10, ay, btnX + 15, ay + 4, WHITE);
  tft.drawLine(btnX + 11, ay, btnX + 15, ay - 3, WHITE);
  tft.drawLine(btnX + 11, ay, btnX + 15, ay + 3, WHITE);

  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(WHITE, bg);
  tft.drawString("Wroc", btnX + 43, ay);
  tft.setTextDatum(TL_DATUM);
}

static void drawSettingsCardByIndex(TFT_eSPI& tft, int idx, bool pressed) {
  const int y = 46 + idx * 48; // 42 px karta + 6 px odstęp

  switch (idx) {
    case 0: {
      bool manual = sysManager.isManualBrightnessEnabled();
      String pill = manual
          ? (String(map(sysManager.getManualBrightnessValue(), 15, 255, 5, 100)) + "%")
          : "AUTO";
      const char* sub = manual ? "Stala jasnosc reczna" : "Tryb automatyczny";
      uint16_t pBg = manual ? SETTINGS_AMBER_BG : SETTINGS_GREEN_BG;
      uint16_t pFg = manual ? SETTINGS_AMBER_FG : SETTINGS_GREEN_FG;
      drawSettingsCard(tft, y, ICON_SUN, SETTINGS_AMBER_BG, SETTINGS_AMBER_FG,
                       "Jasnosc ekranu", sub, pill, pBg, pFg, pressed);
      break;
    }

    case 1: {
      String scrPill = String(getScreenManager().getEnabledScreensCount()) + "/" + String(TOTAL_SCREEN_COUNT);
      drawSettingsCard(tft, y, ICON_SCREENS, SETTINGS_CYAN_BG, SETTINGS_CYAN_FG,
                       "Wybor ekranow", "Ekrany w rotacji", scrPill,
                       SETTINGS_CYAN_BG, SETTINGS_CYAN_FG, pressed);
      break;
    }

    case 2:
      drawSettingsCard(tft, y, ICON_TOUCH, SETTINGS_GREEN_BG, SETTINGS_GREEN_FG,
                       "Kalibracja dotyku", "Dopasowanie panelu", "",
                       0, 0, pressed);
      break;

    case 3: {
      const char* sub = isOfflineMode ? "Wylacz tryb offline" : "Sprawdz wersje (OTA)";
      String pill = isOfflineMode ? "OFFLINE" : "";
      drawSettingsCard(tft, y, ICON_UPDATE, SETTINGS_BLUE_BG, SETTINGS_BLUE_FG,
                       "Aktualizacja systemu", sub, pill,
                       SETTINGS_AMBER_BG, SETTINGS_AMBER_FG, pressed);
      break;
    }
  }
}

void wifiTouchUI_drawSettingsMenuScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);

  // Pasek nagłówka (y: 0..35)
  tft.fillRect(0, 0, 320, 36, SETTINGS_HEADER_BG);
  tft.drawFastHLine(0, 36, 320, SETTINGS_BORDER);

  drawGearIcon(tft, 22, 18, SETTINGS_CYAN_FG, SETTINGS_HEADER_BG);

  tft.setTextDatum(ML_DATUM);
#ifdef LOAD_FONT2
  tft.setTextFont(2);
  tft.setTextSize(1);
#else
  tft.setTextFont(1);
  tft.setTextSize(2);
#endif
  tft.setTextColor(WHITE, SETTINGS_HEADER_BG);
  tft.drawString("USTAWIENIA", 40, 18);

  drawSettingsBackButton(tft, false);

  // 4 karty ustawień
  for (int i = 0; i < 4; i++) {
    drawSettingsCardByIndex(tft, i, false);
  }

  tft.setTextFont(1);
  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleSettingsMenuTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  // Przycisk "< Wroc" (prawy górny róg)
  if (y >= 0 && y <= 38 && x >= 228 && x <= 319) {
    drawSettingsBackButton(tft, true);
    delay(100);
    currentState = STATE_CONFIG_MODE;
    drawConfigModeScreen();
    return;
  }

  if (x < 10 || x > 310) return;

  // 0. Jasność ekranu (y: 46..88)
  if (y >= 46 && y <= 88) {
    drawSettingsCardByIndex(tft, 0, true);
    delay(100);
    enterBrightnessSettingsMode(tft);
    return;
  }

  // 1. Wybór ekranów (y: 94..136)
  if (y >= 94 && y <= 136) {
    drawSettingsCardByIndex(tft, 1, true);
    delay(100);
    enterScreenSelectionMode(tft);
    return;
  }

 // 2. Kalibracja dotyku (y: 142..184)
  if (y >= 142 && y <= 184) {
    drawSettingsCardByIndex(tft, 2, true);
    delay(120);

    Serial.println("🎯 Uruchamiam reczna kalibracje dotyku...");
    // Odpinamy loopTask od WDT na czas blokujacego oczekiwania na dotyk w rogach
    bool wdtWasActive = (esp_task_wdt_delete(NULL) == ESP_OK);

    runTouchCalibrationFromMenu(tft);

    if (wdtWasActive) {
      esp_task_wdt_add(NULL);
      esp_task_wdt_reset();
    }
    Serial.println("✅ Kalibracja dotyku zakonczona.");

    wifiTouchUI_drawSettingsMenuScreen(tft);
    return;
  }

  // 3. Aktualizacja systemu OTA (y: 190..232)
  if (y >= 190 && y <= 232) {
    drawSettingsCardByIndex(tft, 3, true);
    delay(120);

    tft.fillScreen(BLACK);
    tft.setTextFont(1);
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

// ===== Location screen (with persistent custom cities & delete) =====

static bool confirmDeleteCity = false;
static CityMenuEntry pendingDeleteEntry = {false, false, -1, ""};

static void triggerWeatherRefreshForNewLocation(const WeatherLocation& selectedLocation) {
  locationManager.setLocation(selectedLocation);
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
  extern unsigned long weatherRefreshTimeoutMs;
  isWeatherRefreshInProgress = true;
  weatherRefreshStartMs = millis();
  weatherRefreshTimeoutMs = 10000UL;
}

static bool parseValidCoordinate(const String& s, float minVal, float maxVal, float& outVal) {
  String t = s;
  t.trim();
  if (t.length() == 0) return false;

  bool hasDot = false;
  bool hasDigit = false;
  for (unsigned int i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c == '-') {
      if (i != 0) return false;
    } else if (c == '.') {
      if (hasDot) return false;
      hasDot = true;
    } else if (c >= '0' && c <= '9') {
      hasDigit = true;
    } else {
      return false;
    }
  }
  if (!hasDigit) return false;

  float val = t.toFloat();
  if (val < minVal || val > maxVal) return false;
  outVal = val;
  return true;
}

static const char* CITY_KEYS[4][12] = {
  {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "."},
  {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "/", "'"},
  {"a", "s", "d", "f", "g", "h", "j", "k", "l", ",", "_", ":"},
  {"z", "x", "c", "v", "b", "n", "m", "(", ")", "+", "!", "?"}
};

void wifiTouchUI_drawLocationScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 6);

  if (currentMenuState == MENU_MAIN) {
    tft.print("WYBIERZ MIASTO");

    // Przycisk + DODAJ (prawy górny róg - widoczny na ekranie 320x240)
    tft.fillRect(222, 3, 92, 24, GREEN);
    tft.drawRect(222, 3, 92, 24, WHITE);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(BLACK);
    tft.drawString("+ DODAJ", 222 + 46, 15);
    tft.setTextDatum(TL_DATUM);
  } else {
    String header = String("DZIELN.: ") + String(locationManager.getBuiltinCityName(selectedCityIndex));
    tft.print(header);
  }

  WeatherLocation currentLoc = locationManager.getCurrentLocation();

  tft.fillRect(0, 29, tft.width(), 16, BLACK);
  tft.setTextColor(YELLOW, BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 32);
  String activeLabel = currentLoc.displayName;
  if (activeLabel.length() > 38) activeLabel = activeLabel.substring(0, 38) + "..";
  tft.printf("Aktualna: %s", activeLabel.c_str());

  const WeatherLocation* districtList = nullptr;
  int itemCount = 0;

  if (currentMenuState == MENU_MAIN) {
    itemCount = locationManager.getVisibleMainMenuCount();
  } else {
    districtList = locationManager.getBuiltinDistricts(selectedCityIndex, itemCount);
  }

  if (itemCount > 0) {
    currentLocationIndex = constrain(currentLocationIndex, 0, itemCount - 1);
  } else {
    currentLocationIndex = 0;
  }

  const int maxVisibleItems = 6;
  const int listStartY = 48;
  const int rowStep = 25;
  const int rowH = 23;

  int scrollOffset = 0;
  if (currentLocationIndex >= maxVisibleItems) {
    scrollOffset = currentLocationIndex - maxVisibleItems + 1;
  }

  for (int i = 0; i < min(itemCount - scrollOffset, maxVisibleItems); i++) {
    int itemIndex = i + scrollOffset;
    int yPos = listStartY + i * rowStep;
    bool isSelected = (itemIndex == currentLocationIndex);

    if (currentMenuState == MENU_MAIN) {
      CityMenuEntry entry = locationManager.getVisibleMainMenuEntry(itemIndex);
      bool isCurrent = false;

      if (entry.isCustom) {
        const CustomCityEntry* c = locationManager.getCustomCity(entry.index);
        if (c != nullptr) {
          isCurrent = (currentLoc.displayName == entry.label &&
                       fabs(currentLoc.latitude - c->latitude) < 0.001f &&
                       fabs(currentLoc.longitude - c->longitude) < 0.001f);
        }
      } else if (!entry.isRestoreItem) {
        isCurrent = (currentLoc.cityName == entry.label);
      }

      uint16_t bgColor = isSelected ? BLUE : (isCurrent ? DARK_GREEN : BLACK);
      uint16_t borderColor = isSelected ? WHITE : (entry.isRestoreItem ? DARKGRAY : (isCurrent ? GREEN : DARKGRAY));
      tft.fillRect(8, yPos, 304, rowH, bgColor);
      tft.drawRect(8, yPos, 304, rowH, borderColor);

      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(entry.isRestoreItem ? CYAN : WHITE);

      String prefix = isSelected ? "-> " : (isCurrent ? "[x] " : "    ");
      String rowText = prefix + entry.label;
      if (rowText.length() > 28) rowText = rowText.substring(0, 28) + "..";
      tft.drawString(rowText, 14, yPos + rowH / 2);

      tft.setTextDatum(MR_DATUM);
      if (entry.isCustom) {
        const CustomCityEntry* c = locationManager.getCustomCity(entry.index);
        if (c != nullptr) {
          tft.setTextColor(YELLOW);
          tft.drawString(String(c->latitude, 2) + "," + String(c->longitude, 2), 305, yPos + rowH / 2);
        }
      } else if (!entry.isRestoreItem) {
        tft.setTextColor(TFT_LIGHTGREY);
        tft.drawString("dzielnice >", 305, yPos + rowH / 2);
      }
    } else if (districtList != nullptr) {
      bool isCurrent = (districtList[itemIndex].displayName == currentLoc.displayName &&
                        districtList[itemIndex].cityName == currentLoc.cityName);

      uint16_t bgColor = isSelected ? BLUE : (isCurrent ? DARK_GREEN : BLACK);
      tft.fillRect(8, yPos, 304, rowH, bgColor);
      tft.drawRect(8, yPos, 304, rowH, isSelected ? WHITE : (isCurrent ? GREEN : DARKGRAY));

      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(WHITE);
      String prefix = isCurrent ? "[x] " : (isSelected ? "-> " : "    ");
      tft.drawString(prefix + districtList[itemIndex].displayName, 14, yPos + rowH / 2);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_LIGHTGREY);
      tft.drawString(String(districtList[itemIndex].latitude, 4) + "," + String(districtList[itemIndex].longitude, 4),
                     305, yPos + rowH / 2);
    }
  }

  // Dolny pasek przycisków (y: 204..234 - całkowicie w granicach 240 px)
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);

  tft.fillRect(4, 204, 48, 30, DARKGRAY);
  tft.drawRect(4, 204, 48, 30, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("GORA", 4 + 24, 219);

  tft.fillRect(56, 204, 48, 30, DARKGRAY);
  tft.drawRect(56, 204, 48, 30, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("DOL", 56 + 24, 219);

  tft.fillRect(108, 204, 72, 30, GREEN);
  tft.drawRect(108, 204, 72, 30, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("WYBIERZ", 108 + 36, 219);

  if (currentMenuState == MENU_MAIN) {
    tft.fillRect(184, 204, 62, 30, RED);
    tft.drawRect(184, 204, 62, 30, WHITE);
    tft.setTextColor(WHITE);
    tft.drawString("USUN", 184 + 31, 219);

    tft.fillRect(250, 204, 66, 30, ORANGE);
    tft.drawRect(250, 204, 66, 30, WHITE);
    tft.setTextColor(BLACK);
    tft.drawString("POWROT", 250 + 33, 219);
  } else {
    tft.fillRect(184, 204, 132, 30, ORANGE);
    tft.drawRect(184, 204, 132, 30, WHITE);
    tft.setTextColor(BLACK);
    tft.drawString("POWROT DO MIAST", 184 + 66, 219);
  }

  // Okno potwierdzenia usunięcia miasta
  if (confirmDeleteCity) {
    tft.fillRect(25, 55, 270, 135, BLACK);
    tft.drawRect(25, 55, 270, 135, RED);
    tft.drawRect(27, 57, 266, 131, WHITE);

    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(2);
    tft.setTextColor(RED);
    tft.drawString("USUNAC MIASTO?", 160, 82);

    tft.setTextColor(YELLOW);
    tft.setTextSize(2);
    String delName = pendingDeleteEntry.label;
    if (delName.length() > 18) delName = delName.substring(0, 18) + "..";
    tft.drawString(delName, 160, 112);

    tft.fillRect(40, 138, 110, 38, RED);
    tft.drawRect(40, 138, 110, 38, WHITE);
    tft.setTextColor(WHITE);
    tft.drawString("TAK", 40 + 55, 157);

    tft.fillRect(170, 138, 110, 38, DARKGRAY);
    tft.drawRect(170, 138, 110, 38, WHITE);
    tft.setTextColor(WHITE);
    tft.drawString("NIE", 170 + 55, 157);
  }

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleLocationTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  // 0. Obsługa okna potwierdzenia usunięcia
  if (confirmDeleteCity) {
    if (y >= 138 && y <= 176) {
      // TAK
      if (x >= 40 && x <= 150) {
        WeatherLocation currentLoc = locationManager.getCurrentLocation();
        bool deletedActive = false;

        if (pendingDeleteEntry.isCustom) {
          const CustomCityEntry* c = locationManager.getCustomCity(pendingDeleteEntry.index);
          if (c != nullptr) {
            deletedActive = (currentLoc.displayName == pendingDeleteEntry.label &&
                             fabs(currentLoc.latitude - c->latitude) < 0.001f &&
                             fabs(currentLoc.longitude - c->longitude) < 0.001f);
          }
          locationManager.removeCustomCity(pendingDeleteEntry.index);
        } else if (!pendingDeleteEntry.isRestoreItem) {
          deletedActive = (currentLoc.cityName == pendingDeleteEntry.label);
          locationManager.hideBuiltinCity(pendingDeleteEntry.index);
        }

        confirmDeleteCity = false;

        int newCount = locationManager.getVisibleMainMenuCount();
        if (currentLocationIndex >= newCount && newCount > 0) {
          currentLocationIndex = newCount - 1;
        }

        // Jeśli usunięto aktualnie wybrane miasto, przełącz na pierwsze dostępne z listy
        if (deletedActive && locationManager.getTotalCitiesCount() > 0) {
          CityMenuEntry fallback = locationManager.getVisibleMainMenuEntry(0);
          if (fallback.isCustom) {
            const CustomCityEntry* c = locationManager.getCustomCity(fallback.index);
            if (c != nullptr) triggerWeatherRefreshForNewLocation(locationManager.makeCustomWeatherLocation(*c));
          } else if (!fallback.isRestoreItem) {
            int cnt = 0;
            const WeatherLocation* list = locationManager.getBuiltinDistricts(fallback.index, cnt);
            if (list != nullptr && cnt > 0) triggerWeatherRefreshForNewLocation(list[0]);
          }
        }

        wifiTouchUI_drawLocationScreen(tft);
        return;
      }

      // NIE
      if (x >= 170 && x <= 280) {
        confirmDeleteCity = false;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }
    }
    return;
  }

  // 1. Przycisk + DODAJ (prawy górny róg w MENU_MAIN)
  if (currentMenuState == MENU_MAIN && y >= 0 && y <= 30 && x >= 218 && x <= 318) {
    tft.fillRect(222, 3, 92, 24, YELLOW);
    delay(120);
    enterCoordinatesMode(tft);
    return;
  }

  const int maxVisibleItems = 6;
  const int listStartY = 48;
  const int rowStep = 25;

  int maxItems = 0;
  if (currentMenuState == MENU_MAIN) {
    maxItems = locationManager.getVisibleMainMenuCount();
  } else {
    locationManager.getBuiltinDistricts(selectedCityIndex, maxItems);
  }

  int scrollOffset = 0;
  if (currentLocationIndex >= maxVisibleItems) {
    scrollOffset = currentLocationIndex - maxVisibleItems + 1;
  }

  // 2. Dotknięcie wiersza listy (tylko zaznacza wiersz, aby można było kliknąć WYBIERZ lub USUN)
  if (y >= listStartY && y < listStartY + maxVisibleItems * rowStep && x >= 8 && x <= 312) {
    int clickedRow = (y - listStartY) / rowStep;
    int realIndex = clickedRow + scrollOffset;
    if (realIndex >= 0 && realIndex < maxItems) {
      currentLocationIndex = realIndex;
      wifiTouchUI_drawLocationScreen(tft);
    }
    return;
  }

  // 3. Dolny pasek przycisków (y: 202..238)
  if (y >= 202 && y <= 238) {
    // GORA
    if (x >= 4 && x <= 52) {
      if (currentLocationIndex > 0) {
        currentLocationIndex--;
        wifiTouchUI_drawLocationScreen(tft);
      }
      return;
    }

    // DOL
    if (x >= 56 && x <= 104) {
      if (currentLocationIndex < maxItems - 1) {
        currentLocationIndex++;
        wifiTouchUI_drawLocationScreen(tft);
      }
      return;
    }

    // WYBIERZ
    if (x >= 108 && x <= 180) {
      if (maxItems == 0) return;

      if (currentMenuState == MENU_MAIN) {
        CityMenuEntry entry = locationManager.getVisibleMainMenuEntry(currentLocationIndex);
        if (entry.isRestoreItem) {
          locationManager.restoreAllBuiltinCities();
          currentLocationIndex = 0;
          wifiTouchUI_drawLocationScreen(tft);
          return;
        }
        if (entry.isCustom) {
          const CustomCityEntry* c = locationManager.getCustomCity(entry.index);
          if (c != nullptr) {
            triggerWeatherRefreshForNewLocation(locationManager.makeCustomWeatherLocation(*c));
            tft.fillRect(108, 204, 72, 30, YELLOW);
            tft.setTextDatum(MC_DATUM);
            tft.setTextColor(BLACK);
            tft.setTextSize(1);
            tft.drawString("USTAWIONO", 108 + 36, 219);
            tft.setTextDatum(TL_DATUM);
            delay(200);
            wifiTouchUI_drawLocationScreen(tft);
          }
          return;
        }
        // Miasto wbudowane -> otwórz dzielnice
        selectedCityIndex = entry.index;
        currentMenuState = MENU_DISTRICTS;
        currentLocationIndex = 0;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      } else {
        int distCount = 0;
        const WeatherLocation* cityList = locationManager.getBuiltinDistricts(selectedCityIndex, distCount);
        if (cityList != nullptr && currentLocationIndex >= 0 && currentLocationIndex < distCount) {
          triggerWeatherRefreshForNewLocation(cityList[currentLocationIndex]);
          tft.fillRect(108, 204, 72, 30, YELLOW);
          tft.setTextDatum(MC_DATUM);
          tft.setTextColor(BLACK);
          tft.setTextSize(1);
          tft.drawString("USTAWIONO", 108 + 36, 219);
          tft.setTextDatum(TL_DATUM);
          delay(200);
          wifiTouchUI_drawLocationScreen(tft);
        }
        return;
      }
    }

    if (currentMenuState == MENU_MAIN) {
      // USUN
      if (x >= 184 && x <= 246) {
        if (maxItems == 0) return;
        CityMenuEntry entry = locationManager.getVisibleMainMenuEntry(currentLocationIndex);
        if (entry.isRestoreItem) return;

        if (locationManager.getTotalCitiesCount() <= 1) {
          tft.fillRect(10, 4, 300, 22, RED);
          tft.setTextDatum(MC_DATUM);
          tft.setTextColor(WHITE);
          tft.setTextSize(1);
          tft.drawString("Minimum 1 miasto musi pozostac na liscie!", 160, 15);
          tft.setTextDatum(TL_DATUM);
          delay(850);
          wifiTouchUI_drawLocationScreen(tft);
          return;
        }

        pendingDeleteEntry = entry;
        confirmDeleteCity = true;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }

      // POWROT
      if (x >= 250 && x <= 316) {
        confirmDeleteCity = false;
        currentState = STATE_CONFIG_MODE;
        drawConfigModeScreen();
        return;
      }
    } else {
      // POWROT DO MIAST (MENU_DISTRICTS)
      if (x >= 184 && x <= 316) {
        int restoreIdx = 0;
        int mainCount = locationManager.getVisibleMainMenuCount();
        for (int i = 0; i < mainCount; i++) {
          CityMenuEntry e = locationManager.getVisibleMainMenuEntry(i);
          if (!e.isCustom && !e.isRestoreItem && e.index == selectedCityIndex) {
            restoreIdx = i;
            break;
          }
        }
        currentMenuState = MENU_MAIN;
        currentLocationIndex = restoreIdx;
        wifiTouchUI_drawLocationScreen(tft);
        return;
      }
    }
  }
}

// ===== Add City / Coordinates screen =====

void wifiTouchUI_drawCoordinatesScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 4);
  tft.print("NOWE MIASTO");

  // Pole Nazwa miasta
  tft.setTextSize(1);
  tft.setTextColor(WHITE);
  tft.setCursor(10, 35);
  tft.print("Nazwa:");

  tft.fillRect(68, 28, 182, 22, DARKGRAY);
  tft.drawRect(68, 28, 182, 22, CYAN);
  tft.setCursor(74, 35);
  if (customCityName.length() > 0) {
    tft.setTextColor(YELLOW);
    tft.print(customCityName);
  } else {
    tft.setTextColor(TFT_LIGHTGREY);
    tft.print("(dotknij - wpisz)");
  }

  tft.fillRect(256, 28, 58, 22, BLUE);
  tft.drawRect(256, 28, 58, 22, WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(WHITE);
  tft.drawString("ABC", 256 + 29, 39);
  tft.setTextDatum(TL_DATUM);

  // Pole Szerokość geograficzna (Lat)
  tft.setTextColor(editingLatitude ? CYAN : WHITE);
  tft.setCursor(10, 63);
  tft.print("Szer.:");

  tft.fillRect(68, 56, 142, 22, editingLatitude ? BLUE : DARKGRAY);
  tft.drawRect(68, 56, 142, 22, editingLatitude ? WHITE : GRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(74, 63);
  tft.print(customLatitude);

  tft.setTextColor(GRAY);
  tft.setCursor(216, 63);
  tft.print("(N/S)");

  // Pole Długość geograficzna (Lon)
  tft.setTextColor(!editingLatitude ? CYAN : WHITE);
  tft.setCursor(10, 91);
  tft.print("Dlug.:");

  tft.fillRect(68, 84, 142, 22, !editingLatitude ? BLUE : DARKGRAY);
  tft.drawRect(68, 84, 142, 22, !editingLatitude ? WHITE : GRAY);
  tft.setTextColor(WHITE);
  tft.setCursor(74, 91);
  tft.print(customLongitude);

  tft.setTextColor(GRAY);
  tft.setCursor(216, 91);
  tft.print("(E/W)");

  // Przełącznik pola Lat/Lon
  tft.fillRect(256, 56, 58, 50, PURPLE);
  tft.drawRect(256, 56, 58, 50, WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(WHITE);
  tft.drawString(editingLatitude ? "DO DLG" : "DO SZR", 256 + 29, 81);

  // Klawiatura numeryczna (5 kolumn)
  const int startX = 6;
  const int keyW = 38;
  const int keyH = 30;
  const int gap = 4;

  const char* row1[5] = {"1", "2", "3", "4", "5"};
  const char* row2[5] = {"6", "7", "8", "9", "0"};

  tft.setTextSize(2);
  for (int i = 0; i < 5; i++) {
    int kx = startX + i * (keyW + gap);

    tft.fillRect(kx, 120, keyW, keyH, DARKGRAY);
    tft.drawRect(kx, 120, keyW, keyH, WHITE);
    tft.setTextColor(WHITE);
    tft.drawString(row1[i], kx + keyW / 2, 120 + keyH / 2);

    tft.fillRect(kx, 155, keyW, keyH, DARKGRAY);
    tft.drawRect(kx, 155, keyW, keyH, WHITE);
    tft.drawString(row2[i], kx + keyW / 2, 155 + keyH / 2);
  }

  // Kropka i minus
  tft.fillRect(startX, 190, keyW, keyH, DARKGRAY);
  tft.drawRect(startX, 190, keyW, keyH, WHITE);
  tft.drawString(".", startX + keyW / 2, 190 + keyH / 2);

  tft.fillRect(startX + keyW + gap, 190, keyW, keyH, DARKGRAY);
  tft.drawRect(startX + keyW + gap, 190, keyW, keyH, WHITE);
  tft.drawString("-", startX + keyW + gap + keyW / 2, 190 + keyH / 2);

  tft.setTextSize(1);
  tft.setTextColor(GRAY);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("np. 50.0647", 94, 201);

  // Prawe przyciski funkcyjne
  tft.setTextDatum(MC_DATUM);
  tft.fillRect(222, 120, 45, 30, ORANGE);
  tft.drawRect(222, 120, 45, 30, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("DEL", 222 + 22, 135);

  tft.fillRect(271, 120, 43, 30, RED);
  tft.drawRect(271, 120, 43, 30, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("C", 271 + 21, 135);

  tft.fillRect(222, 155, 92, 30, DARKGRAY);
  tft.drawRect(222, 155, 92, 30, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("COFNIJ", 222 + 46, 170);

  tft.fillRect(222, 190, 92, 30, GREEN);
  tft.drawRect(222, 190, 92, 30, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("DODAJ", 222 + 46, 205);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(GREEN);
  tft.setCursor(8, 226);
  tft.print("Nazwa opcjonalna (puste = wsp. GPS)");
}

void wifiTouchUI_handleCoordinatesTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  // Nazwa miasta lub przycisk ABC -> klawiatura ekranowa
  if (y >= 26 && y <= 52 && x >= 65 && x <= 316) {
    enterCityNameMode(tft);
    return;
  }

  // Wybór pola Szer. / Dług.
  if (y >= 55 && y <= 79 && x >= 65 && x <= 212) {
    editingLatitude = true;
    coordinatesCursorPos = customLatitude.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }
  if (y >= 83 && y <= 107 && x >= 65 && x <= 212) {
    editingLatitude = false;
    coordinatesCursorPos = customLongitude.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }
  if (y >= 56 && y <= 106 && x >= 254 && x <= 316) {
    editingLatitude = !editingLatitude;
    coordinatesCursorPos = editingLatitude ? customLatitude.length() : customLongitude.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
    return;
  }

  String& currentField = editingLatitude ? customLatitude : customLongitude;
  const int startX = 6;
  const int keyW = 38;
  const int gap = 4;

  auto appendChar = [&](char c) {
    if (currentField.length() >= 10) return;
    if (c == '-' && currentField.length() > 0) return;
    if (c == '.' && currentField.indexOf('.') >= 0) return;
    currentField += c;
    coordinatesCursorPos = currentField.length();
    wifiTouchUI_drawCoordinatesScreen(tft);
  };

  // Wiersz 1 (y: 120..150)
  if (y >= 120 && y <= 150) {
    if (x >= startX && x < startX + 5 * (keyW + gap)) {
      int col = (x - startX) / (keyW + gap);
      if (col >= 0 && col < 5 && x <= startX + col * (keyW + gap) + keyW) {
        appendChar('1' + col);
      }
      return;
    }
    if (x >= 222 && x <= 267) { // DEL
      if (currentField.length() > 0) {
        currentField.remove(currentField.length() - 1);
        coordinatesCursorPos = currentField.length();
        wifiTouchUI_drawCoordinatesScreen(tft);
      }
      return;
    }
    if (x >= 271 && x <= 315) { // C
      currentField = "";
      coordinatesCursorPos = 0;
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
  }

  // Wiersz 2 (y: 155..185)
  if (y >= 155 && y <= 185) {
    if (x >= startX && x < startX + 5 * (keyW + gap)) {
      int col = (x - startX) / (keyW + gap);
      if (col >= 0 && col < 5 && x <= startX + col * (keyW + gap) + keyW) {
        appendChar(col == 4 ? '0' : ('6' + col));
      }
      return;
    }
    if (x >= 222 && x <= 315) { // COFNIJ
      currentState = STATE_SELECT_LOCATION;
      wifiTouchUI_drawLocationScreen(tft);
      return;
    }
  }

  // Wiersz 3 (y: 190..220)
  if (y >= 190 && y <= 220) {
    if (x >= startX && x <= startX + keyW) {
      appendChar('.');
      return;
    }
    if (x >= startX + keyW + gap && x <= startX + 2 * keyW + gap) {
      appendChar('-');
      return;
    }
    if (x >= 222 && x <= 315) { // DODAJ
      float lat = 0.0f;
      float lon = 0.0f;
      if (!parseValidCoordinate(customLatitude, -90.0f, 90.0f, lat) ||
          !parseValidCoordinate(customLongitude, -180.0f, 180.0f, lon)) {
        tft.fillRect(6, 4, 308, 22, RED);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(WHITE);
        tft.setTextSize(1);
        tft.drawString("Nieprawidlowe wspolrzedne GPS!", 160, 15);
        tft.setTextDatum(TL_DATUM);
        delay(1200);
        wifiTouchUI_drawCoordinatesScreen(tft);
        return;
      }

      String finalName = customCityName;
      finalName.trim();
      if (finalName.length() == 0) {
        const char latHem = (lat >= 0.0f) ? 'N' : 'S';
        const char lonHem = (lon >= 0.0f) ? 'E' : 'W';
        finalName = String("GPS ") + String(fabs(lat), 2) + latHem + "," + String(fabs(lon), 2) + lonHem;
      }

      String err;
      if (!locationManager.addCustomCity(finalName, lat, lon, err)) {
        tft.fillRect(6, 4, 308, 22, RED);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(WHITE);
        tft.setTextSize(1);
        tft.drawString(err, 160, 15);
        tft.setTextDatum(TL_DATUM);
        delay(1200);
        wifiTouchUI_drawCoordinatesScreen(tft);
        return;
      }

      CustomCityEntry tmp;
      strncpy(tmp.name, finalName.c_str(), sizeof(tmp.name) - 1);
      tmp.name[sizeof(tmp.name) - 1] = '\0';
      tmp.latitude = lat;
      tmp.longitude = lon;
      triggerWeatherRefreshForNewLocation(locationManager.makeCustomWeatherLocation(tmp));

      tft.fillRect(222, 190, 92, 30, YELLOW);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(BLACK);
      tft.setTextSize(1);
      tft.drawString("DODANO!", 222 + 46, 205);
      tft.setTextDatum(TL_DATUM);
      delay(300);

      currentMenuState = MENU_MAIN;
      int total = locationManager.getVisibleMainMenuCount();
      currentLocationIndex = 0;
      for (int i = 0; i < total; i++) {
        CityMenuEntry e = locationManager.getVisibleMainMenuEntry(i);
        if (e.isCustom && e.label.equalsIgnoreCase(finalName)) {
          currentLocationIndex = i;
          break;
        }
      }
      currentState = STATE_SELECT_LOCATION;
      wifiTouchUI_drawLocationScreen(tft);
      return;
    }
  }
}

// ===== City name QWERTY keyboard =====

void wifiTouchUI_drawCityNameScreen(TFT_eSPI& tft) {
  tft.fillScreen(BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(CYAN);
  tft.setTextSize(2);
  tft.setCursor(10, 4);
  tft.print("NAZWA MIASTA");

  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(GRAY);
  tft.setTextSize(1);
  tft.drawString(String(customCityName.length()) + "/20", 310, 13);

  // Pole tekstowe
  tft.fillRect(10, 32, 300, 28, DARK_BLUE);
  tft.drawRect(10, 32, 300, 28, WHITE);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(WHITE);
  tft.setTextSize(2);
  tft.drawString(customCityName + "_", 16, 46);

  // Klawisze 4x12
  const int startX = 4;
  const int startY = 72;
  const int keyW = 25;
  const int keyH = 30;
  const int gap = 1;

  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  for (int row = 0; row < 4; row++) {
    for (int col = 0; col < 12; col++) {
      int kx = startX + col * (keyW + gap);
      int ky = startY + row * (keyH + gap);

      tft.fillRect(kx, ky, keyW, keyH, DARKGRAY);
      tft.drawRect(kx, ky, keyW, keyH, WHITE);

      String lbl = String(CITY_KEYS[row][col]);
      if (cityNameCaps && lbl.length() == 1 && lbl[0] >= 'a' && lbl[0] <= 'z') {
        lbl.toUpperCase();
      }
      tft.setTextColor(WHITE);
      tft.drawString(lbl, kx + keyW / 2, ky + keyH / 2);
    }
  }

  // Dolny pasek (y: 200..232)
  tft.fillRect(4, 200, 58, 32, cityNameCaps ? BLUE : DARKGRAY);
  tft.drawRect(4, 200, 58, 32, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("CAPS", 4 + 29, 216);

  tft.fillRect(66, 200, 72, 32, DARKGRAY);
  tft.drawRect(66, 200, 72, 32, WHITE);
  tft.drawString("SPACJA", 66 + 36, 216);

  tft.fillRect(142, 200, 50, 32, ORANGE);
  tft.drawRect(142, 200, 50, 32, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("DEL", 142 + 25, 216);

  tft.fillRect(196, 200, 62, 32, GREEN);
  tft.drawRect(196, 200, 62, 32, WHITE);
  tft.setTextColor(BLACK);
  tft.drawString("OK", 196 + 31, 216);

  tft.fillRect(262, 200, 54, 32, RED);
  tft.drawRect(262, 200, 54, 32, WHITE);
  tft.setTextColor(WHITE);
  tft.drawString("ANULUJ", 262 + 27, 216);

  tft.setTextDatum(TL_DATUM);
}

void wifiTouchUI_handleCityNameTouch(int16_t x, int16_t y, TFT_eSPI& tft) {
  const int startX = 4;
  const int startY = 72;
  const int keyW = 25;
  const int keyH = 30;
  const int gap = 1;

  // Siatka klawiszy 4x12
  if (y >= startY && y < startY + 4 * (keyH + gap) && x >= startX && x < startX + 12 * (keyW + gap)) {
    int row = (y - startY) / (keyH + gap);
    int col = (x - startX) / (keyW + gap);
    if (row >= 0 && row < 4 && col >= 0 && col < 12 && customCityName.length() < 20) {
      String ch = String(CITY_KEYS[row][col]);
      bool isLetter = (ch.length() == 1 && ch[0] >= 'a' && ch[0] <= 'z');
      if (cityNameCaps && isLetter) {
        ch.toUpperCase();
      }
      if (customCityName.length() == 0 && cityNameCaps && isLetter) {
        cityNameCaps = false; // auto-przełączenie na małe litery po pierwszej dużej literze
      }
      customCityName += ch;
      wifiTouchUI_drawCityNameScreen(tft);
    }
    return;
  }

  // Dolne przyciski (y: 198..236)
  if (y >= 198 && y <= 236) {
    if (x >= 4 && x <= 62) { // CAPS
      cityNameCaps = !cityNameCaps;
      wifiTouchUI_drawCityNameScreen(tft);
      return;
    }
    if (x >= 66 && x <= 138) { // SPACJA
      if (customCityName.length() > 0 && customCityName.length() < 20) {
        customCityName += " ";
        wifiTouchUI_drawCityNameScreen(tft);
      }
      return;
    }
    if (x >= 142 && x <= 192) { // DEL
      if (customCityName.length() > 0) {
        customCityName.remove(customCityName.length() - 1);
        wifiTouchUI_drawCityNameScreen(tft);
      }
      return;
    }
    if (x >= 196 && x <= 258) { // OK
      customCityName.trim();
      currentState = STATE_ENTER_COORDINATES;
      wifiTouchUI_drawCoordinatesScreen(tft);
      return;
    }
    if (x >= 262 && x <= 316) { // ANULUJ
      customCityName = customCityNameBackup;
      currentState = STATE_ENTER_COORDINATES;
      wifiTouchUI_drawCoordinatesScreen(tft);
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
  int fillW = (constrain(progressPercent, 0, 100) * 296) / 100;
  tft.fillRect(10, 10, 300, 20, BLACK);
  tft.drawRect(10, 10, 300, 20, WHITE);
  if (fillW > 0) {
    tft.fillRect(12, 12, fillW, 16, YELLOW);
  }
  tft.setTextColor(WHITE, BLACK);
  tft.setTextSize(1);
  tft.setTextDatum(TC_DATUM);
  tft.drawString(" Trzymaj... ", 160, 35);
  tft.setTextDatum(TL_DATUM);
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

  if (currentState == STATE_ENTER_CITY_NAME) {
    wifiTouchUI_handleCityNameTouch(x, y, tft);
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
          weatherRefreshTimeoutMs = 8000UL;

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