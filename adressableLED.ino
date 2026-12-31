#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_NeoPixel.h>
#include <SoftwareSerial.h>

// Hardware configuration
constexpr uint8_t LED_PIN = 5;
constexpr uint16_t TNUM_PIXELS = 300;
constexpr uint8_t STD_BRIGHTNESS = 255;
int NUM_PIXELS = TNUM_PIXELS;

constexpr uint8_t BTN_MODE = 2;
constexpr uint8_t BTN_NOLED = 4;
constexpr uint8_t BTN_TYPE = 3;

constexpr uint8_t BT_RX = 10;
constexpr uint8_t BT_TX = 11;

constexpr uint8_t NUM_COLORS = 11;
constexpr uint8_t NUM_EFFECTS = 13;

Adafruit_NeoPixel pixels(TNUM_PIXELS, LED_PIN, NEO_GRB + NEO_KHZ800);
LiquidCrystal_I2C lcd(0x27, 16, 2);
SoftwareSerial bt(BT_RX, BT_TX);

// Button & mode state
bool lastModeBtn = HIGH;
bool lastNumLedBtn = HIGH;
bool lastTypeBtn = HIGH;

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

void setup() {
  Serial.begin(9600);
  bt.begin(9600);
  bt.setTimeout(50);
  Wire.begin();

  pixels.begin();
  Serial.print(F("LEDs: "));
  Serial.println(pixels.numPixels());
  pixels.setBrightness(STD_BRIGHTNESS);
  pixels.clear();
  pixels.show();

  randomSeed(analogRead(A0));
  randR = random(0, 256);
  randG = random(0, 256);
  randB = random(0, 256);

  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_NOLED, INPUT_PULLUP);
  pinMode(BTN_TYPE, INPUT_PULLUP);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print(F("Hello"));
  Serial.println(F("BOOT_OK"));
  delay(1000);
  lcd.clear();
}

void loop() {
  bool NoLedBtn = digitalRead(BTN_NOLED);
  if (lastNumLedBtn == HIGH && NoLedBtn == LOW) {
    if (NUM_PIXELS <= 10) NUM_PIXELS = TNUM_PIXELS;
    else NUM_PIXELS -= 10;
    pixelStep = 0;
    waveStep = 0;
    curtin_part = 0;
    line_part = 0;
    lastPixelTime = millis() - 3000;
    pixels.clear();
    pixels.show();
    wipeActive = (colourIndex != -1);
    lcd.clear();
  }
  lastNumLedBtn = NoLedBtn;

  bool modeBtn = digitalRead(BTN_MODE);
  if (lastModeBtn == HIGH && modeBtn == LOW) {
    isOneColourMode = !isOneColourMode;
    Serial.println(isOneColourMode ? F("MODE_MONO") : F("MODE_MULTI"));
    lcd.clear();
    colourIndex = -1;
    effectIndex = -1;
    btRed = 255;
    btGreen = 255;
    btBlue = 255;
    wipeActive = false;
    pixelStep = 0;
    waveStep = 0;
    curtin_part = 0;
    line_part = 0;
    lastPixelTime = millis() - 3000;
    pixels.clear();
    pixels.show();
  }
  lastModeBtn = modeBtn;

  if (isOneColourMode) {
    lcd.setCursor(0, 0);
    lcd.print(F("mode:mono no"));
    lcd.print(NUM_PIXELS);
    lcd.print(F("   "));
    lcd.setCursor(0, 1);
    lcd.print(F("colour:"));
    if (colourIndex == -1) {
      lcd.print(F("off      "));
    } else {
      lcd.print((const __FlashStringHelper*)COLOR_NAMES[colourIndex]);
    }

    bool typeBtn = digitalRead(BTN_TYPE);
    if (lastTypeBtn == HIGH && typeBtn == LOW) {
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
    lastTypeBtn = typeBtn;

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
    lcd.setCursor(0, 0);
    lcd.print(F("mode:multi no"));
    lcd.print(NUM_PIXELS);
    lcd.print(F("  "));
    lcd.setCursor(0, 1);
    lcd.print(F("type:"));
    if (effectIndex == -1) {
      lcd.print(F("off        "));
    }

    bool typeBtn = digitalRead(BTN_TYPE);
    if (lastTypeBtn == HIGH && typeBtn == LOW) {
      effectIndex = (effectIndex + 1) % NUM_EFFECTS;
      Serial.print(F("EFFECT_"));
      Serial.println(effectIndex);
      pixelStep = 0;
      waveStep = 0;
      curtin_part = 0;
      line_part = 0;
      lastPixelTime = millis() - 3000;
      pixels.clear();
      pixels.show();
    }
    lastTypeBtn = typeBtn;

    switch (effectIndex) {
      case 0: { // Random HSV per pixel
        lcd.setCursor(5, 1);
        lcd.print(F("random     "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("random all "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("colourfull "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("colourfullA"));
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
        lcd.setCursor(5, 1);
        lcd.print(F("wave       "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("wave all   "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("rainbow    "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("snake      "));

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
        lcd.setCursor(5, 1);
        lcd.print(F("curtains   "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("line       "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("line mix   "));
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
        lcd.setCursor(5, 1);
        lcd.print(F("line parts "));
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

      case 12: { // Bluetooth RGB wipe (starts at white 255, 255, 255)
        lcd.setCursor(5, 1);
        lcd.print(F("bloutooth  "));
        if (bt.available() >= 5) {
          int r = bt.parseInt();
          int g = bt.parseInt();
          int b = bt.parseInt();
          if (r >= 0 && r <= 255 && g >= 0 && g <= 255 && b >= 0 && b <= 255) {
            btRed = r;
            btGreen = g;
            btBlue = b;
            Serial.print(F("BT_RGB: "));
            Serial.print(btRed);
            Serial.print(',');
            Serial.print(btGreen);
            Serial.print(',');
            Serial.println(btBlue);
            waveStep = 0;
          }
        }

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
}