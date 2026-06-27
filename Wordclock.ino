#include <FastLED.h>
#include "secrets.h"

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <time.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>

void applyWifiStatusVisuals();

/* ========== Hardware / layout ========== */
#define DATA_PIN 5
#define NUM_LEDS 114

CRGB leds[NUM_LEDS];
CRGB targetLeds[NUM_LEDS];

WebServer server(80);
Preferences prefs;

WiFiUDP udp;
const unsigned int UDP_PORT = 8888;

/* ========== Defaults ========== */
const uint8_t DEFAULT_DAY_BRI_PERCENT = 80;
const uint8_t DEFAULT_NIGHT_BRI_PERCENT = 20;
const uint8_t DEFAULT_NIGHT_START = 22;  // Uhrzeit Nacht
const uint8_t DEFAULT_NIGHT_END = 6;     // Uhrzeit Tag
const CRGB DEFAULT_COLOR = CRGB(255, 225, 200);
const uint8_t DEFAULT_DIALECT = 0;  // 0 = West, 1 = Ost

/* ========== Stored settings (runtime) ========== */
uint8_t dayBrightPercent = DEFAULT_DAY_BRI_PERCENT;
uint8_t nightBrightPercent = DEFAULT_NIGHT_BRI_PERCENT;
uint8_t nightStartHour = DEFAULT_NIGHT_START;
uint8_t nightEndHour = DEFAULT_NIGHT_END;
CRGB WORD_COLOR = DEFAULT_COLOR;
uint8_t dialectMode = DEFAULT_DIALECT;
uint8_t effectMode = 0;
bool bedtimeMode = false;
volatile bool notificationActive = false;
volatile uint32_t notificationStartTime = 0;
volatile uint8_t notificationCycleCount = 0;
volatile uint8_t notificationType = 0; // 0=Ripple, 1=Wave, 2=Spiral, 3=Pulse, 4=Firework

/* Hourly Chime */
volatile bool hourlyChimeActive = false;
int8_t lastChimeHour = -1;
int lastMinute = -1;
// WLAN-Zugangsdaten aus secrets.h
const String storedSSID = SECRET_SSID;
const String storedPass = SECRET_PASS;

/* Preference keys */
const char *P_NS = "nightStart";
const char *P_NE = "nightEnd";
const char *P_DB = "dayB";
const char *P_NB = "nightB";
const char *P_R = "rc";
const char *P_G = "gc";
const char *P_B = "bc";
const char *P_DI = "di";
const char *P_TZ = "tz_idx";
const char *P_EM = "em";
const char *P_BT = "bedtime";

/* Zeitzonen */
const char* TZ_OPTIONS[] = {
  "CET-1CEST,M3.5.0,M10.5.0/3", // Europa/Berlin
  "GMT0BST,M3.5.0/1,M10.5.0",   // London
  "EST5EDT,M3.2.0,M11.1.0",     // New York
  "PST8PDT,M3.2.0,M11.1.0",     // Los Angeles
  "UTC0"                        // UTC
};
const char* TZ_NAMES[] = {
  "Europa/Berlin (MEZ/MESZ)",
  "Europa/London (GMT/BST)",
  "USA Ostküste (EST/EDT)",
  "USA Westküste (PST/PDT)",
  "UTC"
};
uint8_t timezoneIndex = 0;

/* ========== WIFI / NTP status ========== */
bool wifiConnecting = false;
bool ntpSynced = false;

/* Pulsing */
int pulseValue = 10;
int pulseDir = 8;

/* Status LED indices (layout-abhängig) */
const uint8_t WIFI_LEDS_DE[4] = { 37, 38, 39, 40 };  // WIFI-Position auf deutschem Board
const uint8_t WIFI_LEDS_EN[4] = { 7, 8, 9, 10 };     // WIFI-Position auf englischem Board

inline const uint8_t* getWifiLeds() {
  return (dialectMode == 2) ? WIFI_LEDS_EN : WIFI_LEDS_DE;
}

/* ========== Word mapping (dein Layout) ========== */
/* BASIS */
const uint8_t ES_IST[] = { 0, 1, 3, 4, 5 };
const uint8_t UHR[] = { 101, 100, 99 };

/* MINUTEN */
const uint8_t FUENF[] = { 7, 8, 9, 10 };
const uint8_t ZEHN[] = { 18, 19, 20, 21 };
const uint8_t ZWANZIG[] = { 11, 12, 13, 14, 15, 16, 17 };
const uint8_t VIERTEL[] = { 26, 27, 28, 29, 30, 31, 32 };
const uint8_t VOR[] = { 41, 42, 43 };
const uint8_t NACH[] = { 33, 34, 35, 36 };
const uint8_t HALB[] = { 44, 45, 46, 47 };

/* DREIVIERTEL (LEDs 22-32) */
const uint8_t DREIVIERTEL[] = { 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 };

/* STUNDEN */
const uint8_t DREI[] = { 66, 67, 68, 69 };
const uint8_t VIER_H[] = { 73, 74, 75, 76 };
const uint8_t FUENF_H[] = { 51, 52, 53, 54 };
const uint8_t EINS[] = { 62, 63, 64, 65 };
const uint8_t ZWEI[] = { 55, 56, 57, 58 };
const uint8_t SECHS[] = { 83, 84, 85, 86, 87 };
const uint8_t ACHT[] = { 77, 78, 79, 80 };
const uint8_t SIEBEN[] = { 88, 89, 90, 91, 92, 93 };
const uint8_t ZWOELF[] = { 94, 95, 96, 97, 98 };
const uint8_t ZEHN_H[] = { 106, 107, 108, 109 };
const uint8_t NEUN[] = { 103, 104, 105, 106 };
const uint8_t ELF[] = { 49, 50, 51 };
const uint8_t EIN[] = { 63, 64, 65 };

/* ========== English Word mapping (alternative layout) ========== */
/* BASIS */
const uint8_t EN_IT_IS[] = { 0, 1, 3, 4 };
const uint8_t EN_OCLOCK[] = { 99, 100, 101, 102, 103, 104 };

/* MINUTES */
const uint8_t EN_FIVE[] = { 28, 29, 30, 31 };
const uint8_t EN_TEN[] = { 36, 37, 38 };
const uint8_t EN_TWENTY[] = { 22, 23, 24, 25, 26, 27 };
const uint8_t EN_QUARTER[] = { 13, 14, 15, 16, 17, 18, 19 };
const uint8_t EN_HALF[] = { 40, 41, 42, 43 };

const uint8_t EN_PAST[] = { 44, 45, 46, 47 };
const uint8_t EN_TO[] = { 33, 34 };

/* HOURS */
const uint8_t EN_ONE[] = { 63, 64, 65 };
const uint8_t EN_TWO[] = { 74, 75, 76 };
const uint8_t EN_THREE[] = { 59, 58, 57, 56, 55 };
const uint8_t EN_FOUR[] = { 66, 67, 68, 69 };
const uint8_t EN_FIVE_H[] = { 70, 71, 72, 73 };
const uint8_t EN_SIX[] = { 60, 61, 62 };
const uint8_t EN_SEVEN[] = { 88, 89, 90, 91, 92 };
const uint8_t EN_EIGHT[] = { 83, 84, 85, 86, 87 };
const uint8_t EN_NINE[] = { 51, 52, 53, 54 };
const uint8_t EN_TEN_H[] = { 107, 108, 109 };
const uint8_t EN_ELEVEN[] = { 77, 78, 79, 80, 81, 82 };
const uint8_t EN_TWELVE[] = { 93, 94, 95, 96, 97, 98 };

/* MINUTENPUNKTE */
const uint8_t MIN_LEDS[4] = { 110, 111, 112, 113 };

/* ========== Helpers: avoid touching WIFI_LEDS when drawing words ========== */

inline bool isWifiLed(uint8_t idx) {
  // Nur WIFI LEDs blockieren, wenn Status-Anzeige aktiv ist
  // (Verbindungsaufbau, getrennt, oder warte auf NTP)
  // Im Normalbetrieb werden die LEDs für Wörter freigegeben.
  if (!wifiConnecting && WiFi.status() == WL_CONNECTED && ntpSynced) return false;
  const uint8_t* wifiLeds = getWifiLeds();
  for (uint8_t i = 0; i < 4; i++)
    if (wifiLeds[i] == idx) return true;
  return false;
}

/* ========== Target drawing helpers (do not write WIFI_LEDS) ========== */

void clearTarget() {
  fill_solid(targetLeds, NUM_LEDS, CRGB::Black);
}

void setWordTarget(const uint8_t *arr, uint8_t len) {
  for (uint8_t i = 0; i < len; i++) {
    uint8_t idx = arr[i];
    if (idx < NUM_LEDS && !isWifiLed(idx)) targetLeds[idx] = WORD_COLOR;
  }
}

void setMinuteDotsTarget(uint8_t count) {
  for (uint8_t i = 0; i < 4; i++) {
    uint8_t idx = MIN_LEDS[i];
    if (idx < NUM_LEDS) targetLeds[idx] = (i < count) ? WORD_COLOR : CRGB::Black;
  }
}

/* ========== Crossfade: blend current leds[] -> targetLeds[] (only changed pixels appear to move) ========== */

void crossFade(uint8_t steps = 45, uint16_t delayMs = 18) {
  for (uint8_t s = 0; s <= steps; s++) {
    uint8_t amt = (255 * s) / steps;
    for (int i = 0; i < NUM_LEDS; i++) {
      leds[i] = blend(leds[i], targetLeds[i], amt);
    }
    FastLED.show();
    delay(delayMs);
  }
}

/* ========== Time -> target builder ========== */

void showHourTarget(uint8_t h) {
  switch (h) {
    case 1: setWordTarget(EINS, 4); break;
    case 2: setWordTarget(ZWEI, 4); break;
    case 3: setWordTarget(DREI, 4); break;
    case 4: setWordTarget(VIER_H, 4); break;
    case 5: setWordTarget(FUENF_H, 4); break;
    case 6: setWordTarget(SECHS, 5); break;
    case 7: setWordTarget(SIEBEN, 6); break;
    case 8: setWordTarget(ACHT, 4); break;
    case 9: setWordTarget(NEUN, 4); break;
    case 10: setWordTarget(ZEHN_H, 4); break;
    case 11: setWordTarget(ELF, 3); break;
    case 12: setWordTarget(ZWOELF, 5); break;
  }
}

void showHourTargetEN(uint8_t h) {
  switch (h) {
    case 1: setWordTarget(EN_ONE, 3); break;
    case 2: setWordTarget(EN_TWO, 3); break;
    case 3: setWordTarget(EN_THREE, 5); break; // note: EN_THREE has indices 59,58,57,56,55 -> length 5
    case 4: setWordTarget(EN_FOUR, 4); break;
    case 5: setWordTarget(EN_FIVE_H, 4); break;
    case 6: setWordTarget(EN_SIX, 3); break;
    case 7: setWordTarget(EN_SEVEN, 5); break;
    case 8: setWordTarget(EN_EIGHT, 5); break;
    case 9: setWordTarget(EN_NINE, 4); break;
    case 10: setWordTarget(EN_TEN_H, 3); break;
    case 11: setWordTarget(EN_ELEVEN, 6); break;
    case 12: setWordTarget(EN_TWELVE, 6); break;
  }
}

/* determine whether 'hour' falls into night mode given nightStart/nightEnd (handles wrap around midnight) */
bool isNightHour(uint8_t hour) {
  if (nightStartHour == nightEndHour) return false;  // degenerate: no night
  if (nightStartHour < nightEndHour) {
    return (hour >= nightStartHour && hour < nightEndHour);
  } else {
    // e.g., 22 .. 6
    return (hour >= nightStartHour || hour < nightEndHour);
  }
}

void buildTimeTarget(int hourVal, int minuteVal) {

  // set brightness according to night/day percentage
  uint8_t effectivePercent = isNightHour(hourVal) ? nightBrightPercent : dayBrightPercent;
  uint8_t brightnessVal = map(effectivePercent, 0, 100, 0, 255);
  FastLED.setBrightness(brightnessVal);

  clearTarget();

  uint8_t rounded = (minuteVal / 5) * 5;
  uint8_t extra = minuteVal % 5;

  if (dialectMode == 2) {
    // ========== English layout ==========
    setWordTarget(EN_IT_IS, 4);

    uint8_t h = hourVal % 12;
    if (h == 0) h = 12;

    switch (rounded) {
      case 0:
        showHourTargetEN(h);
        setWordTarget(EN_OCLOCK, 6);
        break;
      case 5:
        setWordTarget(EN_FIVE, 4);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 10:
        setWordTarget(EN_TEN, 3);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 15:
        setWordTarget(EN_QUARTER, 7);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 20:
        setWordTarget(EN_TWENTY, 6);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 25:
        setWordTarget(EN_TWENTY, 6);
        setWordTarget(EN_FIVE, 4);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 30:
        setWordTarget(EN_HALF, 4);
        setWordTarget(EN_PAST, 4);
        showHourTargetEN(h);
        break;
      case 35:
        setWordTarget(EN_TWENTY, 6);
        setWordTarget(EN_FIVE, 4);
        setWordTarget(EN_TO, 2);
        showHourTargetEN((h % 12) + 1);
        break;
      case 40:
        setWordTarget(EN_TWENTY, 6);
        setWordTarget(EN_TO, 2);
        showHourTargetEN((h % 12) + 1);
        break;
      case 45:
        setWordTarget(EN_QUARTER, 7);
        setWordTarget(EN_TO, 2);
        showHourTargetEN((h % 12) + 1);
        break;
      case 50:
        setWordTarget(EN_TEN, 3);
        setWordTarget(EN_TO, 2);
        showHourTargetEN((h % 12) + 1);
        break;
      case 55:
        setWordTarget(EN_FIVE, 4);
        setWordTarget(EN_TO, 2);
        showHourTargetEN((h % 12) + 1);
        break;
    }
  } else {
    // ========== German layouts (West / Ost) ==========
    setWordTarget(ES_IST, 5);

    uint8_t h = hourVal % 12;
    if (h == 0) h = 12;
    // For minutes >=25 the spoken hour is the next hour for both dialects
    if (rounded >= 25) h = (h % 12) + 1;

    if (dialectMode == 1) {
      // Ost-Logik: 15 -> "Viertel" + next hour (no "nach")
      //            45 -> "Dreiviertel" + next hour
      switch (rounded) {
        case 0:
          if (h == 1) {
            setWordTarget(EIN, 3);  // EIN UHR
          } else {
            showHourTarget(h);
          }
          setWordTarget(UHR, 3);
          break;
        case 5:
          setWordTarget(FUENF, 4);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 10:
          setWordTarget(ZEHN, 4);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 15:
          {
            uint8_t nextHour = (h % 12) + 1;
            setWordTarget(VIERTEL, 7);
            showHourTarget(nextHour);
          }
          break;
        case 20:
          setWordTarget(ZWANZIG, 7);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 25:
          setWordTarget(FUENF, 4);
          setWordTarget(VOR, 3);
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 30:
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 35:
          setWordTarget(FUENF, 4);
          setWordTarget(NACH, 4);
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 40:
          setWordTarget(ZWANZIG, 7);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
        case 45:
          setWordTarget(DREIVIERTEL, 11);
          showHourTarget(h);
          break;
        case 50:
          setWordTarget(ZEHN, 4);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
        case 55:
          setWordTarget(FUENF, 4);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
      }
    } else {
      // West-Logik
      switch (rounded) {
        case 0:
          if (h == 1) {
            setWordTarget(EIN, 3);  // EIN UHR
          } else {
            showHourTarget(h);
          }
          setWordTarget(UHR, 3);
          break;
        case 5:
          setWordTarget(FUENF, 4);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 10:
          setWordTarget(ZEHN, 4);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 15:
          setWordTarget(VIERTEL, 7);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 20:
          setWordTarget(ZWANZIG, 7);
          setWordTarget(NACH, 4);
          showHourTarget(h);
          break;
        case 25:
          setWordTarget(FUENF, 4);
          setWordTarget(VOR, 3);
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 30:
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 35:
          setWordTarget(FUENF, 4);
          setWordTarget(NACH, 4);
          setWordTarget(HALB, 4);
          showHourTarget(h);
          break;
        case 40:
          setWordTarget(ZWANZIG, 7);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
        case 45:
          setWordTarget(VIERTEL, 7);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
        case 50:
          setWordTarget(ZEHN, 4);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
        case 55:
          setWordTarget(FUENF, 4);
          setWordTarget(VOR, 3);
          showHourTarget(h);
          break;
      }
    }
  }

  setMinuteDotsTarget(extra);
  // NOTE: WIFI_LEDS remain untouched here
}

/* ========== Effect Mode Functions ========== */

#define GRID_ROWS 10
#define GRID_COLS 11

uint8_t getLedForGridPos(uint8_t row, uint8_t col) {
  if (row >= GRID_ROWS || col >= GRID_COLS) return 255;
  uint8_t baseIdx = row * GRID_COLS;
  return (row % 2 == 0) ? (baseIdx + col) : (baseIdx + (GRID_COLS - 1 - col));
}

/* --- Mode 1: Matrix Rain --- */
struct MatrixDrop {
  int8_t headRow;
  uint8_t speed;
  uint8_t counter;
};

MatrixDrop matrixDrops[GRID_COLS];
bool matrixInitialized = false;

void initMatrixDrops() {
  for (int i = 0; i < GRID_COLS; i++) {
    matrixDrops[i].headRow = -(random(1, 8));
    matrixDrops[i].speed = random(2, 5);
    matrixDrops[i].counter = 0;
  }
  matrixInitialized = true;
}

void effectMatrix(int hour, int minute) {
  if (!matrixInitialized) initMatrixDrops();
  buildTimeTarget(hour, minute);

  // Fade all grid LEDs (trailing effect)
  for (int i = 0; i < 110; i++) {
    if (!isWifiLed(i)) leds[i].fadeToBlackBy(45);
  }

  // Update and draw drops
  for (int col = 0; col < GRID_COLS; col++) {
    MatrixDrop &d = matrixDrops[col];
    d.counter++;
    if (d.counter >= d.speed) {
      d.counter = 0;
      d.headRow++;
      if (d.headRow >= GRID_ROWS + 4) {
        d.headRow = -(random(1, 8));
        d.speed = random(2, 5);
      }
    }
    // Draw head (bright white-green)
    if (d.headRow >= 0 && d.headRow < GRID_ROWS) {
      uint8_t ledIdx = getLedForGridPos(d.headRow, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx))
        leds[ledIdx] = CRGB(200, 255, 200);
    }
  }

  // Random dim green flickers
  if (random8() < 90) {
    uint8_t idx = random8(0, 110);
    if (!isWifiLed(idx)) leds[idx] += CRGB(0, random8(10, 35), 0);
  }

  // Overlay time words (brightest)
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] != CRGB::Black && !isWifiLed(i))
      leds[i] = CRGB(220, 255, 220);
  }

  // Minute dots
  for (int i = 110; i < NUM_LEDS; i++)
    leds[i] = (targetLeds[i] != CRGB::Black) ? CRGB(0, 255, 65) : CRGB::Black;

  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 2: Rainbow --- */
uint8_t rainbowHue = 0;

void effectRainbow(int hour, int minute) {
  buildTimeTarget(hour, minute);
  rainbowHue++;
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] != CRGB::Black && !isWifiLed(i)) {
      leds[i] = CHSV(rainbowHue + (i * 256 / 110), 240, 255);
    } else if (!isWifiLed(i)) {
      leds[i] = CRGB::Black;
    }
  }
  for (int i = 110; i < NUM_LEDS; i++) {
    if (targetLeds[i] != CRGB::Black) leds[i] = CHSV(rainbowHue + (i * 10), 240, 255);
    else leds[i] = CRGB::Black;
  }
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 3: Fire --- */
uint8_t fireHeat[GRID_COLS][GRID_ROWS];

CRGB WarmHeatColor(uint8_t temperature) {
  CRGB color = HeatColor(temperature);
  color.b = scale8(color.b, 10);  // Nahezu kein Blau für rein warmes Licht
  color.g = scale8(color.g, 110); // Dämpft Grün stark, um Gelb in ein tiefes, warmes Orange/Rot zu wandeln
  return color;
}

void effectFire(int hour, int minute) {
  buildTimeTarget(hour, minute);

  // Statische Variablen für den biologisch wirkenden Random-Walk der Flammenhöhe
  static int16_t targetFlameHeight = 150;
  static int16_t currentFlameHeight = 150;

  // Wähle gelegentlich ein neues Ziel für die Flammenhöhe (~4% Chance pro Frame)
  if (random8() < 4) {
    targetFlameHeight = random(50, 200); // Weiter nach unten verschoben für abwechslungsreiche Höhen
  }

  // Interpolation für sanfte Übergänge
  if (currentFlameHeight < targetFlameHeight) {
    currentFlameHeight += 4;
  } else if (currentFlameHeight > targetFlameHeight) {
    currentFlameHeight -= 4;
  }

  // Schnelles Mikro-Flackern oben drauf
  int16_t activeHeight = currentFlameHeight + random(-30, 31);
  activeHeight = constrain(activeHeight, 40, 240);

  // 1. Abkühlung mit Höhenmodulation
  // Niedrigere activeHeight -> Flamme kühlt deutlich schneller ab -> Flamme sinkt nach unten
  // Wir nutzen direkt mathematische Skalierung statt scale8 (da cooldownMultiplier > 255 sein kann)
  uint16_t cooldownMultiplier = map(activeHeight, 40, 240, 480, 256);

  for (int col = 0; col < GRID_COLS; col++) {
    for (int row = 0; row < GRID_ROWS; row++) {
      uint8_t cooldown = random8(4, 10) + ((GRID_ROWS - 1 - row) * 4);
      cooldown = (cooldown * cooldownMultiplier) >> 8; // Bitwise shift für präzise 16-Bit-Skalierung
      fireHeat[col][row] = qsub8(fireHeat[col][row], cooldown);
    }
  }

  // 2. 2D-Wärmediffusion (horizontaler Windschwenk bleibt erhalten)
  uint8_t swayVal = beatsin8(6, 8, 32);
  uint8_t weightLeft = swayVal;
  uint8_t weightRight = 40 - swayVal;
  uint8_t weightCenter = 20;

  for (int row = 0; row < GRID_ROWS - 1; row++) {
    for (int col = 0; col < GRID_COLS; col++) {
      uint8_t leftCol = (col > 0) ? col - 1 : col;
      uint8_t rightCol = (col < GRID_COLS - 1) ? col + 1 : col;

      uint16_t heatSum = fireHeat[col][row + 1] * weightCenter
                       + fireHeat[leftCol][row + 1] * weightLeft
                       + fireHeat[rightCol][row + 1] * weightRight;

      fireHeat[col][row] = heatSum / 60;
    }
  }

  // 3. Funken am Boden erzeugen
  // Intensität und Frequenz hängen ebenfalls von der aktuellen Flammenhöhe ab
  uint8_t sparkChance = map(activeHeight, 40, 240, 35, 75);
  for (int col = 0; col < GRID_COLS; col++) {
    if (random8() < sparkChance) {
      uint8_t sparkHeat = random8(110, 220); // Reduziertes Maximum für wärmeren Glutkern
      sparkHeat = scale8(sparkHeat, activeHeight);
      fireHeat[col][GRID_ROWS - 1] = qadd8(fireHeat[col][GRID_ROWS - 1], sparkHeat);
    }
    if (random8() < 12) {
      fireHeat[col][GRID_ROWS - 2] = qadd8(fireHeat[col][GRID_ROWS - 2], random8(70, 140));
    }
  }

  // 4. Hitze-Werte in Farben umsetzen
  for (int col = 0; col < GRID_COLS; col++) {
    for (int row = 0; row < GRID_ROWS; row++) {
      uint8_t ledIdx = getLedForGridPos(row, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
        uint8_t heat = fireHeat[col][row];

        if (targetLeds[ledIdx] == CRGB::Black) {
          // Hintergrund-Feuer: wärmere Farben, dezent im Hintergrund (~25% Helligkeit)
          CRGB bgFireColor = WarmHeatColor(heat);
          bgFireColor.nscale8(65);
          leds[ledIdx] = bgFireColor;
        } else {
          // Aktive Zeitanzeige: Volle Helligkeit, hochauflösender, strahlender Gold-Warmweiß-Glow
          uint8_t greenChannel = map(heat, 0, 255, 205, 245);
          uint8_t blueChannel = map(heat, 0, 255, 110, 195);
          leds[ledIdx] = CRGB(255, greenChannel, blueChannel);
        }
      }
    }
  }

  // 5. Eck-Minuten-LEDs: farblich passendes, strahlendes Bernstein-Gold
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = (targetLeds[i] != CRGB::Black) ? CRGB(255, 180, 50) : CRGB::Black;
  }

  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 4: Breathing --- */
void effectBreathing(int hour, int minute) {
  buildTimeTarget(hour, minute);
  uint8_t brightness = beatsin8(15, 30, 255);
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] != CRGB::Black && !isWifiLed(i)) {
      CRGB c = WORD_COLOR; c.nscale8(brightness); leds[i] = c;
    } else if (!isWifiLed(i)) {
      leds[i] = CRGB::Black;
    }
  }
  for (int i = 110; i < NUM_LEDS; i++) {
    if (targetLeds[i] != CRGB::Black) {
      CRGB c = WORD_COLOR; c.nscale8(brightness); leds[i] = c;
    } else { leds[i] = CRGB::Black; }
  }
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 5: Sparkle / Starry Night --- */
void effectSparkle(int hour, int minute) {
  buildTimeTarget(hour, minute);
  // Langsameres Ausfaden für ruhigeren Sternenhimmel
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] == CRGB::Black && !isWifiLed(i))
      leds[i].fadeToBlackBy(12);
  }
  // Time words: stable
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] != CRGB::Black && !isWifiLed(i))
      leds[i] = WORD_COLOR;
  }
  // Sterne: Mischung aus kühlen (bläulich) und warmen (gelblich) Farbtönen
  if (random8() < 45) {
    uint8_t idx = random8(0, 110);
    if (idx < NUM_LEDS && targetLeds[idx] == CRGB::Black && !isWifiLed(idx)) {
      uint8_t bri = random8(80, 220);
      if (random8() < 128) {
        // Kühler Stern (bläulich-weiß)
        uint8_t blueBoost = random8(30, 80);
        leds[idx] = CRGB(bri - random8(30, 60), bri - random8(10, 40), min((uint8_t)255, (uint8_t)(bri + blueBoost)));
      } else {
        // Warmer Stern (gelblich-weiß)
        uint8_t warmShift = random8(20, 60);
        leds[idx] = CRGB(min((uint8_t)255, (uint8_t)(bri + warmShift)), bri, bri - random8(40, 90));
      }
    }
  }
  for (int i = 110; i < NUM_LEDS; i++)
    leds[i] = (targetLeds[i] != CRGB::Black) ? WORD_COLOR : CRGB::Black;
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 6: Color Wave / Aurora --- */
void effectColorWave(int hour, int minute) {
  buildTimeTarget(hour, minute);
  uint16_t t = millis() / 40;
  for (int i = 0; i < 110; i++) {
    if (!isWifiLed(i)) {
      uint8_t row = i / GRID_COLS;
      uint8_t pos = i % GRID_COLS;
      uint8_t col = (row % 2 == 0) ? pos : (GRID_COLS - 1 - pos);
      uint8_t wave1 = sin8(col * 25 + t);
      uint8_t wave2 = sin8(row * 30 + t / 2);
      uint8_t hue = (wave1 + wave2) / 2;
      bool isTime = (targetLeds[i] != CRGB::Black);
      uint8_t bri = isTime ? 255 : map(sin8(col * 20 + row * 15 + t), 0, 255, 15, 90);
      leds[i] = CHSV(hue, isTime ? 160 : 220, bri);
    }
  }
  for (int i = 110; i < NUM_LEDS; i++) {
    if (targetLeds[i] != CRGB::Black)
      leds[i] = CHSV(sin8(i * 25 + t), 200, 255);
    else
      leds[i] = CRGB::Black;
  }
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Effect Dispatcher --- */
void handleApiNotify() {
  notificationStartTime = millis();
  notificationActive = true;
  
  uint8_t animType = 0;
  if (server.hasArg("type")) {
    String typeStr = server.arg("type");
    if (typeStr == "random") {
      animType = random(0, 5);
    } else if (typeStr == "ripple") {
      animType = 0;
    } else if (typeStr == "wave") {
      animType = 1;
    } else if (typeStr == "spiral") {
      animType = 2;
    } else if (typeStr == "pulse") {
      animType = 3;
    } else if (typeStr == "firework") {
      animType = 4;
    } else {
      animType = typeStr.toInt();
      if (animType > 4) animType = 0;
    }
  } else if (server.hasArg("anim")) {
    String animStr = server.arg("anim");
    if (animStr == "random") {
      animType = random(0, 5);
    } else if (animStr == "ripple") {
      animType = 0;
    } else if (animStr == "wave") {
      animType = 1;
    } else if (animStr == "spiral") {
      animType = 2;
    } else if (animStr == "pulse") {
      animType = 3;
    } else if (animStr == "firework") {
      animType = 4;
    } else {
      animType = animStr.toInt();
      if (animType > 4) animType = 0;
    }
  }
  
  notificationType = animType;
  matrixInitialized = false;
  
  String msg = "Notification triggered, type=" + String(notificationType);
  server.send(200, "application/json", "{\"status\":\"success\",\"message\":\"" + msg + "\"}");
}

/* --- Mode 8: Aurora Borealis --- */
void effectAurora(int hour, int minute) {
  buildTimeTarget(hour, minute);
  uint16_t t = millis() / 60; // Extrem langsamer, beruhigender Flow
  for (int i = 0; i < 110; i++) {
    if (!isWifiLed(i)) {
      uint8_t row = i / GRID_COLS;
      uint8_t pos = i % GRID_COLS;
      uint8_t col = (row % 2 == 0) ? pos : (GRID_COLS - 1 - pos);

      uint8_t wave1 = sin8(col * 15 + t);
      uint8_t wave2 = sin8(row * 20 - t / 2);
      uint8_t mixed = (wave1 + wave2) / 2;

      // Premium Aurora-Farbraum: Grün (85) -> Cyan (130) -> Soft-Violett (190)
      uint8_t hue = 0;
      if (mixed < 120) {
        hue = map(mixed, 0, 120, 85, 125);
      } else if (mixed < 200) {
        hue = map(mixed, 120, 200, 125, 145);
      } else {
        hue = map(mixed, 200, 255, 145, 185);
      }

      bool isTime = (targetLeds[i] != CRGB::Black);
      if (isTime) {
        // Kontraststarker, edler Pastellton für hervorragende Lesbarkeit
        leds[i] = CHSV(hue, 55, 255);
      } else {
        // Dunkles, mystisches Hintergrundleuchten
        uint8_t bri = map(sin8(col * 12 + row * 18 + t), 0, 255, 12, 55);
        leds[i] = CHSV(hue, 240, bri);
      }
    }
  }
  for (int i = 110; i < NUM_LEDS; i++) {
    if (targetLeds[i] != CRGB::Black) {
      leds[i] = CHSV(130, 100, 255);
    } else {
      leds[i] = CRGB::Black;
    }
  }
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Mode 9: Fireflies --- */
struct Firefly {
  float x;
  float y;
  float vx;
  float vy;
  uint8_t phase;
  uint8_t speed;
};

#define NUM_FIREFLIES 6
Firefly fireflies[NUM_FIREFLIES];
bool firefliesInitialized = false;

void initFireflies() {
  for (int i = 0; i < NUM_FIREFLIES; i++) {
    fireflies[i].x = random(0, GRID_COLS * 10) / 10.0;
    fireflies[i].y = random(0, GRID_ROWS * 10) / 10.0;
    fireflies[i].vx = (random(-10, 11) / 100.0);
    fireflies[i].vy = (random(-10, 11) / 100.0);
    fireflies[i].phase = random8();
    fireflies[i].speed = random(2, 5);
  }
  firefliesInitialized = true;
}

void effectFireflies(int hour, int minute) {
  if (!firefliesInitialized) initFireflies();
  buildTimeTarget(hour, minute);

  // Hintergrund langsam abdunkeln (Glühwürmchen-Spur)
  for (int i = 0; i < 110; i++) {
    if (!isWifiLed(i) && targetLeds[i] == CRGB::Black) {
      leds[i].fadeToBlackBy(35);
    }
  }

  // Update & Zeichnen der Glühwürmchen
  for (int f = 0; f < NUM_FIREFLIES; f++) {
    Firefly &ff = fireflies[f];
    ff.x += ff.vx;
    ff.y += ff.vy;

    if (random8() < 6) {
      ff.vx += (random(-5, 6) / 100.0);
      ff.vy += (random(-5, 6) / 100.0);
      ff.vx = constrain(ff.vx, -0.12, 0.12);
      ff.vy = constrain(ff.vy, -0.12, 0.12);
    }

    if (ff.x < 0) { ff.x = 0; ff.vx = -ff.vx; }
    if (ff.x >= GRID_COLS) { ff.x = GRID_COLS - 1; ff.vx = -ff.vx; }
    if (ff.y < 0) { ff.y = 0; ff.vy = -ff.vy; }
    if (ff.y >= GRID_ROWS) { ff.y = GRID_ROWS - 1; ff.vy = -ff.vy; }

    ff.phase += ff.speed;
    uint8_t brightness = sin8(ff.phase);

    if (brightness > 20) {
      int col = constrain((int)ff.x, 0, GRID_COLS - 1);
      int row = constrain((int)ff.y, 0, GRID_ROWS - 1);
      uint8_t ledIdx = getLedForGridPos(row, col);

      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx) && targetLeds[ledIdx] == CRGB::Black) {
        CRGB fireflyColor = CRGB(255, 175, 15); // Bernstein-Gold
        fireflyColor.nscale8(brightness);
        leds[ledIdx] += fireflyColor;
      }
    }
  }

  // Stabile Zeit-Anzeige
  for (int i = 0; i < 110; i++) {
    if (targetLeds[i] != CRGB::Black && !isWifiLed(i)) {
      leds[i] = WORD_COLOR;
    }
  }
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = (targetLeds[i] != CRGB::Black) ? WORD_COLOR : CRGB::Black;
  }
  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Animation 0: Ripple (cyan/gold) --- */
void drawRippleAnim(uint32_t elapsed) {
  const uint32_t WAVE_PERIOD = 1600;
  uint32_t waveCycle = elapsed % WAVE_PERIOD;
  float radius = (waveCycle / (float)WAVE_PERIOD) * 8.5;

  float centerX = 5.0;
  float centerY = 4.5;

  for (uint8_t row = 0; row < GRID_ROWS; row++) {
    for (uint8_t col = 0; col < GRID_COLS; col++) {
      uint8_t ledIdx = getLedForGridPos(row, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
        float dx = col - centerX;
        float dy = row - centerY;
        float dist = sqrt(dx * dx + dy * dy);

        float diff = abs(dist - radius);
        if (diff < 1.0) {
          float intensity = (1.0 - diff) * 255;
          CRGB outerColor = CRGB(0, 255, 230); // Cyan-blaues Leuchten außen
          CRGB innerColor = CRGB(255, 160, 20); // Goldenes Leuchten innen
          CRGB mixed = blend(innerColor, outerColor, (uint8_t)(radius * 30));
          mixed.nscale8(intensity);
          leds[ledIdx] += mixed;
        }
      }
    }
  }

  // Eckpunkte blinken blau-cyan mit (Progress über 4 Zyklen)
  uint32_t totalDuration = 6400;
  uint8_t dotBri = beatsin8(120, 0, 255, 0, (uint8_t)(elapsed * 256 / totalDuration));
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = CRGB(0, 255, 230);
    leds[i].nscale8(dotBri);
  }
}

/* --- Animation 1: Wave (magenta/blue horizontal sweep) --- */
void drawWaveAnim(uint32_t elapsed) {
  const uint32_t PERIOD = 3200;
  uint32_t cycleTime = elapsed % PERIOD;
  float progress = cycleTime / (float)PERIOD;
  float waveFront = progress * (GRID_COLS + 4) - 2;

  for (uint8_t row = 0; row < GRID_ROWS; row++) {
    float waveOffset = sin((row / (float)GRID_ROWS) * 3.14159265f) * 1.5;
    float rowFront = waveFront - waveOffset;

    for (uint8_t col = 0; col < GRID_COLS; col++) {
      uint8_t ledIdx = getLedForGridPos(row, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
        float dist = col - rowFront;
        if (dist >= 0 && dist < 3.0) {
          float intensity = 0;
          if (dist < 0.8) {
            intensity = (dist / 0.8) * 255;
          } else {
            intensity = (1.0 - ((dist - 0.8) / 2.2)) * 255;
          }
          if (intensity < 0) intensity = 0;

          CRGB frontColor = CRGB(255, 0, 128);
          CRGB tailColor = CRGB(0, 128, 255);
          CRGB mixed = blend(tailColor, frontColor, (uint8_t)(intensity));
          mixed.nscale8(intensity);
          leds[ledIdx] += mixed;
        }
      }
    }
  }

  uint8_t colorProgress = (elapsed / 25) % 255;
  CRGB cornerColor = CHSV(colorProgress, 240, 180);
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = cornerColor;
  }
}

/* --- Animation 2: Spiral (rainbow spiral vortex) --- */
void drawSpiralAnim(uint32_t elapsed) {
  float centerX = 5.0;
  float centerY = 4.5;
  float rotationAngle = (elapsed / 6400.0) * 4 * 3.14159265f;

  for (uint8_t row = 0; row < GRID_ROWS; row++) {
    for (uint8_t col = 0; col < GRID_COLS; col++) {
      uint8_t ledIdx = getLedForGridPos(row, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
        float dx = col - centerX;
        float dy = row - centerY;
        float r = sqrt(dx * dx + dy * dy);
        float theta = atan2(dy, dx);

        float arm1 = sin(r * 1.2 - theta - rotationAngle);
        float arm2 = sin(r * 1.2 - theta - rotationAngle + 3.14159265f);
        float value = max(arm1, arm2);

        if (value > 0.7) {
          float intensity = ((value - 0.7) / 0.3) * 255;
          intensity *= (1.0 - (r / 9.0));
          if (intensity < 0) intensity = 0;

          uint8_t hue = (uint8_t)(r * 15 + (theta + rotationAngle) * 40);
          CRGB colVal = CHSV(hue, 240, (uint8_t)intensity);
          leds[ledIdx] += colVal;
        }
      }
    }
  }

  for (int i = 110; i < NUM_LEDS; i++) {
    uint8_t cornerHue = (uint8_t)(elapsed * 0.1 + (i - 110) * 64);
    leds[i] = CHSV(cornerHue, 240, 200);
  }
}

/* --- Animation 3: Pulse (red/orange heartbeat) --- */
void drawPulseAnim(uint32_t elapsed) {
  const uint32_t BEAT_PERIOD = 1600;
  uint32_t cycleTime = elapsed % BEAT_PERIOD;
  
  float t = (cycleTime / (float)BEAT_PERIOD) * 2 * 3.14159265f;
  float pulseVal = 0;
  if (t < 3.14159265f) {
    pulseVal = sin(t * 2);
  } else if (t < 1.8 * 3.14159265f) {
    pulseVal = sin((t - 3.14159265f) * 1.25) * 0.6;
  }
  if (pulseVal < 0) pulseVal = 0;

  float centerX = 5.0;
  float centerY = 4.5;
  float maxRadius = 7.0;
  float currentRadius = pulseVal * maxRadius;

  for (uint8_t row = 0; row < GRID_ROWS; row++) {
    for (uint8_t col = 0; col < GRID_COLS; col++) {
      uint8_t ledIdx = getLedForGridPos(row, col);
      if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
        float dx = col - centerX;
        float dy = row - centerY;
        float dist = sqrt(dx * dx + dy * dy);

        if (dist <= currentRadius) {
          float factor = (currentRadius - dist) / currentRadius;
          float intensity = factor * pulseVal * 255;
          
          CRGB heartColor = CRGB(255, 30, 0);
          CRGB outerColor = CRGB(255, 180, 0);
          CRGB mixed = blend(heartColor, outerColor, (uint8_t)(dist * 35));
          mixed.nscale8(intensity);
          leds[ledIdx] += mixed;
        }
      }
    }
  }

  uint8_t cornerBri = (uint8_t)(pulseVal * 220);
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = CRGB(255, 30, 0);
    leds[i].nscale8(cornerBri);
  }
}

/* --- Animation 4: Firework (ascending rocket and expanding explosion) --- */
void drawFireworkAnim(uint32_t elapsed) {
  float centerX = 5.0;
  float centerY = 4.0;
  
  if (elapsed < 1200) {
    float progress = elapsed / 1200.0;
    float rocketY = GRID_ROWS - 1 - (progress * (GRID_ROWS - 1 - centerY));
    float rocketX = centerX;
    
    uint8_t rRow = (uint8_t)round(rocketY);
    uint8_t rCol = (uint8_t)round(rocketX);
    uint8_t ledIdx = getLedForGridPos(rRow, rCol);
    if (ledIdx < NUM_LEDS && !isWifiLed(ledIdx)) {
      leds[ledIdx] = CRGB(255, 255, 200);
    }
    
    if (rRow < GRID_ROWS - 1) {
      uint8_t tailIdx = getLedForGridPos(rRow + 1, rCol);
      if (tailIdx < NUM_LEDS && !isWifiLed(tailIdx)) {
        leds[tailIdx] = CRGB(255, 100, 0);
      }
    }
  } else {
    float explTime = (elapsed - 1200) / 1000.0;
    float radius = explTime * 6.5;
    float fade = 1.0 - (explTime / 5.2);
    if (fade < 0) fade = 0;

    const int NUM_SPARKS = 12;
    for (int s = 0; s < NUM_SPARKS; s++) {
      float angle = (s * 2 * 3.14159265f) / NUM_SPARKS;
      float gravity = explTime * explTime * 0.8;
      
      float sparkX = centerX + cos(angle) * radius;
      float sparkY = centerY + sin(angle) * radius + gravity;
      
      for (int r = (int)floor(sparkY - 1); r <= (int)ceil(sparkY + 1); r++) {
        for (int c = (int)floor(sparkX - 1); c <= (int)ceil(sparkX + 1); c++) {
          if (r >= 0 && r < GRID_ROWS && c >= 0 && c < GRID_COLS) {
            uint8_t idx = getLedForGridPos(r, c);
            if (idx < NUM_LEDS && !isWifiLed(idx)) {
              float dx = c - sparkX;
              float dy = r - sparkY;
              float dist = sqrt(dx * dx + dy * dy);
              if (dist < 1.2) {
                float intensity = (1.2 - dist) * 255 * fade;
                if (intensity > 0) {
                  uint8_t hue = s * (256 / NUM_SPARKS) + (uint8_t)(elapsed * 0.05);
                  CRGB sparkColor = CHSV(hue, 240, 255);
                  sparkColor.nscale8((uint8_t)intensity);
                  leds[idx] += sparkColor;
                }
              }
            }
          }
        }
      }
    }
    
    if (random8() < 120 && fade > 0.2) {
      uint8_t randomRow = (uint8_t)constrain(centerY + random(-2, 3) + explTime * explTime * 0.5, 0, GRID_ROWS - 1);
      uint8_t randomCol = (uint8_t)constrain(centerX + random(-3, 4), 0, GRID_COLS - 1);
      uint8_t idx = getLedForGridPos(randomRow, randomCol);
      if (idx < NUM_LEDS && !isWifiLed(idx)) {
        leds[idx] = CRGB(255, 255, 255);
      }
    }
  }

  uint8_t starBri = (elapsed / 100) % 2 == 0 ? 200 : 50;
  for (int i = 110; i < NUM_LEDS; i++) {
    leds[i] = CRGB(255, 220, 100);
    leds[i].nscale8(starBri);
  }
}

/* --- Benachrichtigungs-Animation: Wählt basierend auf Typ aus --- */
void drawNotificationAnimation() {
  uint32_t elapsed = millis() - notificationStartTime;
  const uint32_t DURATION = 6400;

  if (elapsed >= DURATION) {
    notificationActive = false;
    notificationCycleCount = 0;
    matrixInitialized = false;
    lastMinute = -1;
    return;
  }

  // Sehr schnelles Ausfaden der LEDs
  for (int i = 0; i < 110; i++) {
    if (!isWifiLed(i)) leds[i].fadeToBlackBy(75);
  }

  switch (notificationType) {
    case 0: drawRippleAnim(elapsed); break;
    case 1: drawWaveAnim(elapsed); break;
    case 2: drawSpiralAnim(elapsed); break;
    case 3: drawPulseAnim(elapsed); break;
    case 4: drawFireworkAnim(elapsed); break;
    default: drawRippleAnim(elapsed); break;
  }

  applyWifiStatusVisuals();
  FastLED.show();
}

/* --- Stündliche Gong-Animation: Wählt eine zufällige Animation --- */
void playHourlyChime() {
  notificationStartTime = millis();
  notificationType = random(0, 5); // Wähle zufällig eine der 5 Animationen
  notificationActive = true;
  matrixInitialized = false;
}

/* --- Effect Dispatcher --- */
void runEffect(uint8_t mode, int hour, int minute) {
  switch (mode) {
    case 1: effectMatrix(hour, minute); break;
    case 2: effectRainbow(hour, minute); break;
    case 3: effectFire(hour, minute); break;
    case 4: effectBreathing(hour, minute); break;
    case 5: effectSparkle(hour, minute); break;
    case 6: effectColorWave(hour, minute); break;
    case 8: effectAurora(hour, minute); break;
    case 9: effectFireflies(hour, minute); break;
    default: break;
  }
}

/* --- Mode 7: Random (switches every 5 min) --- */
uint8_t randomCurrentEffect = 1;
unsigned long lastRandomSwitch = 0;

void handleRandomMode(int hour, int minute) {
  unsigned long now = millis();
  if (now - lastRandomSwitch > 300000UL || lastRandomSwitch == 0) {
    lastRandomSwitch = now;
    
    // Gültige Effekte für den Zufallsmodus (ausgenommen Standard und Zufall selbst)
    const uint8_t validEffects[] = {1, 2, 3, 4, 5, 6, 8, 9};
    uint8_t newMode = validEffects[random(0, 8)];
    while (newMode == randomCurrentEffect) newMode = validEffects[random(0, 8)];
    
    randomCurrentEffect = newMode;
    matrixInitialized = false;
    memset(fireHeat, 0, sizeof(fireHeat));
  }
  runEffect(randomCurrentEffect, hour, minute);
}

/* ========== Wifi / Captive portal helpers ========== */

String makePageHtml() {
  // Build HTML page with color, day/night brightness, night start/end, dialect, date/time
  char colorHex[8];
  sprintf(colorHex, "#%02X%02X%02X", WORD_COLOR.r, WORD_COLOR.g, WORD_COLOR.b);

  // Aktuelle Systemzeit holen
  struct tm timeinfo;
  bool hasTime = getLocalTime(&timeinfo);
  int curY = hasTime ? (timeinfo.tm_year + 1900) : 2026;
  int curM = hasTime ? (timeinfo.tm_mon + 1) : 1;
  int curD = hasTime ? timeinfo.tm_mday : 1;
  int curH = hasTime ? timeinfo.tm_hour : 0;
  int curMin = hasTime ? timeinfo.tm_min : 0;

  // Zeitstempel formatieren
  char rtcBuf[64];
  if (hasTime && timeinfo.tm_year > 120) {
    sprintf(rtcBuf, "%02d.%02d.%04d %02d:%02d Uhr (NTP)",
            curD, curM, curY, curH, curMin);
  } else {
    sprintf(rtcBuf, "Warte auf NTP Sync...");
  }


  String html = R"rawliteral(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Wortuhr Setup</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Outfit:wght@300;400;500;600;700&display=swap" rel="stylesheet">

<style>
:root {
  --primary-color: #4da3ff;
  --glow-color: rgba(77, 163, 255, 0.25);
  --bg-color: #090a0f;
  --card-bg: rgba(22, 26, 37, 0.65);
  --card-border: rgba(255, 255, 255, 0.07);
  --text-color: #ffffff;
  --text-secondary: #94a3b8;
}

* {
  box-sizing: border-box;
  margin: 0;
  padding: 0;
}
html, body {
  width: 100%;
  max-width: 100%;
  overflow-x: hidden;
  margin: 0;
  padding: 0;
}

body {
  background-color: var(--bg-color);
  color: var(--text-color);
  font-family: 'Outfit', -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  min-height: 100vh;
  display: flex;
  justify-content: center;
  align-items: flex-start;
  padding: 24px 16px;
  position: relative;
}

/* Ambient dynamic background glows */
body::before {
  content: "";
  position: absolute;
  top: -150px;
  left: 50%;
  transform: translateX(-50%);
  width: 600px;
  height: 600px;
  background: radial-gradient(circle, var(--glow-color) 0%, rgba(9, 10, 15, 0) 70%);
  pointer-events: none;
  z-index: 0;
  transition: background 0.5s ease;
}

.container {
  width: 100%;
  max-width: 460px;
  position: relative;
  z-index: 1;
}

header {
  text-align: center;
  margin-bottom: 28px;
}

.logo-container {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 64px;
  height: 64px;
  background: rgba(255, 255, 255, 0.03);
  border: 1px solid rgba(255, 255, 255, 0.08);
  border-radius: 20px;
  margin-bottom: 12px;
  box-shadow: 0 8px 32px rgba(0, 0, 0, 0.2);
  backdrop-filter: blur(8px);
  -webkit-backdrop-filter: blur(8px);
}

.logo-container svg {
  width: 32px;
  height: 32px;
  fill: none;
  stroke: var(--primary-color);
  stroke-width: 2;
  stroke-linecap: round;
  stroke-linejoin: round;
  filter: drop-shadow(0 0 8px var(--glow-color));
  transition: all 0.3s ease;
}

h1 {
  font-size: 28px;
  font-weight: 700;
  letter-spacing: -0.5px;
  background: linear-gradient(135deg, #ffffff 30%, #a5b4fc 100%);
  -webkit-background-clip: text;
  -webkit-text-fill-color: transparent;
  margin-bottom: 6px;
}

.subtitle {
  font-size: 14px;
  color: var(--text-secondary);
  font-weight: 400;
}

.card {
  background: var(--card-bg);
  border: 1px solid var(--card-border);
  backdrop-filter: blur(16px);
  -webkit-backdrop-filter: blur(16px);
  border-radius: 24px;
  padding: 20px;
  margin-bottom: 20px;
  box-shadow: 0 12px 40px 0 rgba(0, 0, 0, 0.3);
  transition: transform 0.3s ease, border-color 0.3s ease;
}

.card:hover {
  border-color: rgba(255, 255, 255, 0.12);
}

.card-title {
  font-size: 15px;
  font-weight: 600;
  color: #fff;
  display: flex;
  align-items: center;
  gap: 10px;
  margin-bottom: 16px;
  letter-spacing: -0.1px;
}

.card-title svg {
  width: 18px;
  height: 18px;
  stroke: var(--primary-color);
  stroke-width: 2.2;
  fill: none;
}

label {
  display: flex;
  justify-content: space-between;
  align-items: center;
  font-size: 14px;
  color: var(--text-secondary);
  font-weight: 500;
  margin-bottom: 12px;
}

.badge {
  background: rgba(255, 255, 255, 0.05);
  border: 1px solid rgba(255, 255, 255, 0.08);
  padding: 4px 10px;
  border-radius: 8px;
  font-size: 13px;
  color: #fff;
  font-weight: 600;
  font-variant-numeric: tabular-nums;
}

/* Custom Color Picker Styling */
.custom-picker-container {
  position: relative;
  width: 100%;
}

.color-trigger-btn {
  width: 100%;
  height: 54px;
  background: rgba(255, 255, 255, 0.04);
  border: 1px solid rgba(255, 255, 255, 0.08);
  border-radius: 14px;
  padding: 0 16px;
  display: flex;
  align-items: center;
  gap: 12px;
  cursor: pointer;
  transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
  color: #fff;
  text-align: left;
}

.color-trigger-btn:hover {
  background: rgba(255, 255, 255, 0.07);
  border-color: rgba(255, 255, 255, 0.15);
}

.color-preview-circle {
  width: 28px;
  height: 28px;
  border-radius: 50%;
  border: 2px solid rgba(255, 255, 255, 0.2);
  box-shadow: 0 2px 8px rgba(0, 0, 0, 0.3);
  transition: background-color 0.2s ease, box-shadow 0.2s ease;
}

.color-hex-text {
  font-size: 15px;
  font-weight: 600;
  font-family: monospace;
  letter-spacing: 0.5px;
  flex: 1;
}

.chevron-icon {
  width: 16px !important;
  height: 16px !important;
  stroke: var(--text-secondary);
  transition: transform 0.3s ease;
}

.custom-picker-container.open #picker-chevron {
  transform: rotate(180deg);
}

/* Picker Panel */
.picker-panel {
  max-height: 0;
  overflow: hidden;
  opacity: 0;
  transition: max-height 0.4s cubic-bezier(0.4, 0, 0.2, 1), opacity 0.3s ease, margin-top 0.3s ease;
  margin-top: 0;
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.custom-picker-container.open .picker-panel {
  max-height: 340px;
  opacity: 1;
  margin-top: 16px;
}

/* SV Plane */
.sv-plane {
  position: relative;
  width: 100%;
  height: 160px;
  border-radius: 12px;
  cursor: crosshair;
  background-color: #ff0000;
  background-image: 
    linear-gradient(to top, #000 0%, transparent 100%),
    linear-gradient(to right, #fff 0%, transparent 100%);
  box-shadow: inset 0 2px 8px rgba(0,0,0,0.4), 0 4px 12px rgba(0,0,0,0.15);
  touch-action: none; /* Crucial for mobile touch dragging without scrolling */
}

.sv-handle {
  width: 16px;
  height: 16px;
  border: 2.5px solid #ffffff;
  border-radius: 50%;
  box-shadow: 0 0 6px rgba(0,0,0,0.6), inset 0 0 4px rgba(0,0,0,0.6);
  position: absolute;
  transform: translate(-50%, -50%);
  pointer-events: none;
  left: 50%;
  top: 50%;
}

/* Hue Slider */
.hue-slider-wrapper {
  position: relative;
  width: 100%;
  padding: 4px 0;
}

.hue-slider {
  position: relative;
  width: 100%;
  height: 14px;
  border-radius: 7px;
  background: linear-gradient(to right, #f00 0%, #ff0 17%, #0f0 33%, #0ff 50%, #00f 67%, #f0f 83%, #f00 100%);
  box-shadow: inset 0 1px 4px rgba(0,0,0,0.4), 0 2px 4px rgba(0,0,0,0.1);
  cursor: pointer;
  touch-action: none;
}

.hue-handle {
  width: 18px;
  height: 18px;
  border: 2.5px solid #ffffff;
  border-radius: 50%;
  box-shadow: 0 0 4px rgba(0,0,0,0.5);
  position: absolute;
  top: 50%;
  transform: translate(-50%, -50%);
  pointer-events: none;
  left: 0%;
  background: transparent;
}

/* Presets */
.picker-footer {
  display: flex;
  flex-direction: column;
  gap: 12px;
  border-top: 1px solid rgba(255, 255, 255, 0.06);
  padding-top: 12px;
}

.preset-colors {
  display: flex;
  justify-content: space-between;
  gap: 8px;
}

.preset-dot {
  width: 24px;
  height: 24px;
  border-radius: 50%;
  cursor: pointer;
  border: 1.5px solid rgba(255, 255, 255, 0.15);
  box-shadow: 0 2px 4px rgba(0,0,0,0.2);
  transition: transform 0.2s cubic-bezier(0.175, 0.885, 0.32, 1.275), border-color 0.2s ease;
}

.preset-dot:hover {
  transform: scale(1.2);
  border-color: rgba(255, 255, 255, 0.6);
}

.preset-dot:active {
  transform: scale(0.9);
}

/* Range Slider Styling */
.range-container {
  display: flex;
  flex-direction: column;
}

input[type=range] {
  -webkit-appearance: none;
  appearance: none;
  width: 100%;
  height: 6px;
  border-radius: 3px;
  background: rgba(255, 255, 255, 0.1);
  outline: none;
  margin: 8px 0;
  touch-action: pan-y; /* Verhindert das Verschieben der Website beim Sliden */
}

input[type=range]::-webkit-slider-thumb {
  -webkit-appearance: none;
  appearance: none;
  width: 20px;
  height: 20px;
  border-radius: 50%;
  background: var(--primary-color);
  box-shadow: 0 0 10px var(--glow-color), 0 2px 6px rgba(0,0,0,0.4);
  cursor: pointer;
  transition: transform 0.1s ease, background 0.3s ease;
}

input[type=range]::-webkit-slider-thumb:hover {
  transform: scale(1.15);
}

input[type=range]::-webkit-slider-thumb:active {
  transform: scale(0.95);
}

input[type=range]::-moz-range-thumb {
  width: 20px;
  height: 20px;
  border: none;
  border-radius: 50%;
  background: var(--primary-color);
  box-shadow: 0 0 10px var(--glow-color), 0 2px 6px rgba(0,0,0,0.4);
  cursor: pointer;
  transition: transform 0.1s ease, background 0.3s ease;
}

input[type=range]::-moz-range-thumb:hover {
  transform: scale(1.15);
}

/* Form layouts */
.row {
  display: flex;
  gap: 14px;
}

.col-6 {
  flex: 1;
}

.input-group {
  display: flex;
  flex-direction: column;
}

.input-label-small {
  font-size: 12px;
  color: var(--text-secondary);
  margin-bottom: 6px;
  font-weight: 500;
}

input[type=number], select {
  width: 100%;
  height: 48px;
  background: rgba(255, 255, 255, 0.04);
  border: 1px solid rgba(255, 255, 255, 0.08);
  border-radius: 14px;
  color: #fff;
  padding: 0 16px;
  font-size: 15px;
  font-family: inherit;
  font-weight: 500;
  outline: none;
  transition: border-color 0.3s ease, background-color 0.3s ease, box-shadow 0.3s ease;
}

input[type=number]:focus, select:focus {
  border-color: var(--primary-color);
  background: rgba(255, 255, 255, 0.06);
  box-shadow: 0 0 0 3px rgba(77, 163, 255, 0.15);
}

select {
  appearance: none;
  background-image: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' fill='none' viewBox='0 0 24 24' stroke='white' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpolyline points='6 9 12 15 18 9'/%3E%3C/svg%3E");
  background-repeat: no-repeat;
  background-position: right 16px center;
  background-size: 16px;
  padding-right: 44px;
  cursor: pointer;
}

.hint {
  font-size: 12px;
  color: var(--text-secondary);
  margin-top: 8px;
  display: flex;
  align-items: center;
  gap: 6px;
}

.hint svg {
  width: 14px;
  height: 14px;
  stroke: var(--text-secondary);
  fill: none;
  stroke-width: 2;
}

/* RTC Display */
.rtc-container {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 12px;
  background: rgba(0, 0, 0, 0.2);
  border: 1px solid rgba(255, 255, 255, 0.03);
  padding: 16px;
  border-radius: 16px;
  margin-bottom: 16px;
  font-weight: 600;
  font-size: 16px;
  letter-spacing: 0.2px;
  color: #e2e8f0;
  font-variant-numeric: tabular-nums;
  box-shadow: inset 0 2px 8px rgba(0,0,0,0.3);
}

.rtc-container svg {
  width: 20px;
  height: 20px;
  stroke: var(--primary-color);
  stroke-width: 2.2;
  fill: none;
  filter: drop-shadow(0 0 4px var(--glow-color));
}

/* Buttons */
button {
  width: 100%;
  height: 52px;
  border-radius: 16px;
  font-size: 15px;
  font-weight: 600;
  font-family: inherit;
  border: none;
  cursor: pointer;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 10px;
  transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
}

.btn-primary {
  background: linear-gradient(135deg, var(--primary-color) 0%, #2563eb 100%);
  color: white;
  box-shadow: 0 4px 20px var(--glow-color);
}

.btn-primary:hover {
  transform: translateY(-2px);
  box-shadow: 0 6px 24px var(--glow-color);
  filter: brightness(1.05);
}

.btn-primary:active {
  transform: translateY(0);
}

.btn-secondary {
  background: rgba(255, 255, 255, 0.05);
  color: #fff;
  border: 1px solid rgba(255, 255, 255, 0.08);
}

.btn-secondary:hover {
  background: rgba(255, 255, 255, 0.08);
  border-color: rgba(255, 255, 255, 0.15);
  transform: translateY(-1px);
}

.btn-secondary:active {
  transform: translateY(0);
}

button svg {
  width: 18px;
  height: 18px;
  fill: none;
  stroke: currentColor;
  stroke-width: 2.2;
  transition: transform 0.2s ease;
}

button:hover svg {
  transform: scale(1.05);
}

.submit-container {
  margin-top: 24px;
}

/* Spinner for actions */
.spinner {
  display: none;
  width: 20px;
  height: 20px;
  border: 2.5px solid rgba(255, 255, 255, 0.3);
  border-radius: 50%;
  border-top-color: white;
  animation: spin 0.8s linear infinite;
}

@keyframes spin {
  to { transform: rotate(360deg); }
}

button.loading .spinner {
  display: inline-block;
}

button.loading svg {
  display: none;
}

button.loading {
  pointer-events: none;
  opacity: 0.8;
}

/* Custom Toggle Switch */
.switch-container {
  position: relative;
  display: inline-block;
  width: 50px;
  height: 28px;
}
.switch-container input {
  opacity: 0;
  width: 0;
  height: 0;
}
.switch-slider {
  position: absolute;
  cursor: pointer;
  top: 0;
  left: 0;
  right: 0;
  bottom: 0;
  background-color: rgba(255, 255, 255, 0.08);
  border: 1px solid rgba(255, 255, 255, 0.1);
  border-radius: 34px;
  transition: 0.4s;
}
.switch-slider:before {
  position: absolute;
  content: "";
  height: 20px;
  width: 20px;
  left: 3px;
  bottom: 3px;
  background-color: #fff;
  border-radius: 50%;
  transition: 0.4s;
  box-shadow: 0 2px 4px rgba(0,0,0,0.3);
}
input:checked + .switch-slider {
  background-color: var(--primary-color);
  box-shadow: 0 0 12px var(--glow-color);
  border-color: transparent;
}
input:checked + .switch-slider:before {
  transform: translateX(22px);
}

/* Responsive grid tweaks */
@media (max-width: 380px) {
  .row {
    flex-direction: column;
    gap: 10px;
  }
}
</style>
</head>
<body>

<div class="container">
  
  <header>
    <div class="logo-container">
      <svg viewBox="0 0 24 24">
        <circle cx="12" cy="12" r="10"></circle>
        <polyline points="12 6 12 12 16 14"></polyline>
      </svg>
    </div>
    <h1>Wortuhr Setup</h1>
    <div class="subtitle">WLAN Konfigurations-Interface</div>
  </header>

  <!-- Schlafmodus (Bedtime) -->
  <div class="card">
    <div class="card-title" style="color: #a5b4fc;">
      <svg viewBox="0 0 24 24" style="stroke: #a5b4fc; fill: none; stroke-width: 2.2;">
        <path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"></path>
      </svg>
      Schlafmodus (Bedtime)
    </div>
    <div style="display: flex; align-items: center; justify-content: space-between;">
      <span style="font-size: 14px; color: var(--text-secondary); font-weight: 500;">Uhr vollständig ausschalten</span>
      <label class="switch-container">
        <input type="checkbox" id="bt-checkbox" onchange="toggleBedtime(this.checked)" %BT_CHECKED%>
        <span class="switch-slider"></span>
      </label>
    </div>
  </div>

  <!-- Farbauswahl -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <path d="M12 22C17.5228 22 22 17.5228 22 12C22 6.47715 17.5228 2 12 2C6.47715 2 2 6.47715 2 12C2 14.7255 3.09032 17.1962 4.85857 19C5.34794 19.4894 5.92215 18.2392 6.13098 17.9C6.6346 17.082 7.51478 16.5 8.5 16.5H9.5C10.6046 16.5 11.5 15.6046 11.5 14.5V13.5C11.5 12.3954 12.3954 11.5 13.5 11.5H15.5C16.6046 11.5 17.5 10.6046 17.5 9.5V8.5C17.5 6.01472 19.5147 4 22 4" stroke-linecap="round" stroke-linejoin="round"/>
        <circle cx="7.5" cy="10.5" r="1" fill="currentColor"/>
        <circle cx="11.5" cy="7.5" r="1" fill="currentColor"/>
        <circle cx="16.5" cy="9.5" r="1" fill="currentColor"/>
      </svg>
      Beleuchtungsfarbe
    </div>
    <!-- Custom Color Picker Trigger Button -->
    <div class="custom-picker-container">
      <button type="button" class="color-trigger-btn" id="color-trigger" onclick="togglePicker()">
        <span class="color-preview-circle" id="color-preview-circle"></span>
        <span class="color-hex-text" id="color-hex-text">%COL%</span>
        <svg class="chevron-icon" id="picker-chevron" viewBox="0 0 24 24">
          <polyline points="6 9 12 15 18 9"></polyline>
        </svg>
      </button>
      
      <!-- Hidden Input for Form Submission -->
      <input type="hidden" id="col" name="c" value="%COL%">
      
      <!-- Collapsible Picker Panel -->
      <div class="picker-panel" id="picker-panel">
        <!-- Saturation/Value 2D Plane -->
        <div class="sv-plane" id="sv-plane">
          <div class="sv-handle" id="sv-handle"></div>
        </div>
        
        <!-- Hue Slider -->
        <div class="hue-slider-wrapper">
          <div class="hue-slider" id="hue-slider">
            <div class="hue-handle" id="hue-handle"></div>
          </div>
        </div>
        
        <!-- Color Info & Presets -->
        <div class="picker-footer">
          <div class="preset-colors">
            <div class="preset-dot" style="background: #ff0000;" onclick="setPresetColor('#ff0000')"></div>
            <div class="preset-dot" style="background: #00ff00;" onclick="setPresetColor('#00ff00')"></div>
            <div class="preset-dot" style="background: #0000ff;" onclick="setPresetColor('#0000ff')"></div>
            <div class="preset-dot" style="background: #ffff00;" onclick="setPresetColor('#ffff00')"></div>
            <div class="preset-dot" style="background: #ff00ff;" onclick="setPresetColor('#ff00ff')"></div>
            <div class="preset-dot" style="background: #00ffff;" onclick="setPresetColor('#00ffff')"></div>
            <div class="preset-dot" style="background: #ffffff;" onclick="setPresetColor('#ffffff')"></div>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- Effekt-Modus -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <polygon points="12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2"></polygon>
      </svg>
      Effekt-Modus
    </div>
    <div class="input-group">
      <span class="input-label-small">Visueller Effekt</span>
      <select id="em">
        <option value="0">Standard</option>
        <option value="1">Matrix Rain</option>
        <option value="2">Regenbogen-Zyklus</option>
        <option value="3">Feuer</option>
        <option value="4">Atmen / Pulsieren</option>
        <option value="5">Sternenhimmel</option>
        <option value="6">Farbwelle / Aurora</option>
        <option value="7">Zufall (5 Min)</option>
        <option value="8">Nordlicht (Aurora Borealis)</option>
        <option value="9">Glühwürmchen (Fireflies)</option>
      </select>
    </div>
    <div class="hint">
      <svg viewBox="0 0 24 24">
        <circle cx="12" cy="12" r="10"></circle>
        <line x1="12" y1="16" x2="12" y2="12"></line>
        <line x1="12" y1="8" x2="12.01" y2="8"></line>
      </svg>
      Matrix, Feuer und Farbwelle nutzen eigene Farben.
    </div>
  </div>

  <!-- Helligkeit -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <circle cx="12" cy="12" r="5"></circle>
        <line x1="12" y1="1" x2="12" y2="3"></line>
        <line x1="12" y1="21" x2="12" y2="23"></line>
        <line x1="4.22" y1="4.22" x2="5.64" y2="5.64"></line>
        <line x1="18.36" y1="18.36" x2="19.78" y2="19.78"></line>
        <line x1="1" y1="12" x2="3" y2="12"></line>
        <line x1="21" y1="12" x2="23" y2="12"></line>
        <line x1="4.22" y1="19.78" x2="5.64" y2="18.36"></line>
        <line x1="18.36" y1="5.64" x2="19.78" y2="4.22"></line>
      </svg>
      Helligkeit
    </div>
    
    <div class="range-container" style="margin-bottom: 20px;">
      <label>
        Tag-Modus
        <span class="badge"><span id="dayv">%DAY%</span>%</span>
      </label>
      <input id="day" type="range" min="0" max="100" value="%DAY%">
    </div>

    <div class="range-container">
      <label>
        Nacht-Modus
        <span class="badge"><span id="nightv">%NIGHT%</span>%</span>
      </label>
      <input id="night" type="range" min="0" max="100" value="%NIGHT%">
    </div>
  </div>

  <!-- Nachtmodus Uhrzeiten -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"></path>
      </svg>
      Nachtmodus-Zeitraum
    </div>
    
    <div class="row">
      <div class="col-6 input-group">
        <span class="input-label-small">Aktiv von (Uhr)</span>
        <input id="ns" type="number" min="0" max="23" value="%NS%">
      </div>
      <div class="col-6 input-group">
        <span class="input-label-small">Aktiv bis (Uhr)</span>
        <input id="ne" type="number" min="0" max="23" value="%NE%">
      </div>
    </div>
    
    <div class="hint">
      <svg viewBox="0 0 24 24">
        <circle cx="12" cy="12" r="10"></circle>
        <line x1="12" y1="16" x2="12" y2="12"></line>
        <line x1="12" y1="8" x2="12.01" y2="8"></line>
      </svg>
      In dieser Zeit wird die Helligkeit automatisch abgesenkt.
    </div>
  </div>

  <!-- Systemstatus -->
  <div class="card">
    <div class="card-title" style="color: #10b981;">
      <svg viewBox="0 0 24 24" style="stroke: #10b981;">
        <path d="M22 11.08V12a10 10 0 1 1-5.93-9.14"></path>
        <polyline points="22 4 12 14.01 9 11.01"></polyline>
      </svg>
      Systemstatus
    </div>
    <div class="rtc-container" style="background: rgba(16, 185, 129, 0.08); border-color: rgba(16, 185, 129, 0.2); font-weight: 500; margin-bottom: 12px; font-size: 15px;">
      <span style="color: var(--text-secondary); margin-right: auto;">Netzwerk:</span>
      <span style="font-weight: 600; color: #fff;">%CONNECTED_SSID%</span>
    </div>
    <div class="rtc-container" style="background: rgba(16, 185, 129, 0.08); border-color: rgba(16, 185, 129, 0.2); font-weight: 500; margin-bottom: 12px; font-size: 15px;">
      <span style="color: var(--text-secondary); margin-right: auto;">IP-Adresse:</span>
      <span style="font-weight: 600; color: #fff; font-family: monospace;">%IP_ADDRESS%</span>
    </div>
    <div class="rtc-container" style="background: rgba(16, 185, 129, 0.08); border-color: rgba(16, 185, 129, 0.2); font-weight: 500; margin-bottom: 0; font-size: 15px;">
      <span style="color: var(--text-secondary); margin-right: auto;">Synchronisierung:</span>
      <span style="font-weight: 600; color: #10b981;">NTP Aktiv</span>
    </div>
  </div>

  <!-- Region & Dialekt -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"></path>
      </svg>
      Region & Dialekt
    </div>
    <div class="input-group" style="margin-bottom: 16px;">
      <span class="input-label-small">Sprachregion / Dialekt</span>
      <select id="dial">
        <option value="0">Westdeutsch (Viertel nach zehn)</option>
        <option value="1">Ostdeutsch / Dreiviertel (Dreiviertel elf)</option>
        <option value="2">English (Quarter past ten)</option>
      </select>
    </div>
    <div class="input-group">
      <span class="input-label-small">Zeitzone</span>
      <select id="tz">
        %TZ_OPTIONS%
      </select>
    </div>
  </div>

  <!-- Systemzeit -->
  <div class="card">
    <div class="card-title">
      <svg viewBox="0 0 24 24">
        <rect x="3" y="4" width="18" height="18" rx="2" ry="2"></rect>
        <line x1="16" y1="2" x2="16" y2="6"></line>
        <line x1="8" y1="2" x2="8" y2="6"></line>
        <line x1="3" y1="10" x2="21" y2="10"></line>
      </svg>
      Aktuelle Uhrzeit
    </div>
    <div class="rtc-container" style="margin-bottom: 0;">
      <svg viewBox="0 0 24 24">
        <circle cx="12" cy="12" r="10"></circle>
        <polyline points="12 6 12 12 15 15"></polyline>
      </svg>
      <span id="rtc-time">%RTC%</span>
    </div>
  </div>

  <!-- Speichern und Neustart -->
  <div class="submit-container">
    <button class="btn-primary" id="save-btn" onclick="save()">
      <svg viewBox="0 0 24 24">
        <path d="M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z"></path>
        <polyline points="17 21 17 13 7 13 7 21"></polyline>
        <polyline points="7 3 7 8 15 8"></polyline>
      </svg>
      Einstellungen speichern
      <span class="spinner"></span>
    </button>
  </div>

</div>

<script>
// Live-Update dynamic glows and primary theme colors based on picked color
const colInput = document.getElementById('col');

function updateColorGlow(hexColor) {
  document.documentElement.style.setProperty('--primary-color', hexColor);
  // Convert hex to rgba
  let r = parseInt(hexColor.slice(1, 3), 16);
  let g = parseInt(hexColor.slice(3, 5), 16);
  let b = parseInt(hexColor.slice(5, 7), 16);
  
  // Calculate relative luminance to make sure colors aren't too dark or invisible
  let luminance = (0.299 * r + 0.587 * g + 0.114 * b) / 255;
  
  if (luminance < 0.2) {
    document.documentElement.style.setProperty('--primary-color', '#4da3ff');
    document.documentElement.style.setProperty('--glow-color', 'rgba(77, 163, 255, 0.35)');
  } else {
    document.documentElement.style.setProperty('--glow-color', `rgba(${r}, ${g}, ${b}, 0.35)`);
  }
}

// Custom Color Picker Logic
let currentH = 0; // 0-1
let currentS = 1; // 0-1
let currentV = 1; // 0-1

const svPlane = document.getElementById('sv-plane');
const svHandle = document.getElementById('sv-handle');
const hueSlider = document.getElementById('hue-slider');
const hueHandle = document.getElementById('hue-handle');

// Hex to RGB conversion
function hexToRgb(hex) {
  let shorthandRegex = /^#?([a-f\d])([a-f\d])([a-f\d])$/i;
  hex = hex.replace(shorthandRegex, (m, r, g, b) => r + r + g + g + b + b);
  let result = /^#?([a-f\d]{2})([a-f\d]{2})([a-f\d]{2})$/i.exec(hex);
  return result ? {
    r: parseInt(result[1], 16),
    g: parseInt(result[2], 16),
    b: parseInt(result[3], 16)
  } : null;
}

// RGB to HEX conversion
function rgbToHex(r, g, b) {
  return '#' + [r, g, b].map(x => {
    const hex = x.toString(16);
    return hex.length === 1 ? '0' + hex : hex;
  }).join('');
}

// RGB to HSV conversion
function rgbToHsv(r, g, b) {
  r /= 255; g /= 255; b /= 255;
  let max = Math.max(r, g, b), min = Math.min(r, g, b);
  let h, s, v = max;
  let d = max - min;
  s = max === 0 ? 0 : d / max;
  if (max === min) {
    h = 0;
  } else {
    switch (max) {
      case r: h = (g - b) / d + (g < b ? 6 : 0); break;
      case g: h = (b - r) / d + 2; break;
      case b: h = (r - g) / d + 4; break;
    }
    h /= 6;
  }
  return { h, s, v };
}

// HSV to RGB conversion
function hsvToRgb(h, s, v) {
  let r, g, b;
  let i = Math.floor(h * 6);
  let f = h * 6 - i;
  let p = v * (1 - s);
  let q = v * (1 - f * s);
  let t = v * (1 - (1 - f) * s);
  switch (i % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    case 5: r = v; g = p; b = q; break;
  }
  return {
    r: Math.round(r * 255),
    g: Math.round(g * 255),
    b: Math.round(b * 255)
  };
}

// Toggle Picker Dropdown Open/Close
function togglePicker() {
  document.querySelector('.custom-picker-container').classList.toggle('open');
}

// Set Preset Colors
function setPresetColor(hex) {
  const rgb = hexToRgb(hex);
  if (rgb) {
    const hsv = rgbToHsv(rgb.r, rgb.g, rgb.b);
    currentH = hsv.h;
    currentS = hsv.s;
    currentV = hsv.v;
    updatePickerUI();
  }
}

// Update color picker UI and hidden input value
function updatePickerUI() {
  // SV plane background color is pure Hue
  const baseColor = hsvToRgb(currentH, 1, 1);
  svPlane.style.backgroundColor = `rgb(${baseColor.r}, ${baseColor.g}, ${baseColor.b})`;
  
  // Position the SV handle (S is X%, V is Y% from top (1 - V))
  svHandle.style.left = (currentS * 100) + '%';
  svHandle.style.top = ((1 - currentV) * 100) + '%';
  
  // Position the Hue handle
  hueHandle.style.left = (currentH * 100) + '%';
  
  // Get final RGB and HEX values
  const rgb = hsvToRgb(currentH, currentS, currentV);
  const hex = rgbToHex(rgb.r, rgb.g, rgb.b);
  
  // Update Trigger button UI
  document.getElementById('color-preview-circle').style.backgroundColor = hex;
  document.getElementById('color-hex-text').innerText = hex.toUpperCase();
  
  // Update hidden form input value
  colInput.value = hex;
  
  // Realtime glow and primary theme color update
  updateColorGlow(hex);
}

// Drag Handlers for SV Plane
function handleSvMove(e) {
  e.preventDefault();
  const rect = svPlane.getBoundingClientRect();
  const clientX = e.touches ? e.touches[0].clientX : e.clientX;
  const clientY = e.touches ? e.touches[0].clientY : e.clientY;
  
  let x = clientX - rect.left;
  let y = clientY - rect.top;
  
  // Clamp boundaries
  x = Math.max(0, Math.min(x, rect.width));
  y = Math.max(0, Math.min(y, rect.height));
  
  currentS = x / rect.width;
  currentV = 1 - (y / rect.height);
  
  updatePickerUI();
}

// Mouse and Touch Gesture Safety to prevent scrolling on Mobile during slider dragging
function initSvDrag(e) {
  e.preventDefault();
  handleSvMove(e);
  window.addEventListener('mousemove', handleSvMove);
  window.addEventListener('touchmove', handleSvMove, { passive: false });
  
  function stopDrag() {
    window.removeEventListener('mousemove', handleSvMove);
    window.removeEventListener('touchmove', handleSvMove);
    window.removeEventListener('mouseup', stopDrag);
    window.removeEventListener('touchend', stopDrag);
  }
  
  window.addEventListener('mouseup', stopDrag);
  window.addEventListener('touchend', stopDrag);
}

svPlane.addEventListener('mousedown', initSvDrag);
svPlane.addEventListener('touchstart', initSvDrag, { passive: false });

// Drag Handlers for Hue Slider
function handleHueMove(e) {
  e.preventDefault();
  const rect = hueSlider.getBoundingClientRect();
  const clientX = e.touches ? e.touches[0].clientX : e.clientX;
  
  let x = clientX - rect.left;
  x = Math.max(0, Math.min(x, rect.width));
  
  currentH = x / rect.width;
  
  updatePickerUI();
}

function initHueDrag(e) {
  e.preventDefault();
  handleHueMove(e);
  window.addEventListener('mousemove', handleHueMove);
  window.addEventListener('touchmove', handleHueMove, { passive: false });
  
  function stopDrag() {
    window.removeEventListener('mousemove', handleHueMove);
    window.removeEventListener('touchmove', handleHueMove);
    window.removeEventListener('mouseup', stopDrag);
    window.removeEventListener('touchend', stopDrag);
  }
  
  window.addEventListener('mouseup', stopDrag);
  window.addEventListener('touchend', stopDrag);
}

hueSlider.addEventListener('mousedown', initHueDrag);
hueSlider.addEventListener('touchstart', initHueDrag, { passive: false });

// Initialize Color Picker state from current hidden input value
function initColorPicker() {
  const initialHex = colInput.value || '#ffb9c8';
  const rgb = hexToRgb(initialHex);
  if (rgb) {
    const hsv = rgbToHsv(rgb.r, rgb.g, rgb.b);
    currentH = hsv.h;
    currentS = hsv.s;
    currentV = hsv.v;
    updatePickerUI();
  }
}

// Initial picker & glow setup
initColorPicker();

// Slider inputs
document.getElementById('day').oninput = function(){
  document.getElementById('dayv').innerText = this.value;
}
document.getElementById('night').oninput = function(){
  document.getElementById('nightv').innerText = this.value;
}

document.getElementById('dial').value = "%DIA%";
document.getElementById('em').value = "%EM%";

function toggleBedtime(enabled) {
  const val = enabled ? 1 : 0;
  fetch('/save?bt=' + val)
    .catch(err => {
      console.error("Fehler beim Umschalten des Schlafmodus", err);
    });
}

function save(){
  const btn = document.getElementById('save-btn');
  btn.classList.add('loading');
  
  var color = document.getElementById('col').value;
  var day = document.getElementById('day').value;
  var night = document.getElementById('night').value;
  var ns = document.getElementById('ns').value;
  var ne = document.getElementById('ne').value;
  var di = document.getElementById('dial').value;
  var tz = document.getElementById('tz').value;
  var em = document.getElementById('em').value;
  var bt = document.getElementById('bt-checkbox').checked ? 1 : 0;

  var url = '/save?c=' + encodeURIComponent(color)
    + '&day=' + day
    + '&night=' + night
    + '&ns=' + ns
    + '&ne=' + ne
    + '&di=' + di
    + '&tz=' + tz
    + '&em=' + em
    + '&bt=' + bt;

  function showSuccess() {
    btn.classList.remove('loading');
    const originalText = btn.innerHTML;
    btn.innerHTML = `
      <svg viewBox="0 0 24 24" style="stroke: #10b981; fill: none; stroke-width: 2.2;">
        <polyline points="20 6 9 17 4 12"></polyline>
      </svg>
      Einstellungen übernommen!
    `;
    const origBg = btn.style.background;
    const origShadow = btn.style.boxShadow;
    btn.style.background = 'linear-gradient(135deg, #10b981 0%, #059669 100%)';
    btn.style.boxShadow = '0 4px 20px rgba(16, 185, 129, 0.4)';
    setTimeout(() => {
      btn.innerHTML = originalText;
      btn.style.background = origBg;
      btn.style.boxShadow = origShadow;
    }, 2500);
  }

  fetch(url)
    .then(r => r.text())
    .then(t => {
      showSuccess();
    })
    .catch(err => {
      btn.classList.remove('loading');
      alert("Fehler beim Speichern");
    });
}
</script>

</body>
</html>)rawliteral";

  // Generate timezone dropdown options
  String tzHtml = "";
  for (int i = 0; i < 5; i++) {
    String sel = (i == timezoneIndex) ? " selected" : "";
    tzHtml += "<option value=\"" + String(i) + "\"" + sel + ">" + String(TZ_NAMES[i]) + "</option>";
  }

  html.replace("%TZ_OPTIONS%", tzHtml);
  html.replace("%CONNECTED_SSID%", storedSSID);
  html.replace("%IP_ADDRESS%", WiFi.localIP().toString());
  html.replace("%COL%", String(colorHex));
  html.replace("%DAY%", String(dayBrightPercent));
  html.replace("%NIGHT%", String(nightBrightPercent));
  html.replace("%NS%", String(nightStartHour));
  html.replace("%NE%", String(nightEndHour));
  html.replace("%DIA%", String(dialectMode));
  html.replace("%EM%", String(effectMode));
  html.replace("%RTC%", String(rtcBuf));
  html.replace("%BT_CHECKED%", bedtimeMode ? "checked" : "");

  return html;
}

void handleRoot() {
  server.send(200, "text/html", makePageHtml());
}

void handleSave() {
  if (server.hasArg("c")) {
    String c = server.arg("c");
    if (c.length() == 7 && c[0] == '#') {
      long v = strtol(c.substring(1).c_str(), NULL, 16);
      WORD_COLOR = CRGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
    }
  }
  if (server.hasArg("day")) {
    int d = server.arg("day").toInt();
    if (d < 0) d = 0;
    if (d > 100) d = 100;
    dayBrightPercent = d;
  }
  if (server.hasArg("night")) {
    int n = server.arg("night").toInt();
    if (n < 0) n = 0;
    if (n > 100) n = 100;
    nightBrightPercent = n;
  }
  if (server.hasArg("ns")) {
    int ns = server.arg("ns").toInt();
    if (ns < 0) ns = 0;
    if (ns > 23) ns = 0;
    nightStartHour = ns;
  }
  if (server.hasArg("ne")) {
    int ne = server.arg("ne").toInt();
    if (ne < 0) ne = 0;
    if (ne > 23) ne = 0;
    nightEndHour = ne;
  }
  if (server.hasArg("di")) {
    int di = server.arg("di").toInt();
    if (di < 0 || di > 2) di = 0;
    dialectMode = di;
  }
  if (server.hasArg("tz")) {
    int tz = server.arg("tz").toInt();
    if (tz >= 0 && tz < 5) {
      timezoneIndex = tz;
    }
  }
  if (server.hasArg("em")) {
    int em = server.arg("em").toInt();
    if (em < 0 || em > 9) em = 0;
    effectMode = em;
    matrixInitialized = false;
    memset(fireHeat, 0, sizeof(fireHeat));
    lastRandomSwitch = 0;
  }
  if (server.hasArg("bt")) {
    int bt = server.arg("bt").toInt();
    bedtimeMode = (bt == 1);
  }

  Serial.println("--- handleSave() ---");
  Serial.print("Eingegangene Parameter-Anzahl: ");
  Serial.println(server.args());
  for (int i = 0; i < server.args(); i++) {
    Serial.print("  Arg ");
    Serial.print(server.argName(i));
    Serial.print(": ");
    Serial.println(server.arg(i));
  }

  // Save to Preferences
  prefs.begin("wortuhr", false);
  prefs.putUChar(P_DB, dayBrightPercent);
  prefs.putUChar(P_NB, nightBrightPercent);
  prefs.putUChar(P_NS, nightStartHour);
  prefs.putUChar(P_NE, nightEndHour);
  prefs.putUChar(P_R, WORD_COLOR.r);
  prefs.putUChar(P_G, WORD_COLOR.g);
  prefs.putUChar(P_B, WORD_COLOR.b);
  prefs.putUChar(P_DI, dialectMode);
  prefs.putUChar(P_TZ, timezoneIndex);
  prefs.putUChar(P_EM, effectMode);
  prefs.putBool(P_BT, bedtimeMode);
  prefs.end();

  // Apply timezone instantly
  configTzTime(TZ_OPTIONS[timezoneIndex], "de.pool.ntp.org", "pool.ntp.org");

  struct tm timeinfo;
  int currentHour = 12;
  int currentMin = 0;
  if (getLocalTime(&timeinfo)) {
    currentHour = timeinfo.tm_hour;
    currentMin = timeinfo.tm_min;
  }

  // Apply visual changes instantly
  uint8_t effectivePercent = isNightHour(currentHour) ? nightBrightPercent : dayBrightPercent;
  uint8_t brightnessVal = map(effectivePercent, 0, 100, 0, 255);
  FastLED.setBrightness(brightnessVal);

  if (bedtimeMode) {
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    FastLED.show();
  } else {
    buildTimeTarget(currentHour, currentMin);

    // Update target colors
    for (int i = 0; i < NUM_LEDS; i++) {
      if (targetLeds[i] != CRGB::Black && !isWifiLed(i)) {
        targetLeds[i] = WORD_COLOR;
      }
    }
    // Set to leds immediately
    for (int i = 0; i < NUM_LEDS; i++) {
      if (!isWifiLed(i)) {
        leds[i] = targetLeds[i];
      }
    }
    applyWifiStatusVisuals();
    FastLED.show();
  }

  server.send(200, "text/plain", "OK");
}

void handleApiState() {
  bool changed = false;

  // 1. Bedtime / Power State
  if (server.hasArg("bedtime") || server.hasArg("bt")) {
    String btVal = server.hasArg("bedtime") ? server.arg("bedtime") : server.arg("bt");
    bedtimeMode = (btVal == "1" || btVal == "true" || btVal == "ON");
    changed = true;
  } else if (server.hasArg("state") || server.hasArg("power")) {
    String stVal = server.hasArg("state") ? server.arg("state") : server.arg("power");
    if (stVal == "OFF" || stVal == "off" || stVal == "0") {
      bedtimeMode = true;
      changed = true;
    } else if (stVal == "ON" || stVal == "on" || stVal == "1") {
      bedtimeMode = false;
      changed = true;
    }
  }

  // 2. Brightness (0-255)
  if (server.hasArg("brightness") || server.hasArg("bri")) {
    int bri = (server.hasArg("brightness") ? server.arg("brightness") : server.arg("bri")).toInt();
    if (bri >= 0 && bri <= 255) {
      uint8_t pct = map(bri, 0, 255, 0, 100);
      dayBrightPercent = pct;
      nightBrightPercent = pct;
      changed = true;
    }
  }

  // 3. Color (Hex #RRGGBB or individual RGB components)
  if (server.hasArg("c")) {
    String c = server.arg("c");
    if (c.length() == 7 && c[0] == '#') {
      long v = strtol(c.substring(1).c_str(), NULL, 16);
      WORD_COLOR = CRGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
      changed = true;
    }
  } else if (server.hasArg("r") && server.hasArg("g") && server.hasArg("b")) {
    int r = server.arg("r").toInt();
    int g = server.arg("g").toInt();
    int b = server.arg("b").toInt();
    WORD_COLOR = CRGB(constrain(r, 0, 255), constrain(g, 0, 255), constrain(b, 0, 255));
    changed = true;
  }

  // 4. Effect Mode (0-7)
  if (server.hasArg("em") || server.hasArg("effect")) {
    int em = (server.hasArg("em") ? server.arg("em") : server.arg("effect")).toInt();
    if (em >= 0 && em <= 9) {
      effectMode = em;
      matrixInitialized = false;
      memset(fireHeat, 0, sizeof(fireHeat));
      lastRandomSwitch = 0;
      changed = true;
    }
  }

  struct tm timeinfo;
  int currentHour = 12;
  int currentMin = 0;
  bool timeValid = getLocalTime(&timeinfo);
  if (timeValid) {
    currentHour = timeinfo.tm_hour;
    currentMin = timeinfo.tm_min;
  }

  if (changed) {
    // Save to Preferences
    prefs.begin("wortuhr", false);
    prefs.putUChar(P_DB, dayBrightPercent);
    prefs.putUChar(P_NB, nightBrightPercent);
    prefs.putUChar(P_R, WORD_COLOR.r);
    prefs.putUChar(P_G, WORD_COLOR.g);
    prefs.putUChar(P_B, WORD_COLOR.b);
    prefs.putUChar(P_EM, effectMode);
    prefs.putBool(P_BT, bedtimeMode);
    prefs.end();

    // Apply visual updates instantly
    uint8_t effectivePercent = isNightHour(currentHour) ? nightBrightPercent : dayBrightPercent;
    uint8_t brightnessVal = map(effectivePercent, 0, 100, 0, 255);
    FastLED.setBrightness(brightnessVal);

    if (bedtimeMode) {
      fill_solid(leds, NUM_LEDS, CRGB::Black);
      FastLED.show();
    } else {
      buildTimeTarget(currentHour, currentMin);
      // Update target colors
      for (int i = 0; i < NUM_LEDS; i++) {
        if (targetLeds[i] != CRGB::Black && !isWifiLed(i)) {
          targetLeds[i] = WORD_COLOR;
        }
      }
      // Set to leds immediately
      for (int i = 0; i < NUM_LEDS; i++) {
        if (!isWifiLed(i)) {
          leds[i] = targetLeds[i];
        }
      }
      applyWifiStatusVisuals();
      FastLED.show();
    }
  }

  // Construct JSON response manually
  char hexColor[8];
  sprintf(hexColor, "#%02X%02X%02X", WORD_COLOR.r, WORD_COLOR.g, WORD_COLOR.b);

  // Map dayBrightPercent (0-100) to HA-brightness (0-255)
  uint8_t HA_bri = map(dayBrightPercent, 0, 100, 0, 255);

  String json = "{";
  json += "\"state\":\"" + String(bedtimeMode ? "OFF" : "ON") + "\",";
  json += "\"bedtime\":" + String(bedtimeMode ? "true" : "false") + ",";
  json += "\"brightness\":" + String(HA_bri) + ",";
  json += "\"color\":\"" + String(hexColor) + "\",";
  json += "\"color_rgb\":{\"r\":" + String(WORD_COLOR.r) + ",\"g\":" + String(WORD_COLOR.g) + ",\"b\":" + String(WORD_COLOR.b) + "},";
  json += "\"effect\":" + String(effectMode) + ",";
  json += "\"effect_name\":\"";
  switch (effectMode) {
    case 0: json += "Standard"; break;
    case 1: json += "Matrix Rain"; break;
    case 2: json += "Rainbow"; break;
    case 3: json += "Fire"; break;
    case 4: json += "Breathing"; break;
    case 5: json += "Sparkle"; break;
    case 6: json += "Color Wave"; break;
    case 7: json += "Random"; break;
    case 8: json += "Aurora Borealis"; break;
    case 9: json += "Fireflies"; break;
  }
  json += "\"}";

  server.send(200, "application/json", json);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

/* ========== Preferences load ========== */
void loadSettings() {
  prefs.begin("wortuhr", true);
  dayBrightPercent = prefs.getUChar(P_DB, DEFAULT_DAY_BRI_PERCENT);
  nightBrightPercent = prefs.getUChar(P_NB, DEFAULT_NIGHT_BRI_PERCENT);
  nightStartHour = prefs.getUChar(P_NS, DEFAULT_NIGHT_START);
  nightEndHour = prefs.getUChar(P_NE, DEFAULT_NIGHT_END);
  uint8_t r = prefs.getUChar(P_R, DEFAULT_COLOR.r);
  uint8_t g = prefs.getUChar(P_G, DEFAULT_COLOR.g);
  uint8_t b = prefs.getUChar(P_B, DEFAULT_COLOR.b);
  WORD_COLOR = CRGB(r, g, b);
  dialectMode = prefs.getUChar(P_DI, DEFAULT_DIALECT);
  timezoneIndex = prefs.getUChar(P_TZ, 0);
  effectMode = prefs.getUChar(P_EM, 0);
  bedtimeMode = prefs.getBool(P_BT, false);
  prefs.end();

  Serial.println("--- loadSettings() ---");
}

/* ========== Update status LEDs (WiFi Status Visuals, layout-abhängig) ========== */
void applyWifiStatusVisuals() {
  const uint8_t* wifiLeds = getWifiLeds();
  if (wifiConnecting) {
    // WiFi wird verbunden -> gelb/orange pulsieren
    pulseValue += pulseDir;
    if (pulseValue >= 200 || pulseValue <= 6) pulseDir = -pulseDir;
    uint8_t pv = constrain(pulseValue, 0, 255);
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t idx = wifiLeds[i];
      if (idx < NUM_LEDS) leds[idx] = CRGB(pv, pv / 2, 0);
    }
  } else if (WiFi.status() != WL_CONNECTED) {
    // Keine Verbindung -> rot pulsieren
    pulseValue += pulseDir;
    if (pulseValue >= 200 || pulseValue <= 6) pulseDir = -pulseDir;
    uint8_t pv = constrain(pulseValue, 0, 255);
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t idx = wifiLeds[i];
      if (idx < NUM_LEDS) leds[idx] = CRGB(pv, 0, 0);
    }
  } else if (!ntpSynced) {
    // Verbunden, aber warte auf NTP -> grün pulsieren
    pulseValue += pulseDir;
    if (pulseValue >= 200 || pulseValue <= 6) pulseDir = -pulseDir;
    uint8_t pv = constrain(pulseValue, 0, 255);
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t idx = wifiLeds[i];
      if (idx < NUM_LEDS) leds[idx] = CRGB(0, pv, 0);
    }
  } else {
    // Synchronisiert und aktiv -> LEDs aus (nur wenn keine Animation/Effekt aktiv ist)
    if (!notificationActive && effectMode == 0 && !hourlyChimeActive) {
      for (uint8_t i = 0; i < 4; i++) {
        uint8_t idx = wifiLeds[i];
        if (idx < NUM_LEDS) leds[idx] = CRGB::Black;
      }
    }
  }
}

/* ========== Core time show wrapper ========== */

void showTimeAndFade(int h, int m) {
  buildTimeTarget(h, m);  // Erzeuge Ziel-Array targetLeds (berührt nicht WIFI_LEDS)
  crossFade();            // Blende weich über von leds[] -> targetLeds[]
  applyWifiStatusVisuals();
  FastLED.show();
}

void startAnimation() {
  FastLED.setBrightness(25);  // Reduzierte Starthelligkeit zur Vermeidung von USB-Brownouts

  // alles aus
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();

  // Reihenfolge mischen
  uint8_t order[NUM_LEDS];
  for (int i = 0; i < NUM_LEDS; i++) order[i] = i;

  for (int i = NUM_LEDS - 1; i > 0; i--) {
    int j = random(i + 1);
    uint8_t t = order[i];
    order[i] = order[j];
    order[j] = t;
  }

  // LEDs zufällig bunt einschalten
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[order[i]] = CHSV(random8(), 255, 200);
    FastLED.show();
    delay(35);  // bestimmt Gesamtdauer
  }

  delay(500);

  // weich ausblenden (startet bei der reduzierten Helligkeit)
  for (int b = 25; b >= 0; b -= 1) {
    FastLED.setBrightness(b);
    FastLED.show();
    delay(30);
  }

  FastLED.setBrightness(255);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();
}


/* ========== Setup & loop ========== */

void setup() {
  Serial.begin(115200);
  delay(50);

  FastLED.addLeds<WS2812, DATA_PIN, GRB>(leds, NUM_LEDS);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  fill_solid(targetLeds, NUM_LEDS, CRGB::Black);

  loadSettings();

  startAnimation();

  Serial.print("Verbinde mit WLAN: ");
  Serial.println(storedSSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(storedSSID.c_str(), storedPass.c_str());

  wifiConnecting = true;
  int attempts = 0;

  // Warte maximal ~15 Sekunden auf Verbindung (30 Versuche à 500ms)
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;

    applyWifiStatusVisuals();
    FastLED.show();
  }
  Serial.println();

  wifiConnecting = false;

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Erfolgreich verbunden! IP-Adresse: ");
    Serial.println(WiFi.localIP());

    // Deutsche Zeitzonen-Regel / NTP mit geladener Zeitzone initialisieren
    configTzTime(TZ_OPTIONS[timezoneIndex], "de.pool.ntp.org", "pool.ntp.org");

    // Warte maximal 10 Sekunden auf erste NTP-Synchronisierung
    unsigned long startNtpWait = millis();
    struct tm timeinfo;
    while (millis() - startNtpWait < 10000UL) {
      if (getLocalTime(&timeinfo)) {
        if (timeinfo.tm_year > 120) {
          ntpSynced = true;
          break;
        }
      }
      applyWifiStatusVisuals();
      FastLED.show();
      delay(100);
    }

    if (ntpSynced) {
      Serial.println("NTP-Zeit erfolgreich empfangen!");
      
      // Erfolgs-Feedback: LEDs kurz grün aufleuchten lassen
      const uint8_t* wLeds = getWifiLeds();
      for (uint8_t i = 0; i < 4; i++) {
        if (wLeds[i] < NUM_LEDS) leds[wLeds[i]] = CRGB(0, 150, 0);
      }
      FastLED.show();
      delay(1000);
      for (uint8_t i = 0; i < 4; i++) {
        if (wLeds[i] < NUM_LEDS) leds[wLeds[i]] = CRGB::Black;
      }
      FastLED.show();
    } else {
      Serial.println("NTP-Synchronisierung in der Startphase fehlgeschlagen. Wird im Hintergrund fortgesetzt.");
    }

    // Webserver im Heimnetzwerk starten
    server.on("/", handleRoot);
    server.on("/save", handleSave);
    server.on("/api/state", handleApiState);
    server.on("/api/notify", handleApiNotify);
    server.onNotFound(handleNotFound);
    server.begin();

    // mDNS im Heimnetzwerk starten
    if (MDNS.begin("wordclock")) {
      Serial.println("mDNS-Responder gestartet (http://wordclock.local)");
      MDNS.addService("http", "tcp", 80);
    }

    // OTA (Over-The-Air) Update initialisieren
    ArduinoOTA.setHostname("wordclock");
    ArduinoOTA.setPassword("wordclock");

    ArduinoOTA.onStart([]() {
      Serial.println("OTA Update gestartet...");
      // Alle LEDs ausschalten für sauberen Start
      fill_solid(leds, NUM_LEDS, CRGB::Black);
      FastLED.show();
    });

    ArduinoOTA.onEnd([]() {
      Serial.println("OTA Update abgeschlossen!");
      // Kurz alle LEDs grün als Bestätigung
      fill_solid(leds, NUM_LEDS, CRGB(0, 100, 0));
      FastLED.show();
      delay(500);
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      uint8_t percent = (progress / (total / 100));
      // Fortschrittsbalken auf den LEDs anzeigen (erste Reihe = 11 LEDs)
      uint8_t litLeds = map(percent, 0, 100, 0, NUM_LEDS);
      for (int i = 0; i < NUM_LEDS; i++) {
        leds[i] = (i < litLeds) ? CRGB(0, 0, 150) : CRGB::Black;
      }
      FastLED.show();
    });

    ArduinoOTA.onError([](ota_error_t error) {
      Serial.printf("OTA Fehler [%u]: ", error);
      if (error == OTA_AUTH_ERROR) Serial.println("Auth fehlgeschlagen");
      else if (error == OTA_BEGIN_ERROR) Serial.println("Begin fehlgeschlagen");
      else if (error == OTA_CONNECT_ERROR) Serial.println("Connect fehlgeschlagen");
      else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive fehlgeschlagen");
      else if (error == OTA_END_ERROR) Serial.println("End fehlgeschlagen");
      // Fehler: LEDs rot
      fill_solid(leds, NUM_LEDS, CRGB(150, 0, 0));
      FastLED.show();
    });

    ArduinoOTA.begin();
    Serial.println("OTA bereit (Hostname: wordclock, Passwort: wordclock)");

    // UDP Broadcast-Server starten
    udp.begin(UDP_PORT);
    Serial.print("UDP Broadcast Server gestartet auf Port ");
    Serial.println(UDP_PORT);
  } else {
    Serial.println("Verbindung fehlgeschlagen. Versuche laufen im Hintergrund weiter.");
  }

  // Sofort aktuelle Zeit anzeigen (kleiner Crossfade) falls synchronisiert
  struct tm timeinfo;
  if (getLocalTime(&timeinfo) && timeinfo.tm_year > 120) {
    lastMinute = timeinfo.tm_min;
    buildTimeTarget(timeinfo.tm_hour, timeinfo.tm_min);
    crossFade(18, 12);
  } else {
    clearTarget();
    crossFade(18, 12);
  }

  // WiFi-Statusvisualisierung überlagern
  applyWifiStatusVisuals();
  FastLED.show();
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    ArduinoOTA.handle();
    server.handleClient();

    // UDP Broadcast-Discovery verarbeiten
    int packetSize = udp.parsePacket();
    if (packetSize) {
      char packetBuffer[50];
      int len = udp.read(packetBuffer, 49);
      if (len > 0) {
        packetBuffer[len] = 0;
      }
      String request = String(packetBuffer);
      if (request == "ping_wordclock") {
        udp.beginPacket(udp.remoteIP(), udp.remotePort());
        udp.print("wordclock_ack");
        udp.endPacket();
      }
    }
  } else {
    // Falls WLAN getrennt ist, versuchen wir im Hintergrund alle 15 Sekunden wiederzuverbinden
    static unsigned long lastReconnectAttempt = 0;
    if (millis() - lastReconnectAttempt > 15000UL) {
      lastReconnectAttempt = millis();
      Serial.println("WLAN getrennt. Versuche Wiederverbindung...");
      WiFi.begin(storedSSID.c_str(), storedPass.c_str());
    }
  }

  // NTP-Status im Betrieb prüfen
  struct tm timeinfo;
  bool timeValid = false;
  if (getLocalTime(&timeinfo)) {
    if (timeinfo.tm_year > 120) {
      timeValid = true;
      ntpSynced = true;
    }
  }

  // Stündliche Gong-Animation prüfen (nur wenn Uhr an und Zeit gültig)
  if (timeValid && !bedtimeMode && !notificationActive && !hourlyChimeActive) {
    int currentHourForChime = timeinfo.tm_hour;
    if (timeinfo.tm_min == 0 && currentHourForChime != lastChimeHour) {
      lastChimeHour = currentHourForChime;
      playHourlyChime();
      // Nach der Chime-Animation die Zeitanzeige neu laden
      // (lastMinute wurde bereits in playHourlyChime zurückgesetzt)
    }
    // Stundenwechsel-Tracking aktualisieren (für den Fall, dass min > 0)
    if (timeinfo.tm_min != 0 && lastChimeHour != currentHourForChime) {
      // Verpasste Stunde (z.B. nach Neustart) nicht nachholen
      lastChimeHour = currentHourForChime;
    }
  }

  // Anzeige aktualisieren (abhaengig vom Bedtime-Modus, Notification-Modus oder Effekt-Modus)
  if (notificationActive && !bedtimeMode) {
    drawNotificationAnimation();
  } else if (bedtimeMode) {
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    FastLED.show();
  } else if (timeValid) {
    if (effectMode == 0) {
      // Standard-Modus: nur bei Minutenwechsel aktualisieren
      applyWifiStatusVisuals();
      if (timeinfo.tm_min != lastMinute) {
        lastMinute = timeinfo.tm_min;
        showTimeAndFade(timeinfo.tm_hour, timeinfo.tm_min);
      } else if (!ntpSynced || WiFi.status() != WL_CONNECTED) {
        FastLED.show();
      }
    } else if (effectMode == 7) {
      // Zufall-Modus
      lastMinute = timeinfo.tm_min;
      handleRandomMode(timeinfo.tm_hour, timeinfo.tm_min);
    } else {
      // Effekt-Modi 1-6: jeden Frame aktualisieren
      lastMinute = timeinfo.tm_min;
      runEffect(effectMode, timeinfo.tm_hour, timeinfo.tm_min);
    }
  } else {
    applyWifiStatusVisuals();
    FastLED.show();
  }

  delay(80);
}
