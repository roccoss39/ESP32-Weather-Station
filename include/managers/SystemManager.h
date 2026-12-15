#ifndef SYSTEM_MANAGER_H
#define SYSTEM_MANAGER_H

#include <Arduino.h>
#include <esp_task_wdt.h>
#include <time.h>
#include "config/hardware_config.h"

class SystemManager {
private:
    unsigned long lastCheckTime = 0;
    uint8_t currentBrightness = 255;
    bool manualBrightnessEnabled = false;
    uint8_t manualBrightnessValue = 200;

public:
    SystemManager();
    
    void init();
    void loop();
    
    // Sterowanie jasnością i pamięć NVS
    void loadBrightnessSettings();
    void saveBrightnessSettings(bool manualEnabled, uint8_t manualValue);
    void setManualBrightnessPreview(bool manualEnabled, uint8_t manualValue);
    bool isManualBrightnessEnabled() const { return manualBrightnessEnabled; }
    uint8_t getManualBrightnessValue() const { return manualBrightnessValue; }
    
    void setBrightness(uint8_t value);
    uint8_t getCurrentBrightness() const { return currentBrightness; } 
    void restoreCorrectBrightness(); 
    void fadeBacklight(uint8_t from, uint8_t to);
    
    bool isNightDeepSleepTime(); 
};

#endif