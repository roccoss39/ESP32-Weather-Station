#include "config/location_config.h"
#include "config/secrets.h"
#include <Preferences.h>
#include <math.h>

LocationManager locationManager;

const char* mainMenuOptions[5] = {"Szczecin", "Poznan", "Zlocieniec", "Katowice", "Wlasny GPS"};

const char* LocationManager::getBuiltinCityName(int builtinIdx) const {
    if (builtinIdx < 0 || builtinIdx >= BUILTIN_CITIES_COUNT) return "";
    return mainMenuOptions[builtinIdx];
}

const WeatherLocation* LocationManager::getBuiltinDistricts(int builtinIdx, int& outCount) const {
    switch (builtinIdx) {
        case 0:
            outCount = SZCZECIN_DISTRICTS_COUNT;
            return SZCZECIN_DISTRICTS;
        case 1:
            outCount = POZNAN_DISTRICTS_COUNT;
            return POZNAN_DISTRICTS;
        case 2:
            outCount = ZLOCIENIEC_AREAS_COUNT;
            return ZLOCIENIEC_AREAS;
        case 3:
            outCount = KATOWICE_DISTRICTS_COUNT;
            return KATOWICE_DISTRICTS;
        default:
            outCount = 0;
            return nullptr;
    }
}

void LocationManager::loadCityListFromPreferences() {
    customCityCount = 0;
    hiddenDefaultCitiesMask = 0;
    memset(customCities, 0, sizeof(customCities));

    Preferences prefs;
    if (!prefs.begin("cities", true)) {
        Serial.println("ℹ️ [CITIES] Brak zapisanej listy NVS - uzywam domyslnej.");
        return;
    }

    hiddenDefaultCitiesMask = prefs.getUChar("hid", 0) & ((1U << BUILTIN_CITIES_COUNT) - 1U);
    int savedCount = prefs.getInt("cnt", 0);

    if (savedCount > 0 && savedCount <= MAX_CUSTOM_CITIES) {
        size_t expectedBytes = static_cast<size_t>(savedCount) * sizeof(CustomCityEntry);
        size_t actualBytes = prefs.getBytesLength("list");
        if (actualBytes == expectedBytes) {
            prefs.getBytes("list", customCities, expectedBytes);
            customCityCount = savedCount;
            for (int i = 0; i < customCityCount; i++) {
                customCities[i].name[sizeof(customCities[i].name) - 1] = '\0';
            }
        } else {
            Serial.printf("⚠️ [CITIES] Niezgodny rozmiar bloba (%u vs %u) - reset listy wlasnej.\n",
                          (unsigned)actualBytes, (unsigned)expectedBytes);
        }
    }

    prefs.end();
    Serial.printf("🏙️ [CITIES] NVS loaded: custom=%d, hiddenMask=0x%02X\n",
                  customCityCount, hiddenDefaultCitiesMask);
}

void LocationManager::saveCityListToPreferences() {
    Preferences prefs;
    if (!prefs.begin("cities", false)) {
        Serial.println("❌ [CITIES] Nie mozna otworzyc NVS 'cities' do zapisu!");
        return;
    }

    prefs.putUChar("hid", hiddenDefaultCitiesMask);
    prefs.putInt("cnt", customCityCount);
    if (customCityCount > 0) {
        size_t bytesToSave = static_cast<size_t>(customCityCount) * sizeof(CustomCityEntry);
        prefs.putBytes("list", customCities, bytesToSave);
    } else if (prefs.isKey("list")) {
        prefs.remove("list");
    }
    prefs.end();

    Serial.printf("💾 [CITIES] NVS saved: custom=%d, hiddenMask=0x%02X\n",
                  customCityCount, hiddenDefaultCitiesMask);
}

const CustomCityEntry* LocationManager::getCustomCity(int idx) const {
    if (idx < 0 || idx >= customCityCount) return nullptr;
    return &customCities[idx];
}

bool LocationManager::addCustomCity(const String& name, float lat, float lon, String& errorOut) {
    String trimmed = name;
    trimmed.trim();
    if (trimmed.length() == 0) {
        errorOut = "Pusta nazwa miasta";
        return false;
    }
    if (trimmed.length() >= (int)sizeof(CustomCityEntry::name)) {
        trimmed = trimmed.substring(0, sizeof(CustomCityEntry::name) - 1);
    }

    // Jeśli miasto o tej nazwie już istnieje (bez względu na wielkość liter), zaktualizuj współrzędne
    for (int i = 0; i < customCityCount; i++) {
        if (trimmed.equalsIgnoreCase(String(customCities[i].name))) {
            strncpy(customCities[i].name, trimmed.c_str(), sizeof(customCities[i].name) - 1);
            customCities[i].name[sizeof(customCities[i].name) - 1] = '\0';
            customCities[i].latitude = lat;
            customCities[i].longitude = lon;
            saveCityListToPreferences();
            return true;
        }
    }

    if (customCityCount >= MAX_CUSTOM_CITIES) {
        errorOut = "Lista pelna (max " + String(MAX_CUSTOM_CITIES) + ")";
        return false;
    }

    CustomCityEntry& entry = customCities[customCityCount];
    strncpy(entry.name, trimmed.c_str(), sizeof(entry.name) - 1);
    entry.name[sizeof(entry.name) - 1] = '\0';
    entry.latitude = lat;
    entry.longitude = lon;
    customCityCount++;

    saveCityListToPreferences();
    return true;
}

bool LocationManager::removeCustomCity(int idx) {
    if (idx < 0 || idx >= customCityCount) return false;
    for (int i = idx; i < customCityCount - 1; i++) {
        customCities[i] = customCities[i + 1];
    }
    customCityCount--;
    memset(&customCities[customCityCount], 0, sizeof(CustomCityEntry));
    saveCityListToPreferences();
    return true;
}

bool LocationManager::isBuiltinCityHidden(int builtinIdx) const {
    if (builtinIdx < 0 || builtinIdx >= BUILTIN_CITIES_COUNT) return true;
    return (hiddenDefaultCitiesMask & (1U << builtinIdx)) != 0;
}

void LocationManager::hideBuiltinCity(int builtinIdx) {
    if (builtinIdx < 0 || builtinIdx >= BUILTIN_CITIES_COUNT) return;
    hiddenDefaultCitiesMask |= static_cast<uint8_t>(1U << builtinIdx);
    saveCityListToPreferences();
}

void LocationManager::restoreAllBuiltinCities() {
    hiddenDefaultCitiesMask = 0;
    saveCityListToPreferences();
}

WeatherLocation LocationManager::makeCustomWeatherLocation(const CustomCityEntry& entry) const {
    WeatherLocation loc;
    loc.cityName = String(entry.name);
    loc.displayName = String(entry.name);
    loc.countryCode = "";
    loc.latitude = entry.latitude;
    loc.longitude = entry.longitude;
    loc.timezone = "CET-1CEST,M3.5.0/2,M10.5.0/3";
    return loc;
}

int LocationManager::getTotalCitiesCount() const {
    int count = customCityCount;
    for (int i = 0; i < BUILTIN_CITIES_COUNT; i++) {
        if (!isBuiltinCityHidden(i)) count++;
    }
    return count;
}

int LocationManager::getVisibleMainMenuCount() const {
    int count = getTotalCitiesCount();
    if (hiddenDefaultCitiesMask != 0) count++; // pozycja "[Przywroc domyslne]"
    return count;
}

CityMenuEntry LocationManager::getVisibleMainMenuEntry(int visibleIdx) const {
    CityMenuEntry result = {false, false, -1, ""};
    if (visibleIdx < 0) return result;

    int cur = 0;
    for (int i = 0; i < BUILTIN_CITIES_COUNT; i++) {
        if (!isBuiltinCityHidden(i)) {
            if (cur == visibleIdx) {
                result.isCustom = false;
                result.isRestoreItem = false;
                result.index = i;
                result.label = String(getBuiltinCityName(i));
                return result;
            }
            cur++;
        }
    }

    for (int i = 0; i < customCityCount; i++) {
        if (cur == visibleIdx) {
            result.isCustom = true;
            result.isRestoreItem = false;
            result.index = i;
            result.label = String(customCities[i].name);
            return result;
        }
        cur++;
    }

    if (hiddenDefaultCitiesMask != 0 && cur == visibleIdx) {
        result.isCustom = false;
        result.isRestoreItem = true;
        result.index = -1;
        result.label = "[Przywroc domyslne]";
    }

    return result;
}

void LocationManager::setLocation(const WeatherLocation& location) {
    Serial.println("🔄 LocationManager::setLocation() called");
    Serial.printf("📍 OLD Location: %s (%.6f, %.6f)\n", 
                  locationSet ? currentLocation.displayName.c_str() : "NONE", 
                  locationSet ? currentLocation.latitude : 0.0, 
                  locationSet ? currentLocation.longitude : 0.0);
    
    currentLocation = location;
    locationSet = true;
    
    Serial.printf("📍 NEW Location: %s (%.6f, %.6f)\n", 
                  location.displayName.c_str(), location.latitude, location.longitude);
    
    // Weekly forecast aktualizuje się automatycznie przez error mode system
    
    Serial.println("✅ Location successfully changed!");
}

WeatherLocation LocationManager::getCurrentLocation() const {
    if (!locationSet) {
        return SZCZECIN_DISTRICTS[0]; // Default: Szczecin Centrum
    }
    return currentLocation;
}

void LocationManager::loadLocationFromPreferences() {
    loadCityListFromPreferences();
    Preferences prefs;
    prefs.begin("weather", false);
    
    if (prefs.isKey("city")) {
        String savedCity = prefs.getString("city", "Warsaw");
        String savedCountry = prefs.getString("country", "PL");
        
        // LOAD CUSTOM COORDINATES if available
        if (prefs.isKey("latitude") && prefs.isKey("longitude")) {
            Serial.println("📍 Loading saved CUSTOM coordinates...");
            
            WeatherLocation customSaved;

            customSaved.cityName = savedCity; 
            customSaved.countryCode = savedCountry; 
            
            customSaved.latitude = prefs.getFloat("latitude", 53.44);
            customSaved.longitude = prefs.getFloat("longitude", 14.56);
            
        
            customSaved.displayName = prefs.getString("displayName", "Wlasny GPS");
            customSaved.timezone = "UTC0";
            
            setLocation(customSaved);
            Serial.printf("✅ Custom coordinates loaded: %s (%.6f, %.6f)\n",
                          customSaved.displayName.c_str(), customSaved.latitude, customSaved.longitude);
            prefs.end();
            return;
        }
        
        Serial.println("Loading saved location: " + savedCity + ", " + savedCountry);
        
        // Find matching location in predefined cities
        bool found = false;
        
        // 1. Check Szczecin districts
        for (int i = 0; i < SZCZECIN_DISTRICTS_COUNT; i++) {
            if (savedCity.equals(SZCZECIN_DISTRICTS[i].cityName) && 
                savedCountry.equals(SZCZECIN_DISTRICTS[i].countryCode)) {
                setLocation(SZCZECIN_DISTRICTS[i]);
                found = true;
                break;
            }
        }
        
        // 2. Check Poznan districts
        if (!found) {
            for (int i = 0; i < POZNAN_DISTRICTS_COUNT; i++) {
                if (savedCity.equals(POZNAN_DISTRICTS[i].cityName) && 
                    savedCountry.equals(POZNAN_DISTRICTS[i].countryCode)) {
                    setLocation(POZNAN_DISTRICTS[i]);
                    found = true;
                    break;
                }
            }
        }

        // 3. Check Zlocieniec areas
        if (!found) {
            for (int i = 0; i < ZLOCIENIEC_AREAS_COUNT; i++) {
                if (savedCity.equals(ZLOCIENIEC_AREAS[i].cityName) && 
                    savedCountry.equals(ZLOCIENIEC_AREAS[i].countryCode)) {
                    setLocation(ZLOCIENIEC_AREAS[i]);
                    found = true;
                    break;
                }
            }
        }

        // 4. Check Katowice districts
        if (!found) {
            for (int i = 0; i < KATOWICE_DISTRICTS_COUNT; i++) {
                if (savedCity.equals(KATOWICE_DISTRICTS[i].cityName) && 
                    savedCountry.equals(KATOWICE_DISTRICTS[i].countryCode)) {
                    setLocation(KATOWICE_DISTRICTS[i]);
                    found = true;
                    break;
                }
            }
        }
        
        if (!found) {
            Serial.println("Saved location not found in predefined cities, checking secrets.h");
            
            if (findLocationFromSecrets()) {
                Serial.println("Using location from secrets.h: " + String(WEATHER_CITY));
            } else {
                Serial.println("Location from secrets.h not found, using default");
                setDefaultLocation();
            }
        }
    } else {
        Serial.println("No saved location, checking secrets.h");
        
        // Pierwszeństwo: sprawdź secrets.h
        if (findLocationFromSecrets()) {
            Serial.println("Using location from secrets.h: " + String(WEATHER_CITY));
        } else {
            Serial.println("Location from secrets.h not found, using default");
            setDefaultLocation();
        }
    }
    
    prefs.end();
}

bool LocationManager::findLocationFromSecrets() {
    String secretsCity = String(WEATHER_CITY);
    String secretsCountry = String(WEATHER_COUNTRY);
    
    // Check Szczecin
    for (int i = 0; i < SZCZECIN_DISTRICTS_COUNT; i++) {
        if (secretsCity.equals(SZCZECIN_DISTRICTS[i].cityName) && 
            secretsCountry.equals(SZCZECIN_DISTRICTS[i].countryCode)) {
            setLocation(SZCZECIN_DISTRICTS[i]);
            return true;
        }
    }

    // Check Poznan
    for (int i = 0; i < POZNAN_DISTRICTS_COUNT; i++) {
        if (secretsCity.equals(POZNAN_DISTRICTS[i].cityName) && 
            secretsCountry.equals(POZNAN_DISTRICTS[i].countryCode)) {
            setLocation(POZNAN_DISTRICTS[i]);
            return true;
        }
    }

    // Check Zlocieniec
    for (int i = 0; i < ZLOCIENIEC_AREAS_COUNT; i++) {
        if (secretsCity.equals(ZLOCIENIEC_AREAS[i].cityName) && 
            secretsCountry.equals(ZLOCIENIEC_AREAS[i].countryCode)) {
            setLocation(ZLOCIENIEC_AREAS[i]);
            return true;
        }
    }

    // Check Katowice
    for (int i = 0; i < KATOWICE_DISTRICTS_COUNT; i++) {
        if (secretsCity.equals(KATOWICE_DISTRICTS[i].cityName) && 
            secretsCountry.equals(KATOWICE_DISTRICTS[i].countryCode)) {
            setLocation(KATOWICE_DISTRICTS[i]);
            return true;
        }
    }
    
    return false; // Nie znaleziono w zdefiniowanych listach
}

void LocationManager::saveLocationToPreferences() {
    if (!locationSet) return;
    
    Preferences prefs;
    prefs.begin("weather", false);
    
    prefs.putString("city", currentLocation.cityName);
    prefs.putString("country", currentLocation.countryCode);
    
    // SAVE COORDINATES for custom locations
    prefs.putFloat("latitude", currentLocation.latitude);
    prefs.putFloat("longitude", currentLocation.longitude);
    prefs.putString("displayName", currentLocation.displayName);
    
    prefs.end();
    Serial.printf("💾 Location saved: %s (%.6f, %.6f)\n", 
                  currentLocation.displayName.c_str(), currentLocation.latitude, currentLocation.longitude);
}

String LocationManager::buildWeatherURL(const char* apiKey) const {
    WeatherLocation loc = getCurrentLocation();
    
    char url[256];
    // Używaj COORDINATES zamiast city name dla większej precyzji  
    snprintf(url, sizeof(url), 
        "https://api.openweathermap.org/data/2.5/weather?lat=%.4f&lon=%.4f&appid=%s&units=metric&lang=en",
        loc.latitude, loc.longitude, apiKey);
    
    return String(url);
}

String LocationManager::buildForecastURL(const char* apiKey) const {
    WeatherLocation loc = getCurrentLocation();
    
    char url[256];
    // Używaj COORDINATES zamiast city name dla większej precyzji
    snprintf(url, sizeof(url), 
        "https://api.openweathermap.org/data/2.5/forecast?lat=%.4f&lon=%.4f&appid=%s&units=metric&lang=en",
        loc.latitude, loc.longitude, apiKey);
    
    return String(url);
}