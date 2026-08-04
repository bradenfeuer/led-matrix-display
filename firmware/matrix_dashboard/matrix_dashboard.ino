/*
 * ESP32 LED Matrix Smart Dashboard
 * ---------------------------------
 * A 128x32 HUB75 LED matrix desk dashboard driven by an ESP32.
 *
 * Features:
 *   - Clock + date (NTP synced, auto DST)
 *   - Live weather via Open-Meteo (icon + temp + condition)
 *   - Stock ticker via Finnhub (price change % with up/down arrow)
 *   - Spotify now-playing with scrolling track/artist text and live progress bar
 *   - Todoist tasks with scrolling text and due dates
 *   - Animated aurora + twinkling stars idle screen when nothing is playing
 *
 * Architecture:
 *   - Each API poll runs as its own FreeRTOS task pinned to core 0,
 *     so the render loop on core 1 never blocks on network I/O.
 *   - Shared state is protected with mutexes (one for data, one for HTTP,
 *     since the TLS client can't handle concurrent requests).
 *   - Rendering is dirty-region based: each screen zone only repaints
 *     when its data actually changes, which eliminates flicker.
 *   - Watchdogs: WiFi auto-reconnect, stale TLS connection reset, and a
 *     full ESP.restart() if no network call has succeeded in 15 minutes.
 *
 * Hardware:
 *   - ESP32 + 2x chained 64x32 P5 HUB75 panels
 *   - Pin mapping below; images.h holds the bitmap icons.
 */

//================================================================ LIBRARIES
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <SpotifyArduino.h>
#include <time.h>
#include <Fonts/TomThumb.h>
#include "images.h"

//================================================================ USER CONFIG
// Fill these in with your own credentials before flashing.
// (Or move this block to an untracked secrets.h and #include it.)
#define WIFI_SSID             "YOUR_WIFI_SSID"
#define WIFI_PASSWORD         "YOUR_WIFI_PASSWORD"

#define SPOTIFY_CLIENT_ID     "YOUR_SPOTIFY_CLIENT_ID"
#define SPOTIFY_CLIENT_SECRET "YOUR_SPOTIFY_CLIENT_SECRET"
#define SPOTIFY_REFRESH_TOKEN "YOUR_SPOTIFY_REFRESH_TOKEN"
#define SPOTIFY_MARKET        "US"

#define TODOIST_TOKEN         "YOUR_TODOIST_API_TOKEN"
#define FINNHUB_TOKEN         "YOUR_FINNHUB_API_KEY"
#define STOCK_SYMBOL          "QQQ"

// Location for weather (decimal degrees, as strings)
#define WEATHER_LAT           "YOUR_LATITUDE"
#define WEATHER_LON           "YOUR_LONGITUDE"

// POSIX timezone string (default: US Central with DST)
#define TZ_STRING             "CST6CDT,M3.2.0,M11.1.0"

//================================================================ PANEL WIRING
#define R1_PIN 19
#define G1_PIN 13
#define B1_PIN 18
#define R2_PIN 5
#define G2_PIN 12
#define B2_PIN 8

#define A_PIN 44
#define B_PIN 14
#define C_PIN 4
#define D_PIN 10
#define E_PIN 6   // required for 1/32 scan panels, safe to leave defined

#define LAT_PIN 9
#define OE_PIN 15
#define CLK_PIN 2

//================================================================ PANEL CONFIG
#define PANEL_RES_X 64   // width of each panel
#define PANEL_RES_Y 32   // height of each panel
#define PANEL_CHAIN 2    // number of chained panels

MatrixPanel_I2S_DMA *dma_display = nullptr;

WiFiMulti wifiMulti;
WiFiClientSecure secureClient;
SpotifyArduino spotify(secureClient, SPOTIFY_CLIENT_ID,
                       SPOTIFY_CLIENT_SECRET, SPOTIFY_REFRESH_TOKEN);

//================================================================ COLORS
uint16_t BLACK, WHITE, RED, GREEN, BLUE, YELLOW, ORANGE, PURPLE, CYAN, PINK, GRAY;

//================================================================ SHARED STATE
enum PlayState { NOTHING, PAUSED, PLAYING };

// Written by background tasks, read by the render loop
SemaphoreHandle_t stateMutex;   // guards all shared data below
SemaphoreHandle_t httpMutex;    // one HTTPS request at a time

volatile PlayState playState = NOTHING;
char trackName[64]  = "";
char artistName[64] = "";
volatile int progressMs = 0, durationMs = 0;
volatile unsigned long progressAnchor = 0;

volatile float weatherTemp  = 0;
volatile int   weatherCode  = -1;   // -1 = no data yet
volatile bool  weatherIsDay = true;

volatile float stkPer   = 0;
volatile float stkPrice = 0;
volatile bool  stkData  = false;

char todoText[3][24];
char todoDue[3][8];
volatile int todoCount = 0;

volatile unsigned long lastNetOk = 0;   // network watchdog

//================================================================ RENDER STATE
struct tm timeinfo;
unsigned long lastSecond = 0;

// Change-detection caches so each zone only repaints when its data changes
static int   lastMin     = -1;
static bool  staticDrawn = false;
static float lastStkPer  = -999;
static bool  lastStkOk   = false;
static int   lastWCode   = -2;
static int   lastWTempI  = -999;
static bool  lastWDay    = true;
static char  lastTodoDueAll[40] = "";
static PlayState lastIconPs = NOTHING;
static bool  iconInit    = false;
PlayState prevPs = NOTHING;

// Off-screen canvases for smooth text scrolling
GFXcanvas1 trackCanvas(49, 6);
GFXcanvas1 artistCanvas(49, 6);
GFXcanvas1 todoCanvas(42, 6);
char scrollTrack[64] = "";
char scrollArtist[64] = "";
char scrollTodo[3][24];
int trackW = 0, trackX = 0;
int artistW = 0, artistX = 0;
int todoW[3] = {0,0,0}, todoSX[3] = {0,0,0};
unsigned long lastScrollFrame = 0;

const char* days[]   = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
const char* months[] = {"JAN","FEB","MAR","APR","MAY","JUN",
                        "JUL","AUG","SEP","OCT","NOV","DEC"};

//================================================================ HELPERS
// "2026-07-10" or "2026-07-10T12:00:00" -> "7/10"
void formatDue(const char* d, char* out, int outSize) {
  if (d == nullptr || strlen(d) < 10) { out[0] = 0; return; }
  snprintf(out, outSize, "%d/%d", atoi(d + 5), atoi(d + 8));
}

// Map WMO weather codes: 0=CLEAR 1=CLOUDY 2=RAIN 3=SNOW 4=STORM
int weatherCategory(int code) {
  if (code <= 1)  return 0;   // clear / mainly clear
  if (code <= 48) return 1;   // partly cloudy, overcast, fog
  if (code <= 67) return 2;   // drizzle, rain
  if (code <= 77) return 3;   // snow
  if (code <= 82) return 2;   // rain showers
  return 4;                   // thunderstorm (95+)
}
const char* weatherNames[] = {"CLEAR","CLOUDY","RAIN","SNOW","STORM"};

//================================================================ BACKGROUND TASKS
void weatherTask(void *param) {
  vTaskDelay(pdMS_TO_TICKS(4000));
  for (;;) {
    xSemaphoreTake(httpMutex, portMAX_DELAY);
    {
      WiFiClientSecure wclient;
      wclient.setInsecure();
      HTTPClient http;
      http.begin(wclient, "https://api.open-meteo.com/v1/forecast?latitude=" WEATHER_LAT
                          "&longitude=" WEATHER_LON
                          "&current=temperature_2m,weather_code,is_day&temperature_unit=fahrenheit");
      int code = http.GET();
      if (code == 200) {
        JsonDocument doc;
        deserializeJson(doc, http.getString());
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        weatherTemp  = doc["current"]["temperature_2m"];
        weatherCode  = doc["current"]["weather_code"];
        weatherIsDay = doc["current"]["is_day"] == 1;
        xSemaphoreGive(stateMutex);
        lastNetOk = millis();
      }
      http.end();
    }
    xSemaphoreGive(httpMutex);
    vTaskDelay(pdMS_TO_TICKS(10 * 60 * 1000));   // every 10 min
  }
}

void stockTask(void *param) {
  vTaskDelay(pdMS_TO_TICKS(8000));
  for (;;) {
    xSemaphoreTake(httpMutex, portMAX_DELAY);
    {
      WiFiClientSecure sclient;
      sclient.setInsecure();
      HTTPClient http;
      http.begin(sclient, "https://finnhub.io/api/v1/quote?symbol=" STOCK_SYMBOL "&token=" FINNHUB_TOKEN);
      int code = http.GET();
      if (code == 200) {
        JsonDocument doc;
        deserializeJson(doc, http.getString());
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        stkPer   = doc["dp"];
        stkPrice = doc["c"];
        stkData  = true;
        xSemaphoreGive(stateMutex);
        lastNetOk = millis();
      }
      http.end();
    }
    xSemaphoreGive(httpMutex);
    vTaskDelay(pdMS_TO_TICKS(60 * 1000));   // every 60s
  }
}

void todoTask(void *param) {
  vTaskDelay(pdMS_TO_TICKS(12000));
  for (;;) {
    xSemaphoreTake(httpMutex, portMAX_DELAY);
    {
      WiFiClientSecure tclient;
      tclient.setInsecure();
      HTTPClient http;
      http.begin(tclient, "https://api.todoist.com/api/v1/tasks");
      http.addHeader("Authorization", "Bearer " TODOIST_TOKEN);
      int code = http.GET();
      if (code == 200) {
        JsonDocument doc;
        deserializeJson(doc, http.getString());
        JsonArray arr = doc["results"].as<JsonArray>();
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        todoCount = 0;
        for (JsonObject t : arr) {
          if (todoCount >= 3) break;
          strlcpy(todoText[todoCount], t["content"] | "", sizeof(todoText[0]));
          const char* d = t["due"]["datetime"] | (const char*)(t["due"]["date"] | "");
          formatDue(d, todoDue[todoCount], sizeof(todoDue[0]));
          todoCount++;
        }
        xSemaphoreGive(stateMutex);
        lastNetOk = millis();
      }
      http.end();
    }
    xSemaphoreGive(httpMutex);
    vTaskDelay(pdMS_TO_TICKS(60 * 1000));   // every 60s
  }
}

void onCurrentlyPlaying(CurrentlyPlaying current) {
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  strlcpy(trackName,  current.trackName,             sizeof(trackName));
  strlcpy(artistName, current.artists[0].artistName, sizeof(artistName));
  progressMs = current.progressMs;
  durationMs = current.durationMs;
  playState  = current.isPlaying ? PLAYING : PAUSED;
  progressAnchor = millis();
  xSemaphoreGive(stateMutex);
}

void spotifyTask(void *param) {
  for (;;) {
    // WiFi watchdog — reconnect if dropped
    if (WiFi.status() != WL_CONNECTED) {
      wifiMulti.run();
      vTaskDelay(pdMS_TO_TICKS(2000));
      continue;
    }

    xSemaphoreTake(httpMutex, portMAX_DELAY);
    spotify.checkAndRefreshAccessToken();
    int status = spotify.getCurrentlyPlaying(onCurrentlyPlaying, SPOTIFY_MARKET);
    if (status >= 200 && status <= 299) lastNetOk = millis();

    // Kill stale TLS connection so the next poll starts clean
    if (status < 200 || status > 299) secureClient.stop();

    xSemaphoreGive(httpMutex);

    if (status == 204) {   // nothing playing
      xSemaphoreTake(stateMutex, portMAX_DELAY);
      playState = NOTHING;
      xSemaphoreGive(stateMutex);
    }
    vTaskDelay(pdMS_TO_TICKS(5000));   // poll every 5s
  }
}

//================================================================ DRAWING
void drawBitmap16(int startX, int startY,
                  const uint16_t bitmap[], int width, int height)
{
  for (int y = 0; y < height; y++)
    for (int x = 0; x < width; x++)
    {
      uint16_t color = bitmap[y * width + x];
      if (color != 0x0000)
        dma_display->drawPixel(startX + x, startY + y, color);
    }
}

// Idle animation: drifting aurora waves with twinkling stars above/below.
static uint8_t  starLit[12] = {0,0,0,0,0,0,0,0,0,0,0,0};
static uint16_t starHide = 0;
static unsigned long lastStarShuffle = 0;

void drawAurora() {
  float t = millis() / 1000.0f;

  // 12 star zones (6 top, 6 bottom), scattered vertically, 2 spots each
  const uint8_t zx[12][2] = {{2,7},{13,18},{24,29},{34,39},{45,50},{56,61},
                             {4,9},{15,20},{26,31},{37,42},{48,53},{58,63}};
  const uint8_t zy[12][2] = {{1,3},{0,4},{2,0},{3,1},{0,4},{2,0},
                             {14,11},{15,12},{11,14},{12,15},{14,11},{12,15}};

  if (millis() - lastStarShuffle >= 4000) {   // every 4s one star hops spots
    lastStarShuffle = millis();
    uint8_t z = esp_random() % 12;
    starLit[z] ^= 1;
    starHide &= ~(1 << z);
  }

  // decide visible stars BEFORE painting, one per column max
  uint8_t starRow[64];
  memset(starRow, 255, sizeof(starRow));
  for (int z = 0; z < 12; z++) {
    uint8_t sx = zx[z][starLit[z]];
    uint8_t sy = zy[z][starLit[z]];
    float wave = 5.8f + 2.4f * sinf(sx * 0.13f + t * 0.50f)
                      + 1.3f * sinf(sx * 0.055f - t * 0.27f);
    float d = sy - wave;
    float glow = (d < 0) ? (1.0f + d * 0.32f) : (1.0f - d * 0.16f);
    if (starHide & (1 << z)) { if (glow < 0.05f) starHide &= ~(1 << z); }  // reappear
    else                     { if (glow > 0.12f) starHide |=  (1 << z); }  // aurora overrides
    if (!(starHide & (1 << z))) starRow[sx] = sy;
  }

  for (int px = 0; px < 64; px++) {
    float wave = 5.8f
               + 2.4f * sinf(px * 0.13f  + t * 0.50f)
               + 1.3f * sinf(px * 0.055f - t * 0.27f);
    float hueK = px * 0.055f - t * 0.30f;
    uint8_t r0 = 95  + 90  * sinf(hueK);
    uint8_t g0 = 128 + 127 * sinf(hueK + 2.1f);
    uint8_t b0 = 165 + 90  * sinf(hueK + 4.2f);
    for (int py = 0; py < 16; py++) {
      if (starRow[px] == py) {   // star pixel: single clean write
        dma_display->drawPixel(px, 16 + py, dma_display->color565(140, 140, 140));
        continue;
      }
      float d = py - wave;
      float br = (d < 0) ? (1.0f + d * 0.32f) : (1.0f - d * 0.16f);
      if (br < 0.02f) br = 0.02f;
      br *= 0.65f;
      dma_display->drawPixel(px, 16 + py,
        dma_display->color565((uint8_t)(r0 * br),
                              (uint8_t)(g0 * br),
                              (uint8_t)(b0 * br)));
    }
  }
}

//================================================================ SETUP
void setup() {
  delay(1000);

  // ---- panel init ----
  HUB75_I2S_CFG::i2s_pins _pins = {R1_PIN, G1_PIN, B1_PIN, R2_PIN, G2_PIN, B2_PIN,
                                   A_PIN, B_PIN, C_PIN, D_PIN, E_PIN,
                                   LAT_PIN, OE_PIN, CLK_PIN};
  HUB75_I2S_CFG mxconfig(PANEL_RES_X, PANEL_RES_Y, PANEL_CHAIN, _pins);
  mxconfig.i2sspeed = HUB75_I2S_CFG::HZ_20M;

  dma_display = new MatrixPanel_I2S_DMA(mxconfig);
  dma_display->begin();
  dma_display->setLatBlanking(4);
  dma_display->setBrightness8(155);   // 0-255
  dma_display->setTextWrap(false);

  // ---- wifi + time ----
  wifiMulti.addAP(WIFI_SSID, WIFI_PASSWORD);
  while (wifiMulti.run() != WL_CONNECTED) {
    delay(500);
  }
  WiFi.setSleep(false);
  configTzTime(TZ_STRING, "pool.ntp.org");

  // ---- spotify ----
  secureClient.setInsecure();     // skip cert validation
  spotify.refreshAccessToken();   // get first access token

  // ---- background tasks on core 0 (render loop stays on core 1) ----
  stateMutex = xSemaphoreCreateMutex();
  httpMutex  = xSemaphoreCreateMutex();
  lastNetOk = millis();
  xTaskCreatePinnedToCore(spotifyTask, "spotify", 10000, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(weatherTask, "weather", 10000, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(todoTask,    "todo",    12000, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(stockTask,   "stock",   10000, NULL, 1, NULL, 0);

  // ---- palette ----
  BLACK  = dma_display->color565(0,   0,   0);
  WHITE  = dma_display->color565(255, 255, 255);
  RED    = dma_display->color565(255, 0,   0);
  GREEN  = dma_display->color565(0,   255, 0);
  BLUE   = dma_display->color565(0,   0,   255);
  YELLOW = dma_display->color565(255, 255, 0);
  ORANGE = dma_display->color565(255, 165, 0);
  PURPLE = dma_display->color565(128, 0,   255);
  CYAN   = dma_display->color565(0,   255, 255);
  PINK   = dma_display->color565(255, 105, 180);
  GRAY   = dma_display->color565(128, 128, 128);

  dma_display->clearScreen();
  delay(1000);
}

//================================================================ LOOP
void loop() {
  // full restart if no network call has succeeded in 15 minutes
  if (millis() - lastNetOk > 15UL * 60UL * 1000UL) ESP.restart();

  dma_display->setTextSize(1);

  // ---------- once per second: clock/date, weather, stock, icon, progress bar ----------
  if (millis() - lastSecond >= 1000)
  {
    lastSecond += 1000;
    if (getLocalTime(&timeinfo))
    {
      // ---- one-time static art ----
      if (!staticDrawn) {
        staticDrawn = true;
        drawBitmap16(103, 0, longhorn24, 25, 14);   // logo
      }

      int hour = timeinfo.tm_hour;
      String ampm = (hour >= 12) ? "PM" : "AM";
      hour = hour % 12;
      if (hour == 0) hour = 12;

      // ---- snapshot stock ----
      xSemaphoreTake(stateMutex, portMAX_DELAY);
      float sPer = stkPer;
      bool  sOk  = stkData;
      xSemaphoreGive(stateMutex);

      // ---- clock + date + stock: only repaint when minute or stock changes ----
      bool stockChanged = (sOk != lastStkOk) || (fabs(sPer - lastStkPer) > 0.001f);
      if (timeinfo.tm_min != lastMin || stockChanged)
      {
        lastMin    = timeinfo.tm_min;
        lastStkOk  = sOk;
        lastStkPer = sPer;

        dma_display->fillRect(0, 0, PANEL_RES_X, 18, BLACK);

        dma_display->setFont();
        dma_display->setCursor(0, 0);
        dma_display->setTextColor(CYAN);
        dma_display->printf("%d:%02d", hour, timeinfo.tm_min);

        int ampmX = dma_display->getCursorX();
        dma_display->setFont(&TomThumb);
        dma_display->setCursor(ampmX + 2, 8);
        dma_display->print(ampm);

        dma_display->setCursor(0, 13);
        dma_display->setTextColor(YELLOW);
        dma_display->printf("%s, %s %d", days[timeinfo.tm_wday], months[timeinfo.tm_mon], timeinfo.tm_mday);

        if (sOk) {
          dma_display->setFont(&TomThumb);
          dma_display->setTextColor(PINK);
          dma_display->setCursor(47, 7);
          dma_display->print(STOCK_SYMBOL);
          uint16_t sCol = (sPer >= 0) ? GREEN : RED;
          if (sPer >= 0) dma_display->fillTriangle(43, 12, 47, 12, 45, 8, sCol);
          else           dma_display->fillTriangle(43, 8, 47, 8, 45, 12, sCol);
          dma_display->setTextColor(sCol);
          dma_display->setCursor(50, 13);
          dma_display->printf("%.1f%%", fabs(sPer));
        }
      }

      // ---- weather: only repaint when it changes ----
      xSemaphoreTake(stateMutex, portMAX_DELAY);
      float wTemp = weatherTemp;
      int   wCode = weatherCode;
      bool  wDay  = weatherIsDay;
      xSemaphoreGive(stateMutex);

      int wTempI = (int)round(wTemp);
      if (wCode >= 0 && (wCode != lastWCode || wTempI != lastWTempI || wDay != lastWDay))
      {
        lastWCode = wCode; lastWTempI = wTempI; lastWDay = wDay;
        dma_display->fillRect(66, 0, 36, 15, BLACK);
        int cat = weatherCategory(wCode);
        const uint16_t* icon = (cat == 0) ? (wDay ? sunIcon : moonIcon) : catIcons[cat];
        drawBitmap16(66, 2, icon, 10, 10);
        dma_display->setFont();
        dma_display->setTextColor(WHITE);
        dma_display->setCursor(78, 1);
        dma_display->printf("%d", wTempI);
        dma_display->drawCircle(dma_display->getCursorX()+1, 2, 1, WHITE);
        dma_display->setFont(&TomThumb);
        dma_display->setTextColor(BLUE);
        dma_display->setCursor(78, 13);
        dma_display->print(weatherNames[cat]);
      }

      // ---- todo due dates: only repaint when they change ----
      char tDue[3][12]; int tCount;
      xSemaphoreTake(stateMutex, portMAX_DELAY);
      tCount = todoCount;
      for (int i = 0; i < 3; i++) strlcpy(tDue[i], todoDue[i], sizeof(tDue[0]));
      xSemaphoreGive(stateMutex);

      char dueSig[40];
      snprintf(dueSig, sizeof(dueSig), "%d|%s|%s|%s", tCount, tDue[0], tDue[1], tDue[2]);
      if (strcmp(dueSig, lastTodoDueAll) != 0) {
        strlcpy(lastTodoDueAll, dueSig, sizeof(lastTodoDueAll));
        dma_display->fillRect(108, 16, 20, 17, BLACK);
        dma_display->setFont(&TomThumb);
        dma_display->setTextColor(WHITE);
        for (int i = 0; i < tCount; i++) {
          if (tDue[i][0]) {
            dma_display->setCursor(108, 20 + i * 6);
            dma_display->print(tDue[i]);
          }
        }
      }

      // ---- spotify progress: snapshot ----
      xSemaphoreTake(stateMutex, portMAX_DELAY);
      PlayState ps = playState;
      int prog = progressMs, dur = durationMs;
      unsigned long anchor = progressAnchor;
      xSemaphoreGive(stateMutex);
      if (ps == PLAYING) prog += (int)(millis() - anchor);
      if (prog > dur) prog = dur;

      // icon: only repaint on play-state change
      if (!iconInit || ps != lastIconPs) {
        iconInit = true; lastIconPs = ps;
        if (ps == PLAYING || ps == PAUSED) {
          dma_display->fillRect(0, 18, 15, 14, BLACK);
          drawBitmap16(0, 18, spotify14, 13, 13);
        }
      }

      // progress bar (this one genuinely moves every second)
      if (ps != NOTHING) {
        dma_display->fillRect(15, 30, 49, 2, BLACK);
        if (ps == PLAYING && dur > 0) {
          dma_display->drawFastHLine(15, 30, 46, dma_display->color565(30, 60, 30));
          int barW = map(prog, 0, dur, 0, 46);
          dma_display->drawFastHLine(15, 30, barW, GREEN);
        }
      }

      // dividers — harmless to redraw (same color, no black flash), repairs any clip
      uint16_t DIMGRAY = dma_display->color565(80, 80, 80);
      dma_display->drawFastHLine(2, 14, 124, DIMGRAY);
      dma_display->drawFastVLine(40, 1, 12, DIMGRAY);
      dma_display->drawFastVLine(64, 1, 12, DIMGRAY);
      dma_display->drawFastVLine(102, 1, 12, DIMGRAY);
      dma_display->drawFastVLine(64, 16, 15, DIMGRAY);
    }
  }

  // ---------- ~10 fps: scrolling text region ----------
  if (millis() - lastScrollFrame >= 100) {
    lastScrollFrame = millis();

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    PlayState ps = playState;
    char track[64], artist[64];
    strlcpy(track,  trackName,  sizeof(track));
    strlcpy(artist, artistName, sizeof(artist));
    xSemaphoreGive(stateMutex);

    if (ps != prevPs && prevPs == NOTHING) {
      dma_display->fillRect(0, 16, 64, 16, BLACK);
      iconInit = false;   // force logo repaint next second
    }
    if (ps == PLAYING) {
      // --- track (y=18, pink) ---
      if (strcmp(track, scrollTrack) != 0) {
        strlcpy(scrollTrack, track, sizeof(scrollTrack));
        int16_t x1, y1; uint16_t w, h;
        trackCanvas.setFont(&TomThumb);
        trackCanvas.setTextWrap(false);
        trackCanvas.getTextBounds(scrollTrack, 0, 5, &x1, &y1, &w, &h);
        trackW = w;
        trackX = 0;
      }
      trackCanvas.fillScreen(0);
      if (trackW <= 49) {
        trackCanvas.setCursor(0, 5);
        trackCanvas.print(scrollTrack);
      } else {
        trackCanvas.setCursor(-trackX, 5);
        trackCanvas.print(scrollTrack);
        trackCanvas.setCursor(-trackX + trackW + 12, 5);
        trackCanvas.print(scrollTrack);
        if (++trackX >= trackW + 12) trackX = 0;
      }
      dma_display->drawBitmap(15, 18, trackCanvas.getBuffer(), 49, 6, PINK, BLACK);

      // --- artist (y=24, purple) ---
      if (strcmp(artist, scrollArtist) != 0) {
        strlcpy(scrollArtist, artist, sizeof(scrollArtist));
        int16_t x1, y1; uint16_t w, h;
        artistCanvas.setFont(&TomThumb);
        artistCanvas.setTextWrap(false);
        artistCanvas.getTextBounds(scrollArtist, 0, 5, &x1, &y1, &w, &h);
        artistW = w;
        artistX = 0;
      }
      artistCanvas.fillScreen(0);
      if (artistW <= 49) {
        artistCanvas.setCursor(0, 5);
        artistCanvas.print(scrollArtist);
      } else {
        artistCanvas.setCursor(-artistX, 5);
        artistCanvas.print(scrollArtist);
        artistCanvas.setCursor(-artistX + artistW + 12, 5);
        artistCanvas.print(scrollArtist);
        if (++artistX >= artistW + 12) artistX = 0;
      }
      dma_display->drawBitmap(15, 24, artistCanvas.getBuffer(), 49, 6, PURPLE, BLACK);
    }
    else if (ps == NOTHING) {
      drawAurora();
    }
    else if (ps != prevPs) {   // just paused
      dma_display->fillRect(0, 16, 64, 16, BLACK);
      dma_display->setFont(&TomThumb);
      dma_display->setTextColor(GRAY);
      dma_display->setCursor(15, 25);
      dma_display->print("PAUSED");
    }
    prevPs = ps;

    // --- todo task text, scrolling (x 66-107) ---
    char tTxt[3][24]; int tC;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    tC = todoCount;
    for (int i = 0; i < 3; i++)
      strlcpy(tTxt[i], todoText[i], sizeof(tTxt[0]));
    xSemaphoreGive(stateMutex);

    for (int i = 0; i < 3; i++) {
      todoCanvas.fillScreen(0);
      if (i < tC) {
        for (char* p = tTxt[i]; *p; p++) *p = toupper(*p);
        if (strcmp(tTxt[i], scrollTodo[i]) != 0) {
          strlcpy(scrollTodo[i], tTxt[i], sizeof(scrollTodo[0]));
          int16_t x1, y1; uint16_t w, h;
          todoCanvas.setFont(&TomThumb);
          todoCanvas.setTextWrap(false);
          todoCanvas.getTextBounds(scrollTodo[i], 0, 5, &x1, &y1, &w, &h);
          todoW[i] = w;
          todoSX[i] = 0;
        }
        if (todoW[i] <= 42) {
          todoCanvas.setCursor(0, 5);
          todoCanvas.print(scrollTodo[i]);
        } else {
          todoCanvas.setCursor(-todoSX[i], 5);
          todoCanvas.print(scrollTodo[i]);
          todoCanvas.setCursor(-todoSX[i] + todoW[i] + 12, 5);
          todoCanvas.print(scrollTodo[i]);
          if (++todoSX[i] >= todoW[i] + 12) todoSX[i] = 0;
        }
      }
      dma_display->drawBitmap(66, 15 + i * 6, todoCanvas.getBuffer(), 42, 6, RED, BLACK);
    }
  }
}
