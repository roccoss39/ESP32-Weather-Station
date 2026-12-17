#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>
#include <Preferences.h>
#include <sys/time.h> 
#include "wifi/offline_mode_pref.h"
#include "managers/SystemManager.h"
#include "managers/GithubUpdateManager.h"

// --- KONFIGURACJA ---
#include "config/secrets.h"
#include "config/hardware_config.h"
#include "config/display_config.h"
#include "config/timing_config.h"
#include "config/location_config.h"

// --- DANE I API ---
#include "weather/weather_data.h"
#include "weather/weather_api.h"
#include "weather/forecast_data.h"
#include "weather/forecast_api.h"
#include "weather/open_meteo_api.h"

// --- WYŚWIETLANIE ---
#include "display/current_weather_display.h"
#include "display/forecast_display.h"
#include "display/time_display.h"
#include "managers/ScreenManager.h"
#include "display/screen_manager.h"
#include "display/github_image.h"
#include "display/sensors_display.h" 
#include "display/display_pressure.h" 

// --- SENSORY ---
#include "sensors/motion_sensor.h"

// --- WIFI TOUCH INTERFACE ---
#include "wifi/wifi_touch_interface.h"

#ifdef USE_SHT31
  #include "sensors/sht31_sensor.h"
#else
  #include "sensors/dht22_sensor.h"
#endif

// === FLAGA BLOKADY WiFi PODCZAS POBIERANIA OBRAZKA ===
bool isImageDownloadInProgress = false;

// === FLAGA TRYBU OFFLINE (BEZ WIFI) ===
bool isOfflineMode = false;

// === RTC CACHE DLA SZYBKIEGO WYBUDZANIA ===
struct RTC_Weather {
    float temperature;
    float feelsLike;
    float pressure;
    int humidity;
    float windSpeed;
    int windDeg;
    int cloudiness; 
    long timezone; 
    long sunrise; // <-- PRZYWRÓCONO: Wschód słońca w pamięci RTC!
    long sunset;  // <-- PRZYWRÓCONO: Zachód słońca w pamięci RTC!
    char description[32];
    char icon[8];
};

struct RTC_ForecastItem {
    char time[8];
    float temperature;
    float windSpeed;
    char icon[8];
    char description[32];
    int precipitationChance;
};

struct RTC_DailyForecast {
    char dayName[8];
    float tempMin;
    float tempMax;
    float windMin;
    float windMax;
    char icon[8];
    int precipitationChance;
};

RTC_DATA_ATTR RTC_Weather rtcWeather;
RTC_DATA_ATTR RTC_ForecastItem rtcForecastItems[5];
RTC_DATA_ATTR int rtcForecastCount = 0;
RTC_DATA_ATTR RTC_DailyForecast rtcWeeklyDays[5];
RTC_DATA_ATTR int rtcWeeklyCount = 0;
// ZMIANA: Przechowujemy obie linie historyczne ciśnienia w pamięci RTC
RTC_DATA_ATTR float rtcMeteoPressureMsl[12];
RTC_DATA_ATTR float rtcMeteoPressureSurface[12];
RTC_DATA_ATTR bool rtcMeteoValid = false;
RTC_DATA_ATTR bool rtcHasValidWeather = false;
RTC_DATA_ATTR time_t rtcLastWeatherFetchTime = 0;

bool useCachedWeather = false; // ZMIANA: Powrót do bezpiecznej flagi cache

void saveWeatherToRTC();
void restoreWeatherFromRTC();

extern void checkWiFiConnection();
extern void handleWiFiLoss();
extern void handleBackgroundReconnect();
extern bool isWiFiLost();
void onWiFiConnectedTasks();
void checkAndShowGreeting(TFT_eSPI& tft);

// --- GLOBALNE OBIEKTY ---
TFT_eSPI tft = TFT_eSPI();
SystemManager sysManager;
RTC_DATA_ATTR int lastGreetingDay = -1;

// --- GLOBALNE FLAGI ERROR MODE ---
bool weatherErrorModeGlobal = false;
bool forecastErrorModeGlobal = false;
bool weeklyErrorModeGlobal = false;

bool isWeatherRefreshInProgress = false;
unsigned long weatherRefreshStartMs = 0;
unsigned long weatherRefreshTimeoutMs = 10000UL;

bool isNtpSyncPending = false;      
bool isLocationSavePending = false; 

// --- GLOBALNE TIMERY ---
unsigned long lastWeatherCheckGlobal = 0;
unsigned long lastForecastCheckGlobal = 0;
unsigned long lastWeeklyUpdate = 0; 

uint16_t activeTouchCalibration[5] = {0, 0, 0, 0, 0};

void setup() {
  isOfflineMode = loadOfflineModePref();
  Serial.begin(115200);
  delay(DELAY_STABILIZATION); 
  
  // === FIX NA CIEMNY EKRAN BEZ NTP ===
  // Ustawiamy domyślny czas startowy procesora na 12:00 w południe.
  // Dzięki temu, zanim stacja pobierze prawdziwy czas z internetu,
  // SystemManager będzie "myślał", że jest środek dnia i włączy 100% jasności ekranu!
  struct timeval tv;
  tv.tv_sec = 43200; // 12 godzin * 3600 sekund
  settimeofday(&tv, NULL);
  // ===================================

  // === FIX: ODCZYT TRYBU CIŚNIENIA NA STARCIE ===
  {
      Preferences prefsSettings;
      prefsSettings.begin("settings", true); // true = tylko odczyt
      showPressureAtSeaLevel = prefsSettings.getBool("msl_mode", true);
      prefsSettings.end();
      Serial.printf("📊 [INIT] Tryb cisnienia: %s\n", showPressureAtSeaLevel ? "MSL" : "GRUNT");
  }
  // ==============================================

  // ============================================================
  // 1. LOGIKA KALIBRACJI (OTA SAFE) - Z DEBUGOWANIEM
  // ============================================================
  {
      Serial.println("\n--- DEBUG START: KALIBRACJA ---");
      Preferences prefs;
      bool success = prefs.begin("touch_cal", false); 
      
      if (!success) {
          Serial.println("❌ BŁĄD KRYTYCZNY: Nie udało się otworzyć pamięci Preferences!");
      }

      bool hasKey = prefs.isKey("cal_done");
      Serial.print("❓ Czy klucz 'cal_done' istnieje w pamieci? -> ");
      Serial.println(hasKey ? "TAK" : "NIE");

      if (hasKey) {
          Serial.println("📥 ŚCIEŻKA A: Wczytywanie kalibracji z pamięci (NVS)...");
          
          activeTouchCalibration[0] = prefs.getUShort("c0", 0);
          activeTouchCalibration[1] = prefs.getUShort("c1", 0);
          activeTouchCalibration[2] = prefs.getUShort("c2", 0);
          activeTouchCalibration[3] = prefs.getUShort("c3", 0);
          activeTouchCalibration[4] = prefs.getUShort("c4", 0);
          
          Serial.print("📊 Odczytane wartości: ");
          Serial.printf("[%d, %d, %d, %d, %d]\n", 
              activeTouchCalibration[0], activeTouchCalibration[1], 
              activeTouchCalibration[2], activeTouchCalibration[3], 
              activeTouchCalibration[4]);
              
          if (activeTouchCalibration[0] == 0 && activeTouchCalibration[1] == 0) {
             Serial.println("⚠️ UWAGA: Wartości wynoszą 0! Coś poszło nie tak z zapisem wcześniej.");
          }
      } 
      else {
          Serial.println("⚙️ ŚCIEŻKA B: Brak danych w pamięci. Pobieranie z secrets.h...");
          
          const uint16_t* factoryCal = getFactoryCalibrationFromSecrets();

          if (factoryCal != nullptr) {
              Serial.println("✅ Znaleziono dane w secrets.h - Zapisuję do pamięci...");
              for (int i = 0; i < 5; i++) {
                  activeTouchCalibration[i] = factoryCal[i];
                  String key = "c" + String(i);
                  size_t saved = prefs.putUShort(key.c_str(), activeTouchCalibration[i]);
                  if (saved == 0) Serial.println("❌ Błąd zapisu klucza: " + key);
              }
              
              prefs.putBool("cal_done", true); 
              Serial.println("💾 Kalibracja zapisana. Po restarcie powinna być w Ścieżce A.");
          } else {
              Serial.println("❌ BŁĄD: getFactoryCalibrationFromSecrets zwrócił NULL!");
          }
      }
      prefs.end();
      Serial.println("--- DEBUG END: KALIBRACJA ---\n");
  }
  // ============================================================

  sysManager.init(); 
  sysManager.setBrightness(0);

  esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
  
  Serial.println("=== ESP32 Weather Station ===");
  
  // === QUICK RTC WAKE CHECK ===
  if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0 && !isOfflineMode) {
      time_t now;
      time(&now);
      struct tm timeinfo;
      getLocalTime(&timeinfo, 0);
      bool hasValidTime = (timeinfo.tm_year > (2023 - 1900));

      if (hasValidTime && rtcHasValidWeather && (now - rtcLastWeatherFetchTime) < 1800) {
          useCachedWeather = true; // ZMIANA: Bezpieczna flaga, która pozwala uruchomić WiFi, ale omija API!
          Serial.println("⚡ [RTC CACHE] Znalazłem świeżą pogodę w RTC RAM (<30 min) i poprawny czas.");
          Serial.println("⚡ [RTC CACHE] Pomijam API pogodowe, ale włączam WiFi dla obrazków NASA i ciągłości połączenia.");
      }
  }

  switch(wakeup_reason) {
    case ESP_SLEEP_WAKEUP_EXT0:
      Serial.println("🔥 WAKE UP: PIR Motion Detected!");
      break;

    case ESP_SLEEP_WAKEUP_TIMER:
      Serial.println("⏰ WAKE UP: NOCNA AKTUALIZACJA (03:00)");

      if (isOfflineMode) {
        Serial.println("[OFFLINE] Skipping nightly GitHub update (offline mode)");
        esp_sleep_enable_ext0_wakeup((gpio_num_t)PIR_PIN, 1);
        esp_deep_sleep_start();
      }

      // === JITTER ===
      {
         int jitterSeconds = random(0, FIRMWARE_UPDATE_JITTER + 1);
         Serial.printf("🎲 Jitter: Czekam %d sekund przed sprawdzeniem aktualizacji...\n", jitterSeconds);
         for(int i=0; i<jitterSeconds; i++) {
             delay(1000); 
             sysManager.loop(); 
         }
      }
      
      {
          Preferences prefs;
          prefs.begin("wifi", true);
          String ssid = prefs.getString("ssid", WIFI_SSID); 
          String pass = prefs.getString("password", WIFI_PASSWORD);
          prefs.end();

          Serial.print("Connecting to WiFi for update: ");
          Serial.println(ssid);
          
          WiFi.begin(ssid.c_str(), pass.c_str());
          
          int retries = 0;
          while (WiFi.status() != WL_CONNECTED && retries < 40) {
              delay(500);
              yield();
              Serial.print(".");
              retries++;
              sysManager.loop(); 
          }
          
          if (WiFi.status() == WL_CONNECTED) {
              Serial.println("\n✅ WiFi Connected. Checking GitHub...");
              GithubUpdateManager updateMgr;
              updateMgr.checkForUpdate(); 
          } else {
              Serial.println("\n❌ WiFi Failed. Update skipped.");
          }
      }
      
      Serial.println("💤 Wracam spać do rana...");
      Serial.flush();
      esp_sleep_enable_ext0_wakeup((gpio_num_t)PIR_PIN, 1); 
      esp_deep_sleep_start(); 
      break;

    case ESP_SLEEP_WAKEUP_UNDEFINED:
    default:
      Serial.println("🚀 COLD START: Power On/Reset");
      break;
  }

  tft.init();
  tft.setRotation(1);
  
  // Aplikacja kalibracji (z globalnej zmiennej)
  const uint16_t* cal = getTouchCalibration();
  if (cal) {
      tft.setTouch(const_cast<uint16_t*>(cal));
      Serial.println("✅ Touch calibration applied.");
  }
  else {
      Serial.println("⚠️ No touch calibration found");
  }

  tft.fillScreen(COLOR_BACKGROUND);

  sysManager.restoreCorrectBrightness();

  tft.setTextColor(COLOR_TIME, COLOR_BACKGROUND);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(FONT_SIZE_LARGE);

  tft.drawString("WEATHER STATION", tft.width() / 2, tft.height() / 2 - 20);
  
  if (!isOfflineMode) { // ZMIANA: Zawsze łączymy się z siecią (jeśli nie jesteśmy w trybie offline)
      tft.drawString("Laczenie WiFi...", tft.width() / 2, tft.height() / 2 + 20);
      
      // --- AUTO-CONNECT ---
      Preferences prefs;
      prefs.begin("wifi", true); 
      String savedSSID = prefs.getString("ssid", "");
      String savedPassword = prefs.getString("password", "");
      prefs.end();
      
      String connectSSID = (savedSSID.length() > 0) ? savedSSID : WIFI_SSID;
      String connectPassword = (savedSSID.length() > 0) ? savedPassword : WIFI_PASSWORD;

      if (savedSSID.length() > 0) Serial.println("AUTO-CONNECT to saved WiFi: " + connectSSID);
      else Serial.println("Using default WiFi from secrets.h: " + connectSSID);

      WiFi.begin(connectSSID.c_str(), connectPassword.c_str());
      int attempts = 0;
      
      while (WiFi.status() != WL_CONNECTED && attempts < 30) { 
        delay(500);
        yield();
        Serial.print(".");
        attempts++;
      }
      
      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi connected!");
        Serial.print("IP: ");
        Serial.println(WiFi.localIP());

        Serial.println("Configuring time from NTP server...");
        // ZMIANA: Google jako główny serwer, następnie pool.ntp.org, na końcu własny
        configTzTime(TIMEZONE_INFO, "time.google.com", "pool.ntp.org", NTP_SERVER);

        Serial.print("Waiting for time synchronization...");
        struct tm timeinfo;
        int retry = 0;
        const int retry_count = 5; 

        while (!getLocalTime(&timeinfo, 5000) || timeinfo.tm_year < (2023 - 1900)) {
            Serial.print(".");
            delay(1000);
            retry++;
            if (retry > retry_count) {
                Serial.println("\nFailed to synchronize time!");
                break; 
            }
        }

        if (retry <= retry_count) {
          Serial.println("\nTime synchronized successfully!");
        }
      } else {
        Serial.println("\nWiFi failed - funkcje API niedostępne");
        tft.fillScreen(COLOR_BACKGROUND);
        tft.setTextColor(TFT_WHITE, COLOR_BACKGROUND);
        tft.setTextSize(2);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("Brak polaczenia WiFi", tft.width() / 2, tft.height() / 2 - 20);
        tft.setTextSize(1);
        tft.drawString("Sprawdz ustawienia sieci", tft.width() / 2, tft.height() / 2 + 10);
        delay(3000);
      }
  }
  
  tft.fillScreen(COLOR_BACKGROUND); 

  getScreenManager().loadScreenSettings();

  if (isOfflineMode) {
    extern ScreenManager& getScreenManager();
    getScreenManager().setCurrentScreen(SCREEN_LOCAL_SENSORS);
    getScreenManager().resetScreenTimer();
  }
  
  initMotionSensor();

  // TYLKO SHT31 / DHT (Bez BME280)
  #ifdef USE_SHT31
    initSHT31(); 
  #else
    initDHT22(); 
  #endif

  locationManager.loadLocationFromPreferences();

  if (!isOfflineMode) { // ZMIANA: Zawsze uruchamiamy interfejs dotykowy (chyba że to tryb offline)
    initWiFiTouchInterface();
  } else {
    Serial.println("[OFFLINE] Boot: skipping WiFi touch interface init");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    exitWiFiConfigMode();
  }

  initNASAImageSystem();
  
  if (WiFi.status() == WL_CONNECTED && !isOfflineMode) {
      struct tm timeinfo;
      if (!getLocalTime(&timeinfo, 10) || timeinfo.tm_year < (2023 - 1900)) {
          Serial.println("\nAwaryjna synchronizacja czasu NTP...");
          // ZMIANA: Google jako główny serwer
          configTzTime(TIMEZONE_INFO, "time.google.com", "pool.ntp.org", NTP_SERVER);
          int retry = 0;
          while (!getLocalTime(&timeinfo, 500) || timeinfo.tm_year < (2023 - 1900)) {
              Serial.print(".");
              delay(500);
              yield(); 
              retry++;
              if (retry > 10) break; 
          }
          if (retry <= 10) {
              Serial.println("\nTime synchronized successfully (Emergency)!");
          } else {
              Serial.println("\nEmergency time sync failed!");
          }
      }
  }

  if (WiFi.status() == WL_CONNECTED && !useCachedWeather) {
    Serial.println("Pobieranie danych pogodowych...");
    
    tft.fillScreen(COLOR_BACKGROUND); // <--- TUTAJ PRZYWRÓCONA POPRAWKA! CZYŚCI EKRAN PO "LACZENIE WIFI..."
    
    tft.setTextColor(TFT_YELLOW, COLOR_BACKGROUND);
    tft.setTextSize(2);
    tft.drawString("LADOWANIE", tft.width() / 2, tft.height() / 2 - 20);
    tft.setTextSize(1);
    tft.drawString("Pobieranie pogody...", tft.width() / 2, tft.height() / 2 + 10);
    
    getWeather();
    delay(150);
    fetchOpenMeteoPressure();
    delay(150);

    // ZMIANA: Sprawdzamy OBIE funkcje, zanim uznamy, że jest błąd
    if (!weather.isValid || !isOpenMeteoDataValid()) {
      weatherErrorModeGlobal = true;
      lastWeatherCheckGlobal = millis() - WEATHER_FORCE_REFRESH;
      Serial.println("Weather/Pressure error mode AKTYWNY");
    }
    
    tft.drawString("Pobieranie prognozy...", tft.width() / 2, tft.height() / 2 + 10);
    getForecast();
    delay(150);

    if (isOpenMeteoDataValid()) {
        const float* meteoData = getOpenMeteoPressureHistory();
        weather.pressure = meteoData[11];
    }
    
    generateWeeklyForecast();
    
    if (!forecast.isValid) {
      forecastErrorModeGlobal = true;
      lastForecastCheckGlobal = millis() - WEATHER_FORCE_REFRESH;
      Serial.println("Forecast error mode AKTYWNY");
    }
    
    if (weather.isValid && forecast.isValid) {
      Serial.println("Dane załadowane - uruchamiam ekrany");
      saveWeatherToRTC(); // Zapisanie świeżej paczki do RTC
    }
  } else if (useCachedWeather || rtcHasValidWeather) {
      Serial.println("⚡ Odtwarzam dane z pamięci RTC...");
      restoreWeatherFromRTC();
  }
  
  getScreenManager().resetScreenTimer();
  Serial.println("📱 Timer ekranu zresetowany - 10s do następnego przełączenia");
  
  checkAndShowGreeting(tft);

  sysManager.restoreCorrectBrightness(); // Aktualizacja jasności z poprawnym czasem

  Serial.println("=== STACJA POGODOWA GOTOWA ===");
}


void loop() {
  sysManager.loop(); 

  updateDisplayPowerState(tft, isWiFiConfigActive());

  #ifdef USE_SHT31
    updateSHT31(); 
  #else
    updateDHT22();
  #endif

  if (getDisplayState() == DISPLAY_SLEEPING) {
    delay(50); 
    return;
  }

  if (isWiFiConfigActive()) {
    handleWiFiTouchLoop(tft);
    return; 
  }

  if (isNtpSyncPending && !isOfflineMode) {
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 10) && timeinfo.tm_year > (2023 - 1900)) {
        Serial.println("\nTime synchronized successfully! (from loop)");
        isNtpSyncPending = false; 
    }
  }

  if (isLocationSavePending) {
    Serial.println("LOOP: Zapisywanie lokalizacji...");
    locationManager.saveLocationToPreferences();
    isLocationSavePending = false; 
        }

        
  if (isWeatherRefreshInProgress) {
    const bool timedOut = (millis() - weatherRefreshStartMs) >= weatherRefreshTimeoutMs;
    const bool haveWeather = weather.isValid;
    const bool haveForecast = forecast.isValid && forecast.count > 0;
    const bool haveWeekly = weeklyForecast.isValid && weeklyForecast.count > 0;

    if (timedOut || (haveWeather && haveForecast && haveWeekly)) {
      isWeatherRefreshInProgress = false;

      if (!isWiFiConfigActive() && getDisplayState() != DISPLAY_SLEEPING) {
        ScreenType activeScreen = getScreenManager().getCurrentScreen();
        if (activeScreen != SCREEN_LOCAL_SENSORS && activeScreen != SCREEN_IMAGE) {
          getScreenManager().resetScreenTimer();
          getScreenManager().forceScreenRefresh(tft);
        }
      }
    }
  }

  // ZMIANA: Zawsze sprawdzamy zrywanie WiFi (zapewnia to, że auto-reconnect zadziała zawsze!)
  if (!isOfflineMode) {
      static unsigned long lastWiFiSystemCheck = 0;
      if (millis() - lastWiFiSystemCheck > WIFI_STATUS_CHECK_INTERVAL) { 
        lastWiFiSystemCheck = millis();
        checkWiFiConnection();
        handleWiFiLoss();
        handleBackgroundReconnect();
      }
  }
  
  if (checkWiFiLongPress(tft)) {
    Serial.println("🌐 LONG PRESS - Entering WiFi config!");
    enterWiFiConfigMode(tft);
    return;
  }
  
  if (Serial.available()) {
    char command = Serial.read();
    
    if (WiFi.status() == WL_CONNECTED) {
        if (command == 'f' || command == 'F') getForecast();
        else if (command == 'w' || command == 'W') getWeather();
        else if (command == 'x' || command == 'X') generateWeeklyForecast();
        else if (command == 'r' || command == 'R') {
        Serial.println("🔄 Zdalny restart stacji...");
        delay(500);
        ESP.restart();
        }
        else if (command == 'u' || command == 'U') {
            if (isOfflineMode) {
              Serial.println("[OFFLINE] Skipping GitHub update test (offline mode)");
            } else {
              Serial.println("🧪 TEST: Wymuszam sprawdzenie aktualizacji z GitHuba...");
              GithubUpdateManager updateMgr;
              updateMgr.checkForUpdate(); 
              Serial.println("🏁 Koniec testu aktualizacji.");
            }
        }
    } else {
        if (strchr("fwxuFWXU", command)) {
            Serial.println("❌ Ignoruję komendę: Brak połączenia WiFi (lub Tryb Offline)");
        }
    }
  }

  
  if (!isWiFiLost() || isOfflineMode) { // ZMIANA: Poprawka sprawdzania na ekranach
    updateScreenManager();
  }

  if (!isOfflineMode) {
      unsigned long weeklyInterval = weeklyErrorModeGlobal ? WEEKLY_UPDATE_ERROR : WEEKLY_UPDATE_INTERVAL;
      if (millis() - lastWeeklyUpdate >= weeklyInterval) {
        lastWeeklyUpdate = millis();
        if (WiFi.status() == WL_CONNECTED) {
          if (generateWeeklyForecast()) weeklyErrorModeGlobal = false;
          else weeklyErrorModeGlobal = true;
        }
      }

      unsigned long weatherInterval = weatherErrorModeGlobal ? WEATHER_UPDATE_ERROR : WEATHER_UPDATE_NORMAL;
      if (millis() - lastWeatherCheckGlobal >= weatherInterval) {
        if (WiFi.status() == WL_CONNECTED) {
          getWeather();
          fetchOpenMeteoPressure();
          
          // ZMIANA: Wyłącz tryb awaryjny TYLKO wtedy, gdy obie funkcje zwróciły sukces
          if (weather.isValid && isOpenMeteoDataValid()) {
            weatherErrorModeGlobal = false;
          } else {
            weatherErrorModeGlobal = true;
          }
        }
        lastWeatherCheckGlobal = millis();
      }

      unsigned long forecastInterval = forecastErrorModeGlobal ? WEATHER_UPDATE_ERROR : 1800000; 
      if (millis() - lastForecastCheckGlobal >= forecastInterval) {
        if (WiFi.status() == WL_CONNECTED) {
          getForecast();
          if (forecast.isValid) forecastErrorModeGlobal = false;
          else forecastErrorModeGlobal = true;
        }
        lastForecastCheckGlobal = millis();
      }
  } 

  // --- ODŚWIEŻANIE ZAWARTOŚCI EKRANU ---
  static ScreenType previousScreen = static_cast<ScreenType>(255);
  static unsigned long lastDisplayUpdate = 0;
  
  if (!isWiFiLost() || isOfflineMode) {
    ScreenType currentScreen = getScreenManager().getCurrentScreen();
    
    if (currentScreen != previousScreen) {
      switchToNextScreen(tft);
      previousScreen = currentScreen;
      lastDisplayUpdate = millis();
    }
    else if (millis() - lastDisplayUpdate > DISPLAY_UPDATE_INTERVAL) {
    
      // 1. Ekran Pogody (Tylko czas)
      if (currentScreen == SCREEN_CURRENT_WEATHER && !isWiFiConfigActive()) {
         displayTime(tft);
      }
      // 2. Ekran Sensorów (SHT31/DHT22)
      else if (currentScreen == SCREEN_LOCAL_SENSORS) {
          displayLocalSensors(tft, true); // true = tylko odśwież liczby (bez migania)
      }

      lastDisplayUpdate = millis();
    }
  } 

  delay(50); 
}

void onWiFiConnectedTasks() {
    isWeatherRefreshInProgress = true;
    weatherRefreshStartMs = millis();
    weatherRefreshTimeoutMs = 10000UL;

    Serial.println("onWiFiConnectedTasks: WiFi connected. Triggering NON-BLOCKING NTP sync...");
    // ZMIANA: Google jako główny serwer dla reconnectów
    configTzTime(TIMEZONE_INFO, "time.google.com", "pool.ntp.org", NTP_SERVER);
    isNtpSyncPending = true; 
    
    Serial.println("Forcing immediate API fetch...");
    weatherErrorModeGlobal = true;
    forecastErrorModeGlobal = true;
    weeklyErrorModeGlobal = true;
    
    lastWeatherCheckGlobal = millis() - WEATHER_FORCE_REFRESH;
    lastForecastCheckGlobal = millis() - WEATHER_FORCE_REFRESH;
    lastWeeklyUpdate = millis() - WEEKLY_UPDATE_INTERVAL; 
}

void checkAndShowGreeting(TFT_eSPI& tft) {
    extern bool isOfflineMode;
    if (isOfflineMode) return; // W trybie offline nie znamy czasu, ignorujemy

    struct tm timeinfo;
    // Sprawdzamy, czy czas jest zsynchronizowany (rok > 2023)
    if (getLocalTime(&timeinfo, 0) && timeinfo.tm_year > (2023 - 1900)) {
        
        // Jeśli jest między 5:00 a 11:00 rano
        if (timeinfo.tm_hour >= 5 && timeinfo.tm_hour < 24) {
            
            // Jeśli dzisiaj się jeszcze nie witaliśmy (tm_yday to dzień roku 0-365)
            if (lastGreetingDay != timeinfo.tm_yday) {
                lastGreetingDay = timeinfo.tm_yday; // Zapisz, że powitanie zaliczone
                
                Serial.println("☀️ Wyświetlam powitanie: Dzien dobry!");
                tft.fillScreen(TFT_BLACK);
                tft.setTextColor(TFT_WHITE, TFT_BLACK);
                tft.setTextDatum(MC_DATUM);
                tft.setTextSize(3);
                tft.drawString("Dzien dobry!", tft.width() / 2, tft.height() / 2);
                
                delay(3000); // Wyświetlaj przez 3 sekundy
                
                // Wymuś odświeżenie całego ekranu, żeby powrócić do normalnego interfejsu
                extern void forceScreenRefresh(TFT_eSPI& tft);
                forceScreenRefresh(tft);
            }
        }
    }
}

// =========================================================================
// FUNKCJE OBSŁUGI PAMIĘCI RTC RAM
// =========================================================================
void saveWeatherToRTC() {
    if (!weather.isValid) return;

    rtcWeather.temperature = weather.temperature;
    rtcWeather.feelsLike = weather.feelsLike;
    rtcWeather.pressure = weather.pressure;
    rtcWeather.humidity = weather.humidity;
    rtcWeather.windSpeed = weather.windSpeed;
    rtcWeather.windDeg = weather.windDeg;
    rtcWeather.cloudiness = weather.cloudiness; 
    rtcWeather.timezone = weather.timezone; 
    rtcWeather.sunrise = weather.sunrise; 
    rtcWeather.sunset = weather.sunset;   
    strncpy(rtcWeather.description, weather.description.c_str(), 31);
    rtcWeather.description[31] = '\0';
    strncpy(rtcWeather.icon, weather.icon.c_str(), 7);
    rtcWeather.icon[7] = '\0';

    rtcForecastCount = forecast.count;
    for (int i = 0; i < forecast.count && i < 5; i++) {
        strncpy(rtcForecastItems[i].time, forecast.items[i].time.c_str(), 7);
        rtcForecastItems[i].time[7] = '\0';
        rtcForecastItems[i].temperature = forecast.items[i].temperature;
        rtcForecastItems[i].windSpeed = forecast.items[i].windSpeed;
        strncpy(rtcForecastItems[i].icon, forecast.items[i].icon.c_str(), 7);
        rtcForecastItems[i].icon[7] = '\0';
        strncpy(rtcForecastItems[i].description, forecast.items[i].description.c_str(), 31);
        rtcForecastItems[i].description[31] = '\0';
        rtcForecastItems[i].precipitationChance = forecast.items[i].precipitationChance;
    }

    rtcWeeklyCount = weeklyForecast.count;
    for (int i = 0; i < weeklyForecast.count && i < 5; i++) {
        strncpy(rtcWeeklyDays[i].dayName, weeklyForecast.days[i].dayName.c_str(), 7);
        rtcWeeklyDays[i].dayName[7] = '\0';
        rtcWeeklyDays[i].tempMin = weeklyForecast.days[i].tempMin;
        rtcWeeklyDays[i].tempMax = weeklyForecast.days[i].tempMax;
        rtcWeeklyDays[i].windMin = weeklyForecast.days[i].windMin;
        rtcWeeklyDays[i].windMax = weeklyForecast.days[i].windMax;
        strncpy(rtcWeeklyDays[i].icon, weeklyForecast.days[i].icon.c_str(), 7);
        rtcWeeklyDays[i].icon[7] = '\0';
        rtcWeeklyDays[i].precipitationChance = weeklyForecast.days[i].precipitationChance;
    }

    rtcMeteoValid = isOpenMeteoDataValid();
    if (rtcMeteoValid) {
        const float* mslHistory = getOpenMeteoPressureMslHistory();
        const float* surfHistory = getOpenMeteoPressureSurfaceHistory();
        for (int i = 0; i < 12; i++) {
            rtcMeteoPressureMsl[i] = mslHistory[i];
            rtcMeteoPressureSurface[i] = surfHistory[i];
        }
    }

    time(&rtcLastWeatherFetchTime);
    rtcHasValidWeather = true;

    Serial.println("💾 [RTC Cache] Zapisano paczkę pogody do RTC RAM!");
}

void restoreWeatherFromRTC() {
    weather.temperature = rtcWeather.temperature;
    weather.feelsLike = rtcWeather.feelsLike;
    weather.pressure = rtcWeather.pressure;
    weather.humidity = rtcWeather.humidity;
    weather.windSpeed = rtcWeather.windSpeed;
    weather.windDeg = rtcWeather.windDeg;
    weather.cloudiness = rtcWeather.cloudiness; 
    weather.timezone = rtcWeather.timezone; 
    weather.sunrise = rtcWeather.sunrise; 
    weather.sunset = rtcWeather.sunset;   
    weather.description = String(rtcWeather.description);
    weather.icon = String(rtcWeather.icon);
    weather.isValid = true;

    forecast.count = rtcForecastCount;
    for (int i = 0; i < rtcForecastCount && i < 5; i++) {
        forecast.items[i].time = String(rtcForecastItems[i].time);
        forecast.items[i].temperature = rtcForecastItems[i].temperature;
        forecast.items[i].windSpeed = rtcForecastItems[i].windSpeed;
        forecast.items[i].icon = String(rtcForecastItems[i].icon);
        forecast.items[i].description = String(rtcForecastItems[i].description);
        forecast.items[i].precipitationChance = rtcForecastItems[i].precipitationChance;
    }
    forecast.isValid = true;

    weeklyForecast.count = rtcWeeklyCount;
    for (int i = 0; i < rtcWeeklyCount && i < 5; i++) {
        weeklyForecast.days[i].dayName = String(rtcWeeklyDays[i].dayName);
        weeklyForecast.days[i].tempMin = rtcWeeklyDays[i].tempMin;
        weeklyForecast.days[i].tempMax = rtcWeeklyDays[i].tempMax;
        weeklyForecast.days[i].windMin = rtcWeeklyDays[i].windMin;
        weeklyForecast.days[i].windMax = rtcWeeklyDays[i].windMax;
        weeklyForecast.days[i].icon = String(rtcWeeklyDays[i].icon);
        weeklyForecast.days[i].precipitationChance = rtcWeeklyDays[i].precipitationChance;
    }
    weeklyForecast.isValid = true;

    if (rtcMeteoValid) {
        extern void setOpenMeteoPressureHistory(const float* mslData, const float* surfData);
        setOpenMeteoPressureHistory(rtcMeteoPressureMsl, rtcMeteoPressureSurface);
        
        // === FIX: AKTUALIZACJA CIŚNIENIA GŁÓWNEGO PO WYBUDZENIU ===
        weather.pressure = showPressureAtSeaLevel ? rtcMeteoPressureMsl[11] : rtcMeteoPressureSurface[11];
    }

    Serial.println("♻️ [RTC Cache] Pomyślnie odtworzono pogodę na ekranie!");
}