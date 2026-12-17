#ifndef SCREEN_MANAGER_H
#define SCREEN_MANAGER_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "config/timing_config.h" 
#include <Preferences.h>

#define TEST_MODE 0
#define TEST_SCREEN SCREEN_CURRENT_WEATHER

#define TOTAL_SCREEN_COUNT 6
static_assert(TOTAL_SCREEN_COUNT >= 1 && TOTAL_SCREEN_COUNT <= 8, "Maska uint8_t obsluguje maksymalnie 8 ekranow");
#define ALL_SCREENS_MASK static_cast<uint8_t>((1U << TOTAL_SCREEN_COUNT) - 1U)

extern bool isOfflineMode;


enum ScreenType {
  SCREEN_CURRENT_WEATHER = 0,
  SCREEN_FORECAST = 1,
  SCREEN_WEEKLY = 2,
  SCREEN_LOCAL_SENSORS = 3,
  SCREEN_PRESSURE = 4,
  SCREEN_IMAGE = 5,
};

class ScreenManager {
private:
    ScreenType currentScreen = SCREEN_CURRENT_WEATHER;
    unsigned long lastScreenSwitch = 0;
    static const unsigned long SCREEN_SWITCH_INTERVAL = SCREEN_SWITCH_INTERVAL_; 

    uint8_t enabledScreensMask = ALL_SCREENS_MASK;

    uint8_t sanitizeMask(uint8_t mask) const {
        mask &= ALL_SCREENS_MASK;
        return (mask == 0) ? ALL_SCREENS_MASK : mask;
    }

public:
    ScreenManager() {
        lastScreenSwitch = millis();
        enabledScreensMask = ALL_SCREENS_MASK;
        Serial.println("📱 ScreenManager initialized");
    }
    
    // --- ZARZĄDZANIE AKTYWNYMI EKRANAMI (NVS - odporne na OTA) ---
    void loadScreenSettings() {
        Preferences prefs;
        prefs.begin("settings", true);
        enabledScreensMask = sanitizeMask(prefs.getUChar("scr_mask", ALL_SCREENS_MASK));
        prefs.end();

        if (!isScreenEnabled(currentScreen)) {
            currentScreen = getFirstEnabledScreen();
        }
        Serial.printf("📱 [SCREENS] NVS loaded mask: 0x%02X (%d/%d aktywnych)\n",
                      enabledScreensMask, getEnabledScreensCount(), TOTAL_SCREEN_COUNT);
    }

    void saveScreenSettings(uint8_t mask) {
        enabledScreensMask = sanitizeMask(mask);

        Preferences prefs;
        prefs.begin("settings", false);
        prefs.putUChar("scr_mask", enabledScreensMask);
        prefs.end();

        if (!isScreenEnabled(currentScreen)) {
            currentScreen = getFirstEnabledScreen();
        }
        Serial.printf("💾 [SCREENS] NVS saved mask: 0x%02X (%d/%d aktywnych)\n",
                      enabledScreensMask, getEnabledScreensCount(), TOTAL_SCREEN_COUNT);
    }



    bool isScreenEnabled(ScreenType screen) const {
        int idx = static_cast<int>(screen);
        if (idx < 0 || idx >= TOTAL_SCREEN_COUNT) return false;
        return (enabledScreensMask & (1U << idx)) != 0;
    }


    // --- GETTERY ---
    ScreenType getCurrentScreen() const { return currentScreen; }
    unsigned long getLastSwitch() const { return lastScreenSwitch; }
    unsigned long getSwitchInterval() const { return SCREEN_SWITCH_INTERVAL; }
    uint8_t getEnabledScreensMask() const {
        return enabledScreensMask;
    }
    int getEnabledScreensCount() const {
        int count = 0;
        for (int i = 0; i < TOTAL_SCREEN_COUNT; i++) {
            if (enabledScreensMask & (1U << i)) count++;
        }
        return count;
    }

    ScreenType getFirstEnabledScreen() const {
        for (int i = 0; i < TOTAL_SCREEN_COUNT; i++) {
            if (enabledScreensMask & (1U << i)) {
                return static_cast<ScreenType>(i);
            }
        }
        return SCREEN_CURRENT_WEATHER;
    }

    // --- SETTERS  ---
    
    void setCurrentScreen(ScreenType screen) { 
        if (isOfflineMode) {
            bool sensorsEn = isScreenEnabled(SCREEN_LOCAL_SENSORS);
            bool imageEn   = isScreenEnabled(SCREEN_IMAGE);

            if (screen == SCREEN_LOCAL_SENSORS && sensorsEn) {
                currentScreen = SCREEN_LOCAL_SENSORS;
            } else if (screen == SCREEN_IMAGE && imageEn) {
                currentScreen = SCREEN_IMAGE;
            } else if (sensorsEn) {
                currentScreen = SCREEN_LOCAL_SENSORS;
            } else if (imageEn) {
                currentScreen = SCREEN_IMAGE;
            } else {
                Serial.println("⛔ Offline Mode: Wymuszono SENSORS zamiast ekranu internetowego");
                currentScreen = SCREEN_LOCAL_SENSORS;
            }
        } else {
            currentScreen = isScreenEnabled(screen) ? screen : getFirstEnabledScreen();
        }
        lastScreenSwitch = millis();
    }
    
    void resetScreenTimer() {
        lastScreenSwitch = millis();
        Serial.println("📱 Screen timer RESET");
    }
    
    // --- BUSINESS LOGIC ---
    
    /**
     * Sprawdza czy czas na przełączenie ekranu
     * @return true jeśli minął wyznaczony czas
     */
    bool shouldSwitchScreen() const {
        unsigned long interval = SCREEN_SWITCH_INTERVAL; // Domyślnie 10s

        if (isOfflineMode) {
            // === LOGIKA CZASU DLA OFFLINE ===
            
            if (currentScreen == SCREEN_LOCAL_SENSORS) {
                // Jeśli wyświetlamy SENSORY -> trzymamy je 2x dłużej (np. 20s)
                // Żeby zdążyć przeczytać godzinę, datę i temperaturę
                interval = SCREEN_SWITCH_INTERVAL * 2;
            } 
            else {
                // Jeśli wyświetlamy OBRAZEK -> standardowy czas (np. 10s)
                // Żeby tylko rzucić okiem na galerię
                interval = SCREEN_SWITCH_INTERVAL;
            }
        }

        return (millis() - lastScreenSwitch) >= interval;
    }
    
    /**
     * Przełącza na następny ekran w rotacji
     */
    ScreenType switchToNext() {
        ScreenType previousScreen = currentScreen;
        lastScreenSwitch = millis();

        // 1. LOGIKA DLA TRYBU OFFLINE
        if (isOfflineMode) {
            bool sensorsEn = isScreenEnabled(SCREEN_LOCAL_SENSORS);
            bool imageEn   = isScreenEnabled(SCREEN_IMAGE);

            if (sensorsEn && imageEn) {
                currentScreen = (currentScreen == SCREEN_LOCAL_SENSORS) ? SCREEN_IMAGE : SCREEN_LOCAL_SENSORS;
            } else if (imageEn) {
                currentScreen = SCREEN_IMAGE;
            } else {
                currentScreen = SCREEN_LOCAL_SENSORS;
            }
            return previousScreen;
        }

        // 2. TRYB TESTOWY
        if (TEST_MODE == 1) {
            currentScreen = TEST_SCREEN; 
            return previousScreen;
        }

        // 3. NORMALNA ROTACJA ONLINE (tylko aktywne ekrany z maski)
        int startIdx = static_cast<int>(currentScreen);
        for (int step = 1; step <= TOTAL_SCREEN_COUNT; step++) {
            ScreenType candidate = static_cast<ScreenType>((startIdx + step) % TOTAL_SCREEN_COUNT);
            if (isScreenEnabled(candidate)) {
                currentScreen = candidate;
                return previousScreen;
            }
        }

        currentScreen = getFirstEnabledScreen();
        return previousScreen;
    }
    
    void updateScreenManager() {
        if (!shouldSwitchScreen()) {
            return; 
        }
        switchToNext();
    }
    
    void renderCurrentScreen(TFT_eSPI& tft) {
        tft.fillScreen(TFT_BLACK); 
        
        if (isOfflineMode) {
            bool sensorsEn = isScreenEnabled(SCREEN_LOCAL_SENSORS);
            bool imageEn   = isScreenEnabled(SCREEN_IMAGE);
            if (currentScreen != SCREEN_LOCAL_SENSORS && currentScreen != SCREEN_IMAGE) {
                currentScreen = (!sensorsEn && imageEn) ? SCREEN_IMAGE : SCREEN_LOCAL_SENSORS;
            }
        } else if (!isScreenEnabled(currentScreen)) {
            currentScreen = getFirstEnabledScreen();
        }

        if (TEST_MODE == 1) currentScreen = TEST_SCREEN;

        resetCacheForScreen(currentScreen);

        switch(currentScreen) {
            case SCREEN_CURRENT_WEATHER: renderWeatherScreen(tft); break;
            case SCREEN_FORECAST:        renderForecastScreen(tft); break;
            case SCREEN_WEEKLY:          renderWeeklyScreen(tft); break;
            case SCREEN_LOCAL_SENSORS:   renderLocalSensorsScreen(tft); break;
            case SCREEN_IMAGE:           renderImageScreen(tft); break;
            case SCREEN_PRESSURE:        renderPressureScreen(tft); break;
        }
    }
    
    void forceScreenRefresh(TFT_eSPI& tft) {
        renderCurrentScreen(tft);
    }
    
    void switchToScreen(ScreenType screen, TFT_eSPI& tft) {
        if (isOfflineMode) {
            if (screen != SCREEN_LOCAL_SENSORS && screen != SCREEN_IMAGE) {
                Serial.println("⛔ Offline Mode: Próba wejścia na ekran internetowy zablokowana.");
                return; 
            }
        } else if (!isScreenEnabled(screen)) {
            return;
        }

        if (currentScreen == screen) return;
        
        currentScreen = screen;
        lastScreenSwitch = millis();
        renderCurrentScreen(tft);
    }
    
    // --- HELPER METHODS ---
    String getScreenName(ScreenType screen) const {
        switch(screen) {
            case SCREEN_CURRENT_WEATHER: return "WEATHER";
            case SCREEN_FORECAST: return "FORECAST";
            case SCREEN_WEEKLY: return "WEEKLY";
            case SCREEN_LOCAL_SENSORS: return "LOCAL_SENSORS";
            case SCREEN_IMAGE: return "IMAGE";
            case SCREEN_PRESSURE: return "PRESSURE";
            default: return "UNKNOWN";
        }
    }
    
    void resetCacheForScreen(ScreenType screen) {
        switch(screen) {
            case SCREEN_CURRENT_WEATHER: resetWeatherAndTimeCache(); break;
            case SCREEN_FORECAST: break;
            case SCREEN_WEEKLY: break;
            case SCREEN_IMAGE: break;
            case SCREEN_PRESSURE: break;
            default: break;
        }
    }
    
    // --- EXTERNAL METHODS ---
    void renderWeatherScreen(TFT_eSPI& tft);
    void renderForecastScreen(TFT_eSPI& tft);
    void renderWeeklyScreen(TFT_eSPI& tft);
    void renderLocalSensorsScreen(TFT_eSPI& tft);
    void renderImageScreen(TFT_eSPI& tft);
    void resetWeatherAndTimeCache();
    void renderPressureScreen(TFT_eSPI& tft);
};

void updateScreenManager();
void switchToNextScreen(TFT_eSPI& tft);
ScreenManager& getScreenManager();
void forceScreenRefresh(TFT_eSPI& tft);

#endif