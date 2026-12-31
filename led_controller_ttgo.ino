#include <SPI.h>
#include <TFT_eSPI.h>
#if !defined(ST7789_DRIVER) || TFT_WIDTH != 135
#error "TFT_eSPI is set up for the wrong screen: enable Setup25_TTGO_T_Display.h in User_Setup_Select.h"
#endif
#include <Adafruit_NeoPixel.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// Hardware configuration
constexpr uint8_t LED_PIN = 17;
constexpr uint16_t TNUM_PIXELS = 300;   // change to 600 when you add the second strip
constexpr uint8_t STD_BRIGHTNESS = 255;
int NUM_PIXELS = TNUM_PIXELS;

constexpr uint8_t BTN_MODE = 0;      // built-in button
constexpr uint8_t BTN_TYPE = 35;     // built-in button
constexpr unsigned long REPEAT_MS = 700;  // time between -10 steps while both are held


constexpr uint8_t NUM_COLORS = 11;
constexpr uint8_t NUM_EFFECTS = 76;
constexpr int BT_EFFECT = 75;             // Bluetooth has its own mode
const char* const BT_NAME = "LED_Strip";

int ledStart = 0;   // first LED of the lit range (0 = the first one)

// Effects draw from 0; show() moves the drawing to the chosen start
class RangeStrip : public Adafruit_NeoPixel {
 public:
  using Adafruit_NeoPixel::Adafruit_NeoPixel;
  void show() {
    uint8_t* px = getPixels();
    if (ledStart == 0 || !px) { Adafruit_NeoPixel::show(); return; }
    memmove(px + ledStart * 3, px, NUM_PIXELS * 3);
    memset(px, 0, ledStart * 3);
    Adafruit_NeoPixel::show();
    memmove(px, px + ledStart * 3, NUM_PIXELS * 3);
    memset(px + NUM_PIXELS * 3, 0, (TNUM_PIXELS - NUM_PIXELS) * 3);
  }
};
RangeStrip pixels(TNUM_PIXELS, LED_PIN, NEO_GRB + NEO_KHZ800);
TFT_eSPI tft = TFT_eSPI();   // built-in 240x135 screen
#define SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define RX_UUID      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // app -> board
#define TX_UUID      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"   // board -> app
BLECharacteristic* txChar;
char cmdBuf[24];
volatile bool cmdReady = false;
bool autoMode = false;                   // shuffle effects
unsigned long autoMs = 10000;            // time between shuffles
unsigned long lastAuto = 0;
unsigned long typeDownAt = 0;
bool modeRaw = false, typeRaw = false;          // button debounce
unsigned long modeSince = 0, typeSince = 0;
uint8_t brightness = 255;

class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) {
    if (cmdReady) return;
    strncpy(cmdBuf, c->getValue().c_str(), sizeof(cmdBuf) - 1);
    cmdReady = true;
  }
};
class ServerCallbacks : public BLEServerCallbacks {
  void onDisconnect(BLEServer* server) { BLEDevice::startAdvertising(); }
};

// Button & mode state
bool lastModeDown = false;
bool lastTypeDown = false;
bool bothUsed = false;
unsigned long lastStepTime = 0;

bool isOneColourMode = true;
int colourIndex = -1;
int effectIndex = -1;

// Shared animation state
unsigned long lastPixelTime = 0;
unsigned long lastRainbowTime = 0;
int pixelStep = 0;
int waveStep = 0;
unsigned long waitTime = 0;

// One-colour wipe state
bool wipeActive = false;
uint32_t activeColor = 0;

// Multicolour effect state
uint16_t hue = 0;
uint16_t rainbowHue = 0;
uint8_t randR = 0;
uint8_t randG = 0;
uint8_t randB = 0;
uint8_t btRed = 255;
uint8_t btGreen = 255;
uint8_t btBlue = 255;

int curtin_part = 0;
uint8_t fx[TNUM_PIXELS];      // per-LED brightness or heat for some effects
uint8_t fxHue[TNUM_PIXELS];   // per-LED colour for some effects
int line_part = 0;

// Fixed 9-char labels to cleanly overwrite previous LCD text (stored in flash)
const char COLOR_NAMES[NUM_COLORS][10] PROGMEM = {
  "white    ", "red      ", "green    ", "blue     ",
  "orange   ", "purple   ", "oceanBlue", "emerald  ",
  "cyan     ", "pink     ", "warmAmber"
};

const uint8_t COLOR_RGB[NUM_COLORS][3] PROGMEM = {
  {255, 255, 255}, {255,   0,   0}, {  0, 255,   0}, {  0,   0, 255},
  {255,  80,   0}, {140,   0, 255}, {  0, 100, 255}, {  0, 255,  80},
  {  0, 255, 255}, {255,   0, 128}, {255,  60,  10}
};

const char* const EFFECT_NAMES[NUM_EFFECTS] = {
  "Random", "Random RGB", "Colorful", "Colorful RGB", "Wave", "Wave RGB",
  "Rainbow", "Snake", "Curtains", "Line", "Line mix", "Line parts",
  "Theater", "Rainbow chase", "Scanner", "Comet", "Twinkle", "Sparkle",
  "Fire", "Breathing", "Color wipe", "Police", "Meteor", "Confetti", "Ocean",
  "Fireworks", "Bouncing balls", "Plasma", "Aurora", "Lava", "Heartbeat",
  "Twin comets", "Glitter", "Stacking", "Candy stripes",
  "Pride", "Juggle", "Sinelon", "BPM beat", "Pacifica", "Ripple", "Popcorn",
  "Drip", "Color waves", "Dissolve",
  "Hourglass",
  "Heart rings",
  "DNA helix",
  "Traffic light",
  "Loading bar",
  "Equalizer",
  "Pac-Man",
  "Caterpillar",
  "Pendulum wave",
  "Raindrops",
  "Lighthouse",
  "Sunrise",
  "Tide",
  "Zipper",
  "Dominoes",
  "Binary counter",
  "Radar",
  "Storm clouds",
  "Fireflies",
  "Candles",
  "Black hole",
  "Checkers",
  "Cinema marquee",
  "Snowfall",
  "Volcano",
  "Elevator",
  "Race cars",
  "Tornado",
  "Collision waves",
  "Matrix rain",
  "Bluetooth"
};

// What the screen is currently showing
bool lastShownMode = true;
int lastShownIndex = -2;
int lastShownCount = -1;

// short names used by the shape effects
#define FR(v_) ((v_) - floorf(v_))
#define W(v_) ((sinf(v_) + 1) / 2)
#define R(v_) FR(sinf((v_) * 12.9898f) * 43758.5453f)
#define MOD(v_, m_) (FR((v_) / (float)(m_)) * (m_))

void setup() {
  Serial.begin(9600);
  BLEDevice::init(BT_NAME);
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService* service = server->createService(SERVICE_UUID);
  txChar = service->createCharacteristic(TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  txChar->addDescriptor(new BLE2902());
  service->createCharacteristic(RX_UUID, BLECharacteristic::PROPERTY_WRITE)->setCallbacks(new RxCallbacks());
  service->start();
  BLEDevice::getAdvertising()->addServiceUUID(SERVICE_UUID);
  BLEDevice::startAdvertising();
  brightness = STD_BRIGHTNESS;

  pixels.begin();
  Serial.print(F("LEDs: "));
  Serial.println(pixels.numPixels());
  pixels.setBrightness(STD_BRIGHTNESS);
  pixels.clear();
  pixels.show();

  randomSeed(esp_random());
  randR = random(0, 256);
  randG = random(0, 256);
  randB = random(0, 256);

  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_TYPE, INPUT);   // GPIO 35 has its pull-up on the board

  tft.init();
  tft.setRotation(1);                        // landscape; use 3 to flip it
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Hello", 120, 67, 4);
  Serial.println(F("BOOT_OK"));
  delay(1000);
}

void loop() {
  delay(5);   // simple button debounce

  // ---------- Shuffle ----------
  if (autoMode && !cmdReady && millis() - lastAuto >= autoMs) {
    lastAuto = millis();
    bool inList = effectIndex >= 0 && effectIndex < BT_EFFECT;
    int next = random(inList ? BT_EFFECT - 1 : BT_EFFECT);
    if (inList && next >= effectIndex) next++;   // never the same twice
    snprintf(cmdBuf, sizeof(cmdBuf), "S%d", next);
    cmdReady = true;
  }

  // ---------- Commands from the phone app ----------
  if (cmdReady) {
    char type = cmdBuf[0];
    int value = atoi(cmdBuf + 1);
    int r, g, b;
    bool changed = true;
    if (type == 'C' || type == 'E' || type == 'R') autoMode = false;
    if (type == 'C' && value >= -1 && value < NUM_COLORS) {
      isOneColourMode = true;
      colourIndex = value;
      if (value >= 0) activeColor = pixels.Color(COLOR_RGB[value][0], COLOR_RGB[value][1], COLOR_RGB[value][2]);
    } else if ((type == 'E' || type == 'S') && value >= 0 && value < BT_EFFECT) {
      isOneColourMode = false;
      effectIndex = value;
    } else if (type == 'R' && sscanf(cmdBuf + 1, "%d,%d,%d", &r, &g, &b) == 3) {
      isOneColourMode = false;
      effectIndex = BT_EFFECT;
      btRed = constrain(r, 0, 255);
      btGreen = constrain(g, 0, 255);
      btBlue = constrain(b, 0, 255);
    } else if (type == 'A') {             // A0 = off, A10 = every 10 s
      autoMode = value > 0;
      if (autoMode) autoMs = constrain(value, 3, 120) * 1000UL;
      lastAuto = millis() - autoMs;
      changed = false;
    } else if (type == 'N') {
      NUM_PIXELS = constrain(value, 10, TNUM_PIXELS - ledStart);
    } else if (type == 'W' && sscanf(cmdBuf + 1, "%d,%d", &r, &g) == 2) {   // W from,to
      ledStart = constrain(r - 1, 0, TNUM_PIXELS - 10);
      NUM_PIXELS = constrain(g - ledStart, 10, TNUM_PIXELS - ledStart);
    } else if (type == 'B') {
      brightness = constrain(value, 5, 255);
      pixels.setBrightness(brightness);
    } else {
      changed = false;                      // 'G' = just send the state
    }
    if (changed) {
      pixelStep = 0;
      waveStep = 0;
      curtin_part = 0;
      line_part = 0;
      memset(fx, 0, sizeof(fx));
      lastPixelTime = millis() - 3000;
      pixels.clear();
      wipeActive = false;
      if (isOneColourMode && colourIndex >= 0) pixels.fill(activeColor, 0, NUM_PIXELS);
      pixels.show();
    }
    lastShownCount = -1;                    // refresh screen and app
    cmdReady = false;
  }
  // a button counts only after it has stayed the same for 25 ms
  bool m = digitalRead(BTN_MODE) == LOW;
  bool t = digitalRead(BTN_TYPE) == LOW;
  if (m != modeRaw) { modeRaw = m; modeSince = millis(); }
  if (t != typeRaw) { typeRaw = t; typeSince = millis(); }
  bool modeDown = millis() - modeSince >= 25 ? m : lastModeDown;
  bool typeDown = millis() - typeSince >= 25 ? t : lastTypeDown;

  // Both buttons held: -10 now, then again every REPEAT_MS
  bool stepDown = false;
  if (modeDown && typeDown && (!bothUsed || millis() - lastStepTime >= REPEAT_MS)) {
    stepDown = true;
    bothUsed = true;
    lastStepTime = millis();
  }

  // A single button acts when released, so pressing both doesn't trigger it
  bool modeClicked = !bothUsed && lastModeDown && !modeDown;
  bool typeClicked = !bothUsed && lastTypeDown && !typeDown;
  if (!modeDown && !typeDown) bothUsed = false;
  // Hold only the type button for 1.5 s to turn shuffle on or off
  if (typeDown && !lastTypeDown) typeDownAt = millis();
  if (typeClicked && millis() - typeDownAt >= 1500) {
    typeClicked = false;
    autoMode = !autoMode;
    lastAuto = millis() - autoMs;
    lastShownCount = -1;
  }
  if (modeClicked || typeClicked) autoMode = false;
  lastModeDown = modeDown;
  lastTypeDown = typeDown;

  if (stepDown) {
    if (NUM_PIXELS <= 10) NUM_PIXELS = TNUM_PIXELS - ledStart;
    else NUM_PIXELS -= 10;
    pixelStep = 0;
    waveStep = 0;
    curtin_part = 0;
    line_part = 0;
    memset(fx, 0, sizeof(fx));
    lastPixelTime = millis() - 3000;
    pixels.clear();
    if (isOneColourMode && colourIndex != -1) {
      pixels.fill(activeColor, 0, NUM_PIXELS);  // show the new length at once
    }
    pixels.show();
    wipeActive = false;
  }

  if (modeClicked) {
    // Single colour -> Effects -> Bluetooth -> Single colour
    bool goBluetooth = !isOneColourMode && effectIndex != BT_EFFECT;
    isOneColourMode = !isOneColourMode && effectIndex == BT_EFFECT;
    colourIndex = -1;
    effectIndex = goBluetooth ? BT_EFFECT : -1;
    Serial.println(isOneColourMode ? F("MODE_MONO") : goBluetooth ? F("MODE_BLUETOOTH") : F("MODE_MULTI"));
    btRed = 255;
    btGreen = 255;
    btBlue = 255;
    wipeActive = false;
    pixelStep = 0;
    waveStep = 0;
    curtin_part = 0;
    line_part = 0;
    memset(fx, 0, sizeof(fx));
    lastPixelTime = millis() - 3000;
    pixels.clear();
    pixels.show();
  }

  if (isOneColourMode) {
    if (typeClicked) {
      colourIndex = (colourIndex + 1) % NUM_COLORS;
      activeColor = pixels.Color(
        pgm_read_byte(&COLOR_RGB[colourIndex][0]),
        pgm_read_byte(&COLOR_RGB[colourIndex][1]),
        pgm_read_byte(&COLOR_RGB[colourIndex][2])
      );
      pixelStep = 0;
      wipeActive = true;
      pixels.clear();
      pixels.show();
    }

    if (wipeActive && (millis() - lastPixelTime >= 15)) {
      lastPixelTime = millis();
      if (pixelStep < NUM_PIXELS) {
        pixels.setPixelColor(pixelStep, activeColor);
        pixels.show();
        pixelStep++;
      } else {
        wipeActive = false;
      }
    }
  } else {

    if (typeClicked && effectIndex != BT_EFFECT) {
      effectIndex = (effectIndex + 1) % BT_EFFECT;   // effects 0 to 74
      Serial.print(F("EFFECT_"));
      Serial.println(effectIndex);
      pixelStep = 0;
      waveStep = 0;
      curtin_part = 0;
      line_part = 0;
      memset(fx, 0, sizeof(fx));
      lastPixelTime = millis() - 3000;
      pixels.clear();
      pixels.show();
    }

    switch (effectIndex) {
      case 0: { // Random HSV per pixel
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          hue = random(0, 65536);
          if (pixelStep < NUM_PIXELS) {
            pixels.setPixelColor(pixelStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            pixels.show();
            pixelStep++;
          } else {
            pixelStep = 0;
          }
        }
        break;
      }

      case 1: { // Random RGB per pixel
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          randR = random(0, 256);
          randG = random(0, 256);
          randB = random(0, 256);
          if (pixelStep < NUM_PIXELS) {
            pixels.setPixelColor(pixelStep, randR, randG, randB);
            pixels.show();
            pixelStep++;
          } else {
            pixelStep = 0;
          }
        }
        break;
      }

      case 2: { // Solid random HSV every 3s
        if (millis() - lastPixelTime >= 3000) {
          lastPixelTime = millis();
          hue = random(0, 65536);
          uint32_t solidColor = pixels.gamma32(pixels.ColorHSV(hue, 255, 255));
          for (int j = 0; j < NUM_PIXELS; j++) {
            pixels.setPixelColor(j, solidColor);
          }
          pixels.show();
        }
        break;
      }

      case 3: { // Solid random RGB every 3s
        if (millis() - lastPixelTime >= 3000) {
          lastPixelTime = millis();
          randR = random(0, 256);
          randG = random(0, 256);
          randB = random(0, 256);
          uint32_t solidColor = pixels.Color(randR, randG, randB);
          for (int j = 0; j < NUM_PIXELS; j++) {
            pixels.setPixelColor(j, solidColor);
          }
          pixels.show();
        }
        break;
      }

      case 4: { // Wave with random HSV per sweep
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          if (waveStep < NUM_PIXELS) {
            pixels.setPixelColor(waveStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            pixels.show();
            waveStep++;
          } else {
            waveStep = 0;
            hue = random(0, 65536);
          }
        }
        break;
      }

      case 5: { // Wave with random RGB per sweep
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          if (waveStep < NUM_PIXELS) {
            pixels.setPixelColor(waveStep, randR, randG, randB);
            pixels.show();
            waveStep++;
          } else {
            waveStep = 0;
            randR = random(0, 256);
            randG = random(0, 256);
            randB = random(0, 256);
          }
        }
        break;
      }

      case 6: { // Scrolling rainbow
        if (millis() - lastRainbowTime >= 20) {
          lastRainbowTime = millis();
          for (int idx = 0; idx < NUM_PIXELS; idx++) {
            uint16_t pixelHue = rainbowHue + ((uint32_t)idx * 65536UL / NUM_PIXELS);
            pixels.setPixelColor(idx, pixels.gamma32(pixels.ColorHSV(pixelHue, 255, 255)));
          }
          pixels.show();

          rainbowHue += 256;
        }
        break;
      }

      case 7: { // Snake with random HSV per pass

        const int SNAKE_LEN = max(1, NUM_PIXELS / 10);
        const int MAX_STEP = NUM_PIXELS + SNAKE_LEN - 1;

        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          pixels.clear();

          int head = waveStep;
          int tail = (head >= SNAKE_LEN) ? (head - SNAKE_LEN + 1) : 0;
          for (int i = tail; i <= head; i++) {
            if (i >= 0 && i < NUM_PIXELS) {
              pixels.setPixelColor(i, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            }
          }
          pixels.show();
          waveStep++;
          if (waveStep > MAX_STEP) {
            waveStep = 0;
            hue = random(0, 65536);
          }
        }
        break;
      }

      case 8: { // Moving from both sides
        int half = NUM_PIXELS / 2;
        if (curtin_part == 0) {
          waveStep = 0;
          hue = random(0, 65536);
          pixels.clear();
          curtin_part = 1;
        }
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          if (curtin_part == 1) {
            uint32_t c = pixels.gamma32(pixels.ColorHSV(hue, 255, 255));
            for (int i = 0; i <= waveStep && i < NUM_PIXELS; i++) {
              pixels.setPixelColor(i, c);
              pixels.setPixelColor(NUM_PIXELS - 1 - i, c);
            }
            pixels.show();
            if (waveStep + 1 >= half) {
              curtin_part = 2;
              waitTime = millis();
            } else {
              waveStep++;
            }
          } else if (curtin_part == 2) {
            if (millis() - waitTime >= (unsigned long)NUM_PIXELS * 5) {
              curtin_part = 3;
            }
          } else if (curtin_part == 3) {
            for (int i = half; i >= waveStep; i--) {
              if (i >= 0 && i < NUM_PIXELS) {
                pixels.setPixelColor(i, 0, 0, 0);
                pixels.setPixelColor(NUM_PIXELS - 1 - i, 0, 0, 0);
              }
            }
            pixels.show();
            if (waveStep <= 0) {
              curtin_part = 0;
            } else {
              waveStep--;
            }
          }
        }
        break;
      }

      case 9: { // Line
        if (line_part == 0) {
          waveStep = 0;
          hue = random(0, 65536);
          pixels.clear();
          pixels.show();
          line_part = 1;
        }
        if (millis() - lastPixelTime >= 7) {
          lastPixelTime = millis();
          if (line_part == 1) {
            pixels.setPixelColor(waveStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            pixels.show();
            waveStep++;
            if (waveStep >= NUM_PIXELS) {
              waveStep = NUM_PIXELS - 1;
              line_part = 2;
              waitTime = millis();
            }
          } else if (line_part == 2) {
            if (millis() - waitTime >= (unsigned long)NUM_PIXELS * 5) {
              line_part = 3;
            }
          } else if (line_part == 3) {
            pixels.setPixelColor(waveStep, 0, 0, 0);
            pixels.show();
            waveStep--;
            if (waveStep < 0) {
              waveStep = 0;
              line_part = 0;
            }
          }
        }
        break;
      }

      case 10: { // Line mix
        if (line_part == 0) {
          waveStep = 0;
          hue = random(0, 65536);
          line_part = 1;
        }
        if (millis() - lastPixelTime >= 7) {
          lastPixelTime = millis();
          if (line_part == 1) {
            pixels.setPixelColor(waveStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            pixels.show();
            waveStep++;
            if (waveStep >= NUM_PIXELS) {
              waveStep = NUM_PIXELS - 1;
              line_part = 2;
              waitTime = millis();
            }
          } else if (line_part == 2) {
            if (millis() - waitTime >= 1000) {
              line_part = 3;
            }
          } else if (line_part == 3) {
            waveStep = NUM_PIXELS - 1;
            hue = random(0, 65536);
            line_part = 4;
          } else if (line_part == 4) {
            pixels.setPixelColor(waveStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
            pixels.show();
            waveStep--;
            if (waveStep < 0) {
              waveStep = 0;
              line_part = 5;
              waitTime = millis();
            }
          } else if (line_part == 5) {
            if (millis() - waitTime >= 1000) {
              line_part = 0;
            }
          }
        }
        break;
      }

      case 11: { // Line parts (segmented HSV sweep)
        if (millis() - lastPixelTime >= 7) {
          lastPixelTime = millis();
          if (waveStep >= NUM_PIXELS || waveStep < 0) {
            waveStep = 0;
          }
          if (waveStep % 10 == 0) {
            hue = random(0, 65536);
          }
          pixels.setPixelColor(waveStep, pixels.gamma32(pixels.ColorHSV(hue, 255, 255)));
          pixels.show();
          waveStep++;
        }
        break;
      }

      case 12: { // Theater chase
        if (millis() - lastPixelTime >= 80) {
          lastPixelTime = millis();
          pixels.clear();
          for (int i = waveStep % 3; i < NUM_PIXELS; i += 3) {
            pixels.setPixelColor(i, pixels.ColorHSV(hue));
          }
          waveStep++;
          hue += 256;
          pixels.show();
        }
        break;
      }

      case 13: { // Rainbow theater chase
        if (millis() - lastPixelTime >= 80) {
          lastPixelTime = millis();
          pixels.clear();
          for (int i = waveStep % 3; i < NUM_PIXELS; i += 3) {
            pixels.setPixelColor(i, pixels.ColorHSV((uint32_t)i * 65536UL / NUM_PIXELS + hue));
          }
          waveStep++;
          hue += 512;
          pixels.show();
        }
        break;
      }

      case 14: { // Scanner: a bar bouncing end to end
        if (millis() - lastPixelTime >= 10) {
          lastPixelTime = millis();
          int span = NUM_PIXELS - 1;
          int pos = waveStep % (2 * span);
          if (pos > span) pos = 2 * span - pos;
          pixels.clear();
          for (int i = -4; i <= 4; i++) {
            if (pos + i >= 0 && pos + i < NUM_PIXELS) {
              pixels.setPixelColor(pos + i, 255 - abs(i) * 55, 0, 0);
            }
          }
          waveStep += 3;
          pixels.show();
        }
        break;
      }

      case 15: { // Comet with a fading tail
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          int head = waveStep % NUM_PIXELS;
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 7 / 8;
          fx[head] = 255;
          if (head == 0) hue = random(0, 65536);
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV(hue, 255, fx[i]));
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 16: { // Twinkle: coloured stars fading out
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] > 8 ? fx[i] - 8 : 0;
          for (int k = 0; k <= NUM_PIXELS / 100; k++) {
            int p = random(NUM_PIXELS);
            fx[p] = 255;
            fxHue[p] = random(256);
          }
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV(fxHue[i] * 256, 255, fx[i]));
          }
          pixels.show();
        }
        break;
      }

      case 17: { // Sparkle: white glints on blue
        if (millis() - lastPixelTime >= 40) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, 0, 0, 40);
          for (int k = 0; k <= NUM_PIXELS / 60; k++) {
            pixels.setPixelColor(random(NUM_PIXELS), 255, 255, 255);
          }
          pixels.show();
        }
        break;
      }

      case 18: { // Fire
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {       // cool down
            int cooled = fx[i] - random(0, 8);
            fx[i] = cooled > 0 ? cooled : 0;
          }
          for (int i = NUM_PIXELS - 1; i >= 2; i--) {  // heat rises
            fx[i] = (fx[i - 1] + fx[i - 2] * 2) / 3;
          }
          if (random(255) < 120) {                     // new spark at the start
            int p = random(7);
            fx[p] = min(255, fx[p] + (int)random(160, 255));
          }
          for (int i = 0; i < NUM_PIXELS; i++) {
            uint8_t h = fx[i];
            if (h > 170)     pixels.setPixelColor(i, 255, 255, (h - 170) * 3);
            else if (h > 85) pixels.setPixelColor(i, 255, (h - 85) * 3, 0);
            else             pixels.setPixelColor(i, h * 3, 0, 0);
          }
          pixels.show();
        }
        break;
      }

      case 19: { // Breathing
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          int v = waveStep % 512;
          if (v > 255) v = 511 - v;
          if (waveStep % 512 == 0) hue = random(0, 65536);
          pixels.fill(pixels.ColorHSV(hue, 255, pixels.gamma8(v)), 0, NUM_PIXELS);
          waveStep += 2;
          pixels.show();
        }
        break;
      }

      case 20: { // Colour wipe over the previous colour
        if (millis() - lastPixelTime >= 10) {
          lastPixelTime = millis();
          if (waveStep >= NUM_PIXELS) waveStep = 0;
          if (waveStep == 0) hue += 11000;
          pixels.setPixelColor(waveStep, pixels.ColorHSV(hue));
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 21: { // Police: red and blue halves
        if (millis() - lastPixelTime >= 400) {
          lastPixelTime = millis();
          bool swap = waveStep % 2;
          int half = NUM_PIXELS / 2;
          pixels.fill(swap ? pixels.Color(0, 0, 255) : pixels.Color(255, 0, 0), 0, half);
          pixels.fill(swap ? pixels.Color(255, 0, 0) : pixels.Color(0, 0, 255), half, NUM_PIXELS - half);
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 22: { // Meteor with a crumbling trail
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          int head = waveStep % (NUM_PIXELS + 40);
          for (int i = 0; i < NUM_PIXELS; i++) {
            if (random(10) > 5) fx[i] = fx[i] * 3 / 4;
          }
          for (int i = 0; i < 6; i++) {
            if (head - i >= 0 && head - i < NUM_PIXELS) fx[head - i] = 255;
          }
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, fx[i], fx[i] * 3 / 4, fx[i] / 2);
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 23: { // Confetti
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 9 / 10;
          int p = random(NUM_PIXELS);
          fx[p] = 255;
          fxHue[p] = (hue >> 8) + random(64);
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV(fxHue[i] * 256, 200, fx[i]));
          }
          hue += 128;
          pixels.show();
        }
        break;
      }

      case 24: { // Ocean waves
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            uint8_t a = pixels.sine8(i * 4 + waveStep);
            uint8_t b = pixels.sine8(i * 7 - waveStep * 2);
            pixels.setPixelColor(i, 0, a / 3, 60 + b * 3 / 4);
          }
          waveStep += 2;
          pixels.show();
        }
        break;
      }

      case 25: { // Fireworks
        if (millis() - lastPixelTime >= 25) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 9 / 10;
          if (random(10) == 0) {
            int c = random(NUM_PIXELS);
            uint8_t col = random(256);
            for (int i = c - 8; i <= c + 8; i++) {
              if (i >= 0 && i < NUM_PIXELS) {
                fx[i] = 255 - abs(i - c) * 25;
                fxHue[i] = col;
              }
            }
          }
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV(fxHue[i] * 256, 255, fx[i]));
          }
          pixels.show();
        }
        break;
      }

      case 26: { // Bouncing balls
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          pixels.clear();
          for (int b = 0; b < 3; b++) {
            float height = fabs(sin(millis() / (500.0 + b * 130)));
            int pos = height * (NUM_PIXELS - 1);
            for (int i = pos - 2; i <= pos + 2; i++) {
              if (i >= 0 && i < NUM_PIXELS) pixels.setPixelColor(i, pixels.ColorHSV(b * 21845));
            }
          }
          pixels.show();
        }
        break;
      }

      case 27: { // Plasma
        if (millis() - lastPixelTime >= 25) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            int v = pixels.sine8(i * 5 + waveStep) + pixels.sine8(i * 3 - waveStep * 2);
            pixels.setPixelColor(i, pixels.ColorHSV(v * 128));
          }
          waveStep += 3;
          pixels.show();
        }
        break;
      }

      case 28: { // Aurora
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            uint8_t glow = pixels.gamma8(pixels.sine8(i * 3 + waveStep));
            uint16_t col = 21000 + pixels.sine8(i * 2 - waveStep) * 100;
            pixels.setPixelColor(i, pixels.ColorHSV(col, 255, glow));
          }
          waveStep += 2;
          pixels.show();
        }
        break;
      }

      case 29: { // Lava
        if (millis() - lastPixelTime >= 40) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            int v = (pixels.sine8(i * 4 + waveStep) + pixels.sine8(i * 9 - waveStep)) / 2;
            pixels.setPixelColor(i, 80 + v * 175 / 255, v * v / 800, 0);
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 30: { // Heartbeat: two quick beats then a pause
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          int t = millis() % 1200;
          int v = 0;
          if (t < 200)                  v = 255 - abs(t - 100) * 2;
          else if (t > 250 && t < 450)  v = 255 - abs(t - 350) * 2;
          pixels.fill(pixels.Color(v, 0, 0), 0, NUM_PIXELS);
          pixels.show();
        }
        break;
      }

      case 31: { // Twin comets crossing
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          int head = waveStep % NUM_PIXELS;
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 7 / 8;
          fx[head] = 255;
          for (int i = 0; i < NUM_PIXELS; i++) {
            int j = NUM_PIXELS - 1 - i;
            pixels.setPixelColor(i, 0, fx[j], fx[i]);
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 32: { // Rainbow with glitter
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV((uint32_t)i * 65536UL / NUM_PIXELS + hue));
          }
          for (int k = 0; k <= NUM_PIXELS / 100; k++) {
            pixels.setPixelColor(random(NUM_PIXELS), 255, 255, 255);
          }
          hue += 300;
          pixels.show();
        }
        break;
      }

      case 33: { // Stacking blocks
        if (millis() - lastPixelTime >= 10) {
          lastPixelTime = millis();
          if (pixelStep >= NUM_PIXELS) { pixelStep = 0; waveStep = 0; }
          if (waveStep == 0) { hue += 9000; }
          int stop = NUM_PIXELS - pixelStep;            // first LED already stacked
          pixels.fill(0, 0, stop);
          for (int i = waveStep; i < waveStep + 10 && i < stop; i++) {
            pixels.setPixelColor(i, pixels.ColorHSV(hue));
          }
          if (waveStep + 10 >= stop) {                  // block landed
            pixelStep += 10;
            waveStep = 0;
          } else {
            waveStep += 5;
          }
          pixels.show();
        }
        break;
      }

      case 34: { // Candy stripes
        if (millis() - lastPixelTime >= 60) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            bool red = ((i + waveStep) / 6) % 2;
            pixels.setPixelColor(i, 255, red ? 0 : 255, red ? 0 : 255);
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 35: { // Pride
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            uint8_t v = pixels.sine8(i * 9 - waveStep * 4);
            pixels.setPixelColor(i, pixels.ColorHSV(i * 180 + waveStep * 250, 230, 60 + v * 3 / 4));
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 36: { // Juggle: 8 dots weaving
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 4 / 5;
          for (int d = 0; d < 8; d++) {
            int p = pixels.sine8(millis() * (d + 7) / 128) * (NUM_PIXELS - 1) / 255;
            fx[p] = 255;
            fxHue[p] = d * 32;
          }
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, pixels.ColorHSV(fxHue[i] * 256, 220, fx[i]));
          pixels.show();
        }
        break;
      }

      case 37: { // Sinelon: sweeping dot with trail
        if (millis() - lastPixelTime >= 10) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 9 / 10;
          float a = (sin(millis() / 1200.0) + 1) / 2;
          fx[(int)(a * (NUM_PIXELS - 1))] = 255;
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, pixels.ColorHSV(millis() * 10, 255, fx[i]));
          pixels.show();
        }
        break;
      }

      case 38: { // BPM beat stripes
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          uint8_t beat = 40 + pixels.sine8(millis() / 4) * 215 / 255;
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, pixels.ColorHSV((i / 8) * 8000 + millis() * 8, 255, (i % 16 < 8) ? beat : beat / 4));
          pixels.show();
        }
        break;
      }

      case 39: { // Pacifica: calm sea
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            int a = pixels.sine8(i * 3 + waveStep), b = pixels.sine8(i * 5 - waveStep * 2);
            int foam = max(0, a + b - 400);
            pixels.setPixelColor(i, foam, 20 + b / 4 + foam, 50 + a / 2);
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 40: { // Ripple
        if (millis() - lastPixelTime >= 25) {
          lastPixelTime = millis();
          if (waveStep > 40) { waveStep = 0; pixelStep = random(NUM_PIXELS); hue = random(0, 65536); }
          pixels.clear();
          for (int side = -1; side <= 1; side += 2) {
            int p = pixelStep + side * waveStep;
            if (p >= 0 && p < NUM_PIXELS) pixels.setPixelColor(p, pixels.ColorHSV(hue, 255, 255 - waveStep * 6));
          }
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 41: { // Popcorn
        if (millis() - lastPixelTime >= 30) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 3 / 4;
          if (random(6) == 0) {
            int p = random(NUM_PIXELS);
            fx[p] = 255;
            fxHue[p] = random(256);
          }
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, pixels.ColorHSV(fxHue[i] * 256, 180, fx[i]));
          pixels.show();
        }
        break;
      }

      case 42: { // Drip
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          int t = waveStep % 90;
          int p = (long)t * t * (NUM_PIXELS - 1) / (89 * 89);
          for (int i = 0; i < NUM_PIXELS; i++) fx[i] = fx[i] * 3 / 4;
          fx[p] = 255;
          for (int i = 0; i < NUM_PIXELS; i++) pixels.setPixelColor(i, 0, fx[i] / 3, fx[i]);
          waveStep++;
          pixels.show();
        }
        break;
      }

      case 43: { // Color waves
        if (millis() - lastPixelTime >= 20) {
          lastPixelTime = millis();
          for (int i = 0; i < NUM_PIXELS; i++) {
            uint16_t col = hue + pixels.sine8(i * 2 + waveStep) * 130;
            pixels.setPixelColor(i, pixels.ColorHSV(col, 255, 80 + pixels.sine8(i * 6 - waveStep * 3) * 175 / 255));
          }
          waveStep++;
          hue += 60;
          pixels.show();
        }
        break;
      }

      case 44: { // Dissolve into a new colour
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          if (waveStep == 0) hue += 13000;
          for (int k = 0; k < NUM_PIXELS / 60 + 1; k++) pixels.setPixelColor(random(NUM_PIXELS), pixels.ColorHSV(hue));
          waveStep = (waveStep + 1) % 300;
          pixels.show();
        }
        break;
      }

      case 45 ... 74: { // Shape effects: each sets hue h, saturation s, brightness v
        if (millis() - lastPixelTime >= 25) {
          lastPixelTime = millis();
          float t = (millis() % 3600000UL) / 1000.0f;
          float n = NUM_PIXELS;
          for (int i = 0; i < NUM_PIXELS; i++) {
            float x = i, p = i / n;
            float a = 0, b = 0, c = 0, h = 0, s = 1, v = 0;
            switch (effectIndex) {
            case 45: { a=FR(t/9); v=(p<.5f*(1-a) || p>1-.5f*a || (fabsf(p-.5f-FR(t*2)*(.5f-.5f*a))<.008f && p>.5f))?1:0; h=.11f; break; }   // Hourglass
            case 46: { a=fabsf(p-.5f); v=powf(FR(t*1.2f-a*5),4); h=.97f; break; }   // Heart rings
            case 47: { a=W(p*30+t*4); b=MOD(x,2); v=b<1?a*a:(1-a)*(1-a); h=b<1?.55f:.85f; break; }   // DNA helix
            case 48: { a=MOD(t,9); b=floorf(p*3); v=((a<4&&b==0)||(a>=4&&a<5&&b==1)||(a>=5&&b==2))?1:0; h=b==0?0:b==1?.12f:.33f; break; }   // Traffic light
            case 49: { a=floorf(FR(t/8)*20)/20; v=p<a?1:(p<a+.05f?W(t*8):0); h=.55f; s=p<a-.01f?1:.3f; break; }   // Loading bar
            case 50: { a=floorf(p*12); b=FR(p*12); c=W(t*(3+R(a)*4)+a)*.7f+W(t*7+a*2)*.3f; v=(b<c && b<.92f)?1:0; h=.33f-b*.33f; break; }   // Equalizer
            case 51: { a=FR(t/6); b=a-p; h=.15f; v=(b>=0&&b<.03f)?1:0; if(b>.08f&&b<.11f){v=1;h=0;} if(b<0&&MOD(x,8)<1){v=.35f;s=0;} break; }   // Pac-Man
            case 52: { a=FR(t/10); b=MOD(a-p,1); c=.02f+.012f*W(t*6); v=(b<c*8 && FR(b/c)<.6f)?1:0; h=.25f+floorf(b/c)*.02f; break; }   // Caterpillar
            case 53: { a=floorf(p*12); b=.5f+.45f*sinf(t*(2+a*.15f)); v=fmaxf(0,1-fabsf(FR(p*12)-b)*9); h=a/12; break; }   // Pendulum wave
            case 54: { for(int k=0;k<5;k++){a=t*.8f+k*.2f; b=FR(a); c=R(floorf(a)+k*17); if(fabsf(fabsf(p-c)-b*.15f)<.006f) v=fmaxf(v,1-b);} h=.58f; break; }   // Raindrops
            case 55: { a=fabsf(p-FR(t/4)); a=fminf(a,1-a); v=fmaxf(0,1-a*7); v=v*v; h=.13f; s=.35f; break; }   // Lighthouse
            case 56: { a=FR(t/30); v=fmaxf(0,fminf(1,(a*1.6f-p)*3)); h=.02f+v*.11f; s=1-a*.5f; break; }   // Sunrise
            case 57: { a=.15f+.7f*W(t*.7f)+.03f*sinf(p*60+t*5); v=p<a?.25f+p:0; h=.58f; if(fabsf(p-a)<.012f){v=1;s=0;} break; }   // Tide
            case 58: { a=W(t*.9f)*.5f; b=MOD(x,6)<3?0:1; v=(p<a||p>1-a)?1:(fabsf(p-.5f)<.5f-a && b==0?.06f:0); h=b==0?.0f:.6f; if(fabsf(p-a)<.008f||fabsf(p-1+a)<.008f){v=1;s=0;} break; }   // Zipper
            case 59: { a=FR(t/5); b=floorf(t/5); c=floorf(p*40)/40; v=1; h=(c<a?b+1:b)*.31f; break; }   // Dominoes
            case 60: { a=floorf(MOD(x,64)/8); b=floorf(t*4); c=MOD(x,8); v=(c<6 && MOD(floorf(b/powf(2,a)),2)>=1)?1:.04f; h=a*.12f; break; }   // Binary counter
            case 61: { a=W(t*1.5f); b=fabsf(p-a); v=fmaxf(0,1-b*12); h=.35f; for(int k=1;k<4;k++){c=R(k*7); if(fabsf(p-c)<.008f){h=0; v=fmaxf(.1f,1-b*2);}} break; }   // Radar
            case 62: { a=W(p*14+t*.6f)*W(p*31-t*.9f); b=floorf(t*.7f); c=fabsf(p-R(b)); v=.08f+a*.25f+fmaxf(0,.12f-c)*7*sinf(FR(t*.7f)*3.14159f); h=.62f; s=.7f-fmaxf(0,.1f-c)*6; break; }   // Storm clouds
            case 63: { for(int k=0;k<12;k++){a=R(k)+sinf(t*.3f+k*2)*.08f; b=W(t*(1+R(k+40))+k); if(fabsf(p-a)<.008f) v=fmaxf(v,b*b);} h=.21f; break; }   // Fireflies
            case 64: { a=floorf(x/10); b=fabsf(MOD(x,10)-4.5f); c=.7f+.3f*sinf(t*11+R(a)*40)*sinf(t*7+a); v=fmaxf(0,c-b*.2f); h=.07f; break; }   // Candles
            case 65: { a=fabsf(p-.5f)*2; b=FR(a*4+t*t*0+t*1.5f/(a+.35f)*.4f); v=b<.15f?a:0; h=.75f-a*.2f; break; }   // Black hole
            case 66: { a=W(t*2); b=MOD(floorf(x/10),2); v=b<1?a:1-a; h=b<1?.5f:.92f; break; }   // Checkers
            case 67: { a=p<.5f?1:-1; v=MOD(x+a*floorf(t*8),5)<2?1:0; h=.12f; s=.6f; break; }   // Cinema marquee
            case 68: { for(int k=0;k<14;k++){a=FR(R(k)-t*(.03f+R(k+9)*.05f)); if(fabsf(p-a)<.004f) v=1;} h=.62f; s=v>0?0:1; v=fmaxf(v,.07f); break; }   // Snowfall
            case 69: { a=fabsf(p-.5f)*2; b=FR(t*.6f); c=R(floorf(x/4)+floorf(t*.6f)); v=(a<b && c>a*.8f)?1-b*.6f:0; h=.01f+(1-a)*.1f; break; }   // Volcano
            case 70: { b=floorf(t/3); c=fminf(1,FR(t/3)*1.6f); a=R(b-1)+(R(b)-R(b-1))*c*c*(3-2*c); v=fabsf(p-a*.92f-.04f)<.035f?1:(MOD(x,30)<1?.3f:0); h=.5f; break; }   // Elevator
            case 71: { for(int k=0;k<4;k++){a=FR(t*(.11f+k*.037f)+sinf(t+k)*.02f); b=MOD(a-p,1); if(b<.04f){h=k*.27f; v=1-b*22;}} break; }   // Race cars
            case 72: { v=powf(W(p*p*120-t*9),3); h=.5f+p*.2f; s=1-p*.7f; break; }   // Tornado
            case 73: { a=W(p*40-t*6); b=W((1-p)*40-t*6.7f); v=powf((a+b)/2,3); h=.7f+(a-b)*.25f; break; }   // Collision waves
            case 74: { for(int k=0;k<7;k++){a=FR(t*(.15f+R(k)*.25f)+R(k+20)); b=a-p; if(b>=0&&b<.1f){v=fmaxf(v,1-b*10); s=b<.006f?0:1;}} h=.33f; break; }   // Matrix rain
            }
            s = constrain(s, 0, 1);
            v = constrain(v, 0, 1);
            pixels.setPixelColor(i, pixels.ColorHSV((uint16_t)(FR(h) * 65535), s * 255, v * v * 255));
          }
          pixels.show();
        }
        break;
      }

      case BT_EFFECT: { // Bluetooth RGB wipe (starts at white 255, 255, 255)
        if (millis() - lastPixelTime >= 15) {
          lastPixelTime = millis();
          if (waveStep < NUM_PIXELS) {
            pixels.setPixelColor(waveStep, btRed, btGreen, btBlue);
            pixels.show();
            waveStep++;
          } else {
            waveStep = 0;
          }
        }
        break;
      }
    }
  }

  // ---------- Screen: redraw only when something changes ----------
  int shownIndex = isOneColourMode ? colourIndex : effectIndex;
  if (isOneColourMode != lastShownMode || shownIndex != lastShownIndex || NUM_PIXELS != lastShownCount) {
    lastShownMode = isOneColourMode;
    lastShownIndex = shownIndex;
    lastShownCount = NUM_PIXELS;

    char state[32];   // S,single-colour?,index,LEDs,brightness,max,shuffle
    snprintf(state, sizeof(state), "S,%d,%d,%d,%d,%d,%d", isOneColourMode, shownIndex, NUM_PIXELS, brightness, TNUM_PIXELS, autoMode);
    txChar->setValue((uint8_t*)state, strlen(state));
    txChar->notify();
    delay(10);
    snprintf(state, sizeof(state), "W,%d", ledStart + 1);   // where the range starts
    txChar->setValue((uint8_t*)state, strlen(state));
    txChar->notify();

    bool btScreen = !isOneColourMode && effectIndex == BT_EFFECT;
    uint16_t barColor = btScreen ? TFT_BLUE : isOneColourMode ? TFT_NAVY : TFT_PURPLE;
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(0, 0, 240, 34, barColor);
    tft.setTextDatum(MC_DATUM);              // text is centred on x, y
    tft.setTextColor(TFT_WHITE, barColor);
    tft.drawString(btScreen ? "Bluetooth" : autoMode ? "SHUFFLE" : isOneColourMode ? "SINGLE COLOR" : "EFFECTS", 120, 18, 4);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    if (btScreen) {
      tft.drawString(BT_NAME, 120, 66, 4);     // name to pair with
    } else if (shownIndex == -1) {
      tft.drawString("OFF", 120, 66, 4);
    } else if (isOneColourMode) {
      tft.fillRoundRect(14, 50, 32, 32, 6, tft.color565(
        pgm_read_byte(&COLOR_RGB[colourIndex][0]),
        pgm_read_byte(&COLOR_RGB[colourIndex][1]),
        pgm_read_byte(&COLOR_RGB[colourIndex][2])));
      tft.drawString(COLOR_NAMES[colourIndex], 144, 66, 4);
    } else {
      tft.drawString(EFFECT_NAMES[effectIndex], 120, 66, 4);
    }

    tft.drawString("LEDs " + String(ledStart + 1) + " - " + String(ledStart + NUM_PIXELS), 120, 103, 4);
    tft.drawRect(10, 120, 220, 10, TFT_DARKGREY);
    tft.fillRect(12 + (long)216 * ledStart / TNUM_PIXELS, 122, (long)216 * NUM_PIXELS / TNUM_PIXELS, 6, TFT_GREEN);
  }
}
