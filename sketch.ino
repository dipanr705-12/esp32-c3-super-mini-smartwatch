/*
 * ESP32-C3 Smartwatch (Wokwi Simulation)
 *
 * Implements the ESP32-C3 Smartwatch DIY project plan:
 * - SSD1306 128x64 I2C OLED (0x3C) on SDA=6, SCL=7
 * - DS1307 I2C RTC (0x68) on SDA=6, SCL=7
 * - 3 Pushbuttons (UP/BACK=3, SELECT=4, DOWN=5) + Touch button (TOUCH=10)
 * - Piezo Buzzer audio output (GPIO 1)
 * - Battery voltage monitor via Potentiometer (GPIO 0 / ADC)
 * - Wi-Fi NTP time sync (Wokwi-GUEST) & lightweight BLE companion UI
 *   (Note: Bluedroid BLE + Wi-Fi together exceed Wokwi's default 1.2MB ESP32-C3
 *    app partition, so BLE notifications/link are simulated via Serial "BLE:<msg>").
 *
 * Menu: Home -> Clock, Music, Games (Snake, Reaction, Dice), Bluetooth, Wi-Fi, Settings, Battery
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <RTClib.h>
#include <WiFi.h>
#include <time.h>

// ---------------- Pin Definitions ----------------
#define I2C_SDA     6
#define I2C_SCL     7
#define BUZZER_PIN  1
#define BATT_PIN    0

#define BTN_UP      3
#define BTN_SELECT  4
#define BTN_DOWN    5
#define BTN_TOUCH   10

// ---------------- Display & RTC ----------------
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
RTC_DS1307 rtc;
bool rtcReady = false;

// ---------------- BLE Companion State ----------------
bool bleEnabled = true;
bool bleConnected = false;
String lastBleMsg = "None";

// ---------------- Wi-Fi & Time ----------------
const char *WIFI_SSID = "Wokwi-GUEST";
const char *WIFI_PASS = "";
bool wifiConnected = false;
String wifiStatusText = "OFF";
long gmtOffsetSec = 0;

// ---------------- Settings & Power ----------------
bool use24Hour = false;
bool soundEnabled = true;
const uint16_t timeoutOptions[] = {15, 30, 0}; // seconds (0 = Never)
uint8_t timeoutIdx = 1;
unsigned long lastActivityMs = 0;
bool screenAsleep = false;

// ---------------- Button Handling ----------------
struct ButtonState {
  uint8_t pin;
  bool lastRaw;
  bool pressedEvent;
  unsigned long lastChangeMs;
};

ButtonState buttons[4] = {
  {BTN_UP,     HIGH, false, 0},
  {BTN_SELECT, HIGH, false, 0},
  {BTN_DOWN,   HIGH, false, 0},
  {BTN_TOUCH,  HIGH, false, 0}
};

enum BtnId { B_UP = 0, B_SELECT = 1, B_DOWN = 2, B_TOUCH = 3 };

void pollButtons() {
  unsigned long now = millis();
  for (int i = 0; i < 4; i++) {
    buttons[i].pressedEvent = false;
    bool raw = digitalRead(buttons[i].pin);
    if (raw != buttons[i].lastRaw && (now - buttons[i].lastChangeMs) > 35) {
      buttons[i].lastChangeMs = now;
      buttons[i].lastRaw = raw;
      if (raw == LOW) {
        buttons[i].pressedEvent = true;
        lastActivityMs = now;
      }
    }
  }
}

void beep(uint16_t freq, uint16_t durMs) {
  if (!soundEnabled) return;
  tone(BUZZER_PIN, freq, durMs);
}

// ---------------- App State ----------------
enum AppScreen {
  SCR_HOME,
  SCR_MENU,
  SCR_CLOCK,
  SCR_MUSIC,
  SCR_GAMES_MENU,
  SCR_GAME_SNAKE,
  SCR_GAME_REACTION,
  SCR_GAME_DICE,
  SCR_BLUETOOTH,
  SCR_WIFI,
  SCR_SETTINGS,
  SCR_BATTERY
};

AppScreen currentScreen = SCR_HOME;

const char *menuItems[] = {
  "Clock",
  "Music",
  "Games",
  "Bluetooth",
  "Wi-Fi",
  "Settings",
  "Battery",
  "< Home"
};
const int MENU_COUNT = 8;
int menuCursor = 0;

// ---------------- Music Player Data ----------------
struct Note {
  uint16_t freq;
  uint16_t dur;
};

const Note track1[] = {
  {523, 180}, {659, 180}, {784, 180}, {1047, 300},
  {784, 180}, {1047, 360}, {0, 120},
  {880, 180}, {784, 180}, {659, 180}, {523, 360}
};
const Note track2[] = {
  {440, 200}, {494, 200}, {523, 200}, {587, 200},
  {659, 300}, {587, 200}, {523, 200}, {440, 400}
};
const Note track3[] = {
  {659, 150}, {659, 150}, {0, 150}, {659, 150},
  {0, 150}, {523, 150}, {659, 300}, {784, 350}, {392, 350}
};

const char *trackNames[] = {"Sky Chime", "Night Pulse", "Retro Hop"};
const Note *tracks[] = {track1, track2, track3};
const int trackLengths[] = {11, 8, 9};
int currentTrack = 0;
int currentNote = 0;
bool musicPlaying = false;
unsigned long noteStartMs = 0;

void updateMusic() {
  if (!musicPlaying) return;
  unsigned long now = millis();
  const Note &n = tracks[currentTrack][currentNote];
  if (now - noteStartMs >= n.dur + 20) {
    currentNote++;
    if (currentNote >= trackLengths[currentTrack]) {
      currentNote = 0;
    }
    const Note &next = tracks[currentTrack][currentNote];
    if (next.freq > 0 && soundEnabled) {
      tone(BUZZER_PIN, next.freq, next.dur);
    } else {
      noTone(BUZZER_PIN);
    }
    noteStartMs = now;
  }
}

// ---------------- Snake Game State ----------------
#define SNAKE_COLS 32
#define SNAKE_ROWS 14
struct Pt { int8_t x, y; };
Pt snake[64];
int snakeLen = 4;
int8_t snakeDx = 1, snakeDy = 0;
Pt food = {16, 7};
int snakeScore = 0;
int snakeBest = 0;
bool snakeOver = false;
unsigned long lastSnakeTick = 0;

void resetSnake() {
  snakeLen = 4;
  for (int i = 0; i < snakeLen; i++) {
    snake[i] = {(int8_t)(10 - i), 7};
  }
  snakeDx = 1;
  snakeDy = 0;
  snakeScore = 0;
  snakeOver = false;
  food = {(int8_t)random(1, SNAKE_COLS - 1), (int8_t)random(1, SNAKE_ROWS - 1)};
  lastSnakeTick = millis();
}

// ---------------- Reaction Game State ----------------
enum ReactState { R_IDLE, R_WAIT, R_GO, R_RESULT };
ReactState reactState = R_IDLE;
unsigned long reactWaitUntil = 0;
unsigned long reactGoTime = 0;
long reactLastMs = 0;
long reactBestMs = 9999;
bool reactTooSoon = false;

// ---------------- Dice Game State ----------------
int diceValue = 6;
bool diceRolling = false;
unsigned long diceRollEnd = 0;

// ---------------- Games Submenu & Settings Cursor ----------------
int gamesCursor = 0;
int settingsCursor = 0;

// ---------------- Helpers ----------------
int getBatteryPercent(float *outVolts = nullptr) {
  int raw = analogRead(BATT_PIN);
  float volts = 3.00f + (raw / 4095.0f) * 1.20f;
  int pct = map(raw, 0, 4095, 0, 100);
  pct = constrain(pct, 0, 100);
  if (outVolts) *outVolts = volts;
  return pct;
}

DateTime getCurrentTime() {
  if (rtcReady) {
    return rtc.now();
  }
  unsigned long s = millis() / 1000;
  return DateTime(2026, 11, 30, 19, 55, s % 60);
}

String formatTimeStr(const DateTime &dt, bool withSeconds) {
  int h = dt.hour();
  String ampm = "";
  if (!use24Hour) {
    ampm = (h >= 12) ? " PM" : " AM";
    h = h % 12;
    if (h == 0) h = 12;
  }
  char buf[16];
  if (withSeconds) {
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d%s", h, dt.minute(), dt.second(), ampm.c_str());
  } else {
    snprintf(buf, sizeof(buf), "%02d:%02d%s", h, dt.minute(), ampm.c_str());
  }
  return String(buf);
}

const char *DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
const char *MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

void pollSerialBle() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.startsWith("BLE:") && bleEnabled) {
      bleConnected = true;
      lastBleMsg = line.substring(4, 22);
      beep(1100, 40);
    }
  }
}

void syncNtpToRtc() {
  wifiStatusText = "CONNECTING";
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 10);
  display.println("Wi-Fi: Connecting...");
  display.println(WIFI_SSID);
  display.display();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 8000) {
    delay(200);
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    wifiStatusText = "ON";
    configTime(gmtOffsetSec, 0, "pool.ntp.org", "time.nist.gov");
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 5000)) {
      if (rtcReady) {
        rtc.adjust(DateTime(
          timeinfo.tm_year + 1900,
          timeinfo.tm_mon + 1,
          timeinfo.tm_mday,
          timeinfo.tm_hour,
          timeinfo.tm_min,
          timeinfo.tm_sec
        ));
      }
      beep(1200, 100);
    }
  } else {
    wifiConnected = false;
    wifiStatusText = "ERR";
    beep(300, 180);
  }
}

// ---------------- Screen Rendering ----------------
void drawHome() {
  DateTime now = getCurrentTime();
  int batt = getBatteryPercent();

  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(10, 6);
  display.print(formatTimeStr(now, false));

  display.setTextSize(1);
  display.setCursor(10, 28);
  display.printf("%s %02d %s", DAYS[now.dayOfTheWeek()], now.day(), MONTHS[now.month() - 1]);

  display.drawLine(0, 39, 127, 39, SSD1306_WHITE);

  display.setCursor(0, 43);
  display.print("Wi-Fi:");
  display.print(wifiConnected ? "ON " : "OFF");
  display.print("  BLE:");
  display.print(bleEnabled ? (bleConnected ? "CONN" : "ON") : "OFF");

  display.setCursor(0, 54);
  display.printf("Battery: %d%%", batt);

  display.drawRect(94, 54, 30, 8, SSD1306_WHITE);
  display.fillRect(124, 56, 2, 4, SSD1306_WHITE);
  int fillW = map(batt, 0, 100, 0, 26);
  display.fillRect(96, 56, fillW, 4, SSD1306_WHITE);
}

void drawMenu() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("=== WATCH MENU ===");

  int startIdx = max(0, menuCursor - 4);
  if (startIdx > MENU_COUNT - 5) startIdx = max(0, MENU_COUNT - 5);

  for (int i = 0; i < 5 && (startIdx + i) < MENU_COUNT; i++) {
    int idx = startIdx + i;
    int y = 13 + i * 10;
    if (idx == menuCursor) {
      display.fillRect(0, y - 1, 128, 10, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }
    display.setCursor(4, y);
    display.print(menuItems[idx]);
  }
  display.setTextColor(SSD1306_WHITE);
}

void drawClock() {
  DateTime now = getCurrentTime();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("CLOCK");
  display.setCursor(82, 0);
  display.print(rtcReady ? "RTC:OK" : "SOFT");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(4, 20);
  display.print(formatTimeStr(now, true));

  display.setTextSize(1);
  display.setCursor(16, 44);
  display.printf("%s %02d %s %04d", DAYS[now.dayOfTheWeek()], now.day(), MONTHS[now.month() - 1], now.year());

  display.setCursor(0, 56);
  display.print("UP/TOUCH: Back");
}

void drawMusic() {
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("MUSIC PLAYER");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 16);
  display.print("Track: ");
  display.println(trackNames[currentTrack]);

  display.setCursor(0, 28);
  display.print("State: ");
  display.println(musicPlaying ? "PLAYING" : "PAUSED");

  for (int i = 0; i < 12; i++) {
    int h = musicPlaying ? random(3, 16) : 2;
    display.fillRect(6 + i * 10, 54 - h, 6, h, SSD1306_WHITE);
  }

  display.setCursor(0, 56);
  display.print("SEL:Play DN:Next UP:Bk");
}

void drawGamesMenu() {
  const char *gItems[] = {"Snake", "Reaction Test", "Digital Dice", "< Back"};
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("=== MINI GAMES ===");
  for (int i = 0; i < 4; i++) {
    int y = 14 + i * 11;
    if (i == gamesCursor) {
      display.fillRect(0, y - 1, 128, 10, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }
    display.setCursor(4, y);
    display.print(gItems[i]);
  }
  display.setTextColor(SSD1306_WHITE);
}

void drawSnake() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.printf("SNAKE S:%d B:%d", snakeScore, snakeBest);
  display.drawRect(0, 8, 128, 56, SSD1306_WHITE);

  if (snakeOver) {
    display.setCursor(30, 26);
    display.print("GAME OVER!");
    display.setCursor(16, 40);
    display.print("SEL:Retry UP:Exit");
    return;
  }

  display.fillRect(food.x * 4, 8 + food.y * 4, 4, 4, SSD1306_WHITE);
  for (int i = 0; i < snakeLen; i++) {
    display.fillRect(snake[i].x * 4, 8 + snake[i].y * 4, 3, 3, SSD1306_WHITE);
  }
}

void drawReaction() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("REACTION TEST");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  if (reactState == R_IDLE) {
    display.setCursor(10, 24);
    display.print("Press SELECT to start");
    if (reactBestMs < 9999) {
      display.setCursor(10, 40);
      display.printf("Best: %ld ms", reactBestMs);
    }
  } else if (reactState == R_WAIT) {
    display.setTextSize(2);
    display.setCursor(22, 26);
    display.print("WAIT...");
  } else if (reactState == R_GO) {
    display.fillRect(10, 18, 108, 30, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
    display.setTextSize(2);
    display.setCursor(44, 25);
    display.print("GO!");
    display.setTextColor(SSD1306_WHITE);
  } else if (reactState == R_RESULT) {
    if (reactTooSoon) {
      display.setCursor(22, 24);
      display.print("TOO SOON!");
    } else {
      display.setTextSize(2);
      display.setCursor(18, 20);
      display.printf("%ld ms", reactLastMs);
      display.setTextSize(1);
      display.setCursor(18, 42);
      display.printf("Best: %ld ms", reactBestMs);
    }
  }
  display.setTextSize(1);
  display.setCursor(0, 56);
  display.print("UP: Back");
}

void drawDice() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("DIGITAL DICE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  int bx = 46, by = 16, bs = 34;
  display.drawRoundRect(bx, by, bs, bs, 5, SSD1306_WHITE);

  auto pip = [&](int px, int py) {
    display.fillCircle(bx + px, by + py, 3, SSD1306_WHITE);
  };
  if (diceValue % 2 == 1) pip(17, 17);
  if (diceValue >= 2) { pip(8, 8); pip(26, 26); }
  if (diceValue >= 4) { pip(26, 8); pip(8, 26); }
  if (diceValue == 6) { pip(8, 17); pip(26, 17); }

  display.setCursor(0, 56);
  display.print("SEL:Roll   UP:Back");
}

void drawBluetooth() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("BLUETOOTH LE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 16);
  display.print("State: ");
  display.println(bleEnabled ? "ON" : "OFF");

  display.setCursor(0, 28);
  display.print("Link:  ");
  display.println(bleEnabled ? (bleConnected ? "Connected" : "Advertising") : "Disabled");

  display.setCursor(0, 40);
  display.print("Msg: ");
  display.println(lastBleMsg);

  display.setCursor(0, 56);
  display.print("SEL:Toggle  UP:Back");
}

void drawWifi() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("WI-FI & NTP");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 16);
  display.print("SSID: ");
  display.println(WIFI_SSID);

  display.setCursor(0, 28);
  display.print("Status: ");
  display.println(wifiStatusText);

  display.setCursor(0, 40);
  display.print("IP: ");
  display.println(wifiConnected ? WiFi.localIP().toString() : "0.0.0.0");

  display.setCursor(0, 56);
  display.print("SEL:Sync   UP:Back");
}

void drawSettings() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("=== SETTINGS ===");

  String items[4] = {
    String("Format: ") + (use24Hour ? "24H" : "12H"),
    String("Sound:  ") + (soundEnabled ? "ON" : "OFF"),
    String("Sleep:  ") + (timeoutOptions[timeoutIdx] == 0 ? "Never" : String(timeoutOptions[timeoutIdx]) + "s"),
    String("< Back")
  };

  for (int i = 0; i < 4; i++) {
    int y = 14 + i * 11;
    if (i == settingsCursor) {
      display.fillRect(0, y - 1, 128, 10, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }
    display.setCursor(4, y);
    display.print(items[i]);
  }
  display.setTextColor(SSD1306_WHITE);
}

void drawBattery() {
  float volts = 0;
  int pct = getBatteryPercent(&volts);

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("BATTERY MONITOR");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.drawRect(24, 18, 76, 22, SSD1306_WHITE);
  display.fillRect(100, 24, 4, 10, SSD1306_WHITE);
  int fillW = map(pct, 0, 100, 0, 70);
  display.fillRect(27, 21, fillW, 16, SSD1306_WHITE);

  display.setCursor(16, 44);
  display.printf("Level: %d%% (%.2fV)", pct, volts);

  display.setCursor(0, 56);
  display.print("UP/TOUCH: Back");
}

// ---------------- Input & Logic Update ----------------
void handleInput() {
  if (screenAsleep) {
    if (buttons[B_UP].pressedEvent || buttons[B_SELECT].pressedEvent ||
        buttons[B_DOWN].pressedEvent || buttons[B_TOUCH].pressedEvent) {
      screenAsleep = false;
      display.ssd1306_command(SSD1306_DISPLAYON);
      beep(900, 40);
    }
    return;
  }

  switch (currentScreen) {
    case SCR_HOME:
      if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        beep(800, 30);
        currentScreen = SCR_MENU;
      } else if (buttons[B_UP].pressedEvent) {
        beep(600, 30);
        currentScreen = SCR_CLOCK;
      }
      break;

    case SCR_MENU:
      if (buttons[B_UP].pressedEvent) {
        menuCursor = (menuCursor - 1 + MENU_COUNT) % MENU_COUNT;
        beep(600, 20);
      } else if (buttons[B_DOWN].pressedEvent) {
        menuCursor = (menuCursor + 1) % MENU_COUNT;
        beep(600, 20);
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        beep(900, 30);
        switch (menuCursor) {
          case 0: currentScreen = SCR_CLOCK; break;
          case 1: currentScreen = SCR_MUSIC; break;
          case 2: currentScreen = SCR_GAMES_MENU; break;
          case 3: currentScreen = SCR_BLUETOOTH; break;
          case 4: currentScreen = SCR_WIFI; break;
          case 5: currentScreen = SCR_SETTINGS; break;
          case 6: currentScreen = SCR_BATTERY; break;
          case 7: currentScreen = SCR_HOME; break;
        }
      }
      break;

    case SCR_CLOCK:
    case SCR_BATTERY:
      if (buttons[B_UP].pressedEvent || buttons[B_TOUCH].pressedEvent || buttons[B_SELECT].pressedEvent) {
        beep(700, 20);
        currentScreen = SCR_MENU;
      }
      break;

    case SCR_MUSIC:
      if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        musicPlaying = !musicPlaying;
        if (!musicPlaying) noTone(BUZZER_PIN);
        else noteStartMs = 0;
      } else if (buttons[B_DOWN].pressedEvent) {
        currentTrack = (currentTrack + 1) % 3;
        currentNote = 0;
        noteStartMs = 0;
        beep(850, 25);
      } else if (buttons[B_UP].pressedEvent) {
        musicPlaying = false;
        noTone(BUZZER_PIN);
        currentScreen = SCR_MENU;
      }
      break;

    case SCR_GAMES_MENU:
      if (buttons[B_UP].pressedEvent) {
        gamesCursor = (gamesCursor - 1 + 4) % 4;
        beep(600, 20);
      } else if (buttons[B_DOWN].pressedEvent) {
        gamesCursor = (gamesCursor + 1) % 4;
        beep(600, 20);
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        beep(900, 30);
        if (gamesCursor == 0) { resetSnake(); currentScreen = SCR_GAME_SNAKE; }
        else if (gamesCursor == 1) { reactState = R_IDLE; currentScreen = SCR_GAME_REACTION; }
        else if (gamesCursor == 2) { diceRolling = false; currentScreen = SCR_GAME_DICE; }
        else currentScreen = SCR_MENU;
      }
      break;

    case SCR_GAME_SNAKE:
      if (snakeOver) {
        if (buttons[B_SELECT].pressedEvent) resetSnake();
        else if (buttons[B_UP].pressedEvent) currentScreen = SCR_GAMES_MENU;
        break;
      }
      if (buttons[B_UP].pressedEvent && snakeDy != 1) { snakeDx = 0; snakeDy = -1; }
      else if (buttons[B_DOWN].pressedEvent && snakeDy != -1) { snakeDx = 0; snakeDy = 1; }
      else if (buttons[B_TOUCH].pressedEvent && snakeDx != 1) { snakeDx = -1; snakeDy = 0; }
      else if (buttons[B_SELECT].pressedEvent && snakeDx != -1) { snakeDx = 1; snakeDy = 0; }

      if (millis() - lastSnakeTick > 160) {
        lastSnakeTick = millis();
        Pt next = {(int8_t)(snake[0].x + snakeDx), (int8_t)(snake[0].y + snakeDy)};
        if (next.x < 0 || next.x >= SNAKE_COLS || next.y < 0 || next.y >= SNAKE_ROWS) {
          snakeOver = true;
          beep(220, 250);
          break;
        }
        for (int i = 0; i < snakeLen; i++) {
          if (snake[i].x == next.x && snake[i].y == next.y) {
            snakeOver = true;
            beep(220, 250);
            break;
          }
        }
        if (snakeOver) break;

        bool ate = (next.x == food.x && next.y == food.y);
        if (ate && snakeLen < 63) snakeLen++;
        for (int i = snakeLen - 1; i > 0; i--) {
          snake[i] = snake[i - 1];
        }
        snake[0] = next;
        if (ate) {
          snakeScore++;
          if (snakeScore > snakeBest) snakeBest = snakeScore;
          beep(1200, 40);
          food = {(int8_t)random(1, SNAKE_COLS - 1), (int8_t)random(1, SNAKE_ROWS - 1)};
        }
      }
      break;

    case SCR_GAME_REACTION:
      if (buttons[B_UP].pressedEvent) {
        currentScreen = SCR_GAMES_MENU;
        break;
      }
      if (reactState == R_IDLE || reactState == R_RESULT) {
        if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
          reactTooSoon = false;
          reactState = R_WAIT;
          reactWaitUntil = millis() + random(1500, 4000);
        }
      } else if (reactState == R_WAIT) {
        if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
          reactTooSoon = true;
          reactState = R_RESULT;
          beep(250, 200);
        } else if (millis() >= reactWaitUntil) {
          reactState = R_GO;
          reactGoTime = millis();
          beep(1500, 80);
        }
      } else if (reactState == R_GO) {
        if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
          reactLastMs = millis() - reactGoTime;
          if (reactLastMs < reactBestMs) reactBestMs = reactLastMs;
          reactState = R_RESULT;
          beep(1000, 50);
        }
      }
      break;

    case SCR_GAME_DICE:
      if (buttons[B_UP].pressedEvent) {
        currentScreen = SCR_GAMES_MENU;
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        diceRolling = true;
        diceRollEnd = millis() + 600;
        beep(700, 40);
      }
      if (diceRolling) {
        diceValue = random(1, 7);
        if (millis() >= diceRollEnd) {
          diceRolling = false;
          beep(1100, 70);
        }
      }
      break;

    case SCR_BLUETOOTH:
      if (buttons[B_UP].pressedEvent) {
        currentScreen = SCR_MENU;
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        bleEnabled = !bleEnabled;
        if (!bleEnabled) bleConnected = false;
        beep(800, 35);
      }
      break;

    case SCR_WIFI:
      if (buttons[B_UP].pressedEvent) {
        currentScreen = SCR_MENU;
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        syncNtpToRtc();
      }
      break;

    case SCR_SETTINGS:
      if (buttons[B_UP].pressedEvent) {
        settingsCursor = (settingsCursor - 1 + 4) % 4;
        beep(600, 20);
      } else if (buttons[B_DOWN].pressedEvent) {
        settingsCursor = (settingsCursor + 1) % 4;
        beep(600, 20);
      } else if (buttons[B_SELECT].pressedEvent || buttons[B_TOUCH].pressedEvent) {
        beep(900, 25);
        if (settingsCursor == 0) use24Hour = !use24Hour;
        else if (settingsCursor == 1) soundEnabled = !soundEnabled;
        else if (settingsCursor == 2) timeoutIdx = (timeoutIdx + 1) % 3;
        else currentScreen = SCR_MENU;
      }
      break;
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(BTN_UP, INPUT_PULLUP);
  pinMode(BTN_SELECT, INPUT_PULLUP);
  pinMode(BTN_DOWN, INPUT_PULLUP);
  pinMode(BTN_TOUCH, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  Wire.begin(I2C_SDA, I2C_SCL);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 init failed!");
    for (;;) delay(100);
  }

  rtcReady = rtc.begin();
  if (rtcReady && !rtc.isrunning()) {
    rtc.adjust(DateTime(2026, 11, 30, 19, 55, 0));
  }

  randomSeed(analogRead(BATT_PIN));
  lastActivityMs = millis();

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(14, 20);
  display.println("ESP32-C3 WATCH");
  display.setCursor(26, 36);
  display.println("Wokwi Edition");
  display.display();
  beep(1000, 80);
  delay(800);
}

void loop() {
  pollButtons();
  pollSerialBle();
  updateMusic();
  handleInput();

  uint16_t toSec = timeoutOptions[timeoutIdx];
  if (!screenAsleep && toSec > 0 && currentScreen == SCR_HOME) {
    if (millis() - lastActivityMs > (unsigned long)toSec * 1000UL) {
      screenAsleep = true;
      display.ssd1306_command(SSD1306_DISPLAYOFF);
    }
  }

  if (!screenAsleep) {
    display.clearDisplay();
    switch (currentScreen) {
      case SCR_HOME:          drawHome(); break;
      case SCR_MENU:          drawMenu(); break;
      case SCR_CLOCK:         drawClock(); break;
      case SCR_MUSIC:         drawMusic(); break;
      case SCR_GAMES_MENU:    drawGamesMenu(); break;
      case SCR_GAME_SNAKE:    drawSnake(); break;
      case SCR_GAME_REACTION: drawReaction(); break;
      case SCR_GAME_DICE:     drawDice(); break;
      case SCR_BLUETOOTH:     drawBluetooth(); break;
      case SCR_WIFI:          drawWifi(); break;
      case SCR_SETTINGS:      drawSettings(); break;
      case SCR_BATTERY:       drawBattery(); break;
    }
    display.display();
  }

  delay(20);
}
