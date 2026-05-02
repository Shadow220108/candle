#include <Wire.h>
#include "Adafruit_TCS34725.h"
#include <FastLED.h>
#include <math.h>

// --- PIN CONFIGURATION ---
#define LED_PIN 13
#define INDICATOR_LED 2
#define TOUCH_BOSS 4
#define TOUCH_ENT 27
#define NUM_LEDS 60
#define BRIGHTNESS 100
#define TOUCH_LIMIT 40

Adafruit_TCS34725 tcs = Adafruit_TCS34725(TCS34725_INTEGRATIONTIME_50MS, TCS34725_GAIN_4X);
CRGB leds[NUM_LEDS];

// --- STATE VARIABLES ---
CRGB activeColor = CRGB::White;
int currentMode = 0;
uint8_t gHue = 0;
bool continuousScan = false;

// --- TOUCH 1 (BOSS) VARIABLES ---
bool t1_wasActive = false;
bool t1_isHolding = false;
unsigned long t1_downTime = 0;
unsigned long t1_upTime = 0;
int t1_tapCount = 0;

// --- TOUCH 2 (ENTERTAINER) VARIABLES ---
bool t2_wasActive = false;
unsigned long t2_downTime = 0;
unsigned long t2_upTime = 0;
int t2_tapCount = 0;

void setup() {
Serial.begin(115200);
Wire.begin();
pinMode(INDICATOR_LED, OUTPUT);
digitalWrite(INDICATOR_LED, LOW);

FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
FastLED.setBrightness(BRIGHTNESS);

// Power Governor to keep your MT3608 booster safe
FastLED.setMaxPowerInVoltsAndMilliamps(5, 950);

if (tcs.begin()) {
Serial.println("SYSTEM BOOT: Defaulting to White");
fill_solid(leds, NUM_LEDS, activeColor);
FastLED.show();
} else {
Serial.println("ERROR: Sensor missing.");
}
}

void loop() {
bool t1_active = (touchRead(TOUCH_BOSS) < TOUCH_LIMIT);
bool t2_active = (touchRead(TOUCH_ENT) < TOUCH_LIMIT);

// ==========================================
// TOUCH 1: THE BOSS (Scan Lock & Live Mode)
// ==========================================

if (t1_active && !t1_wasActive) {
t1_downTime = millis();
t1_tapCount++;
}

if (t1_active && t1_wasActive) {
if (millis() - t1_downTime > 500) {
// --- LONG PRESS DETECTED ---
t1_isHolding = true;
t1_tapCount = 0;
continuousScan = false;
digitalWrite(INDICATOR_LED, HIGH);
runScanner();
}
}

if (!t1_active && t1_wasActive) {
t1_upTime = millis();
if (t1_isHolding) {
// --- RELEASED FROM LONG PRESS ---
t1_isHolding = false;
digitalWrite(INDICATOR_LED, LOW);
Serial.println("COLOR LOCKED");
}
}

if (!t1_active && !t1_wasActive) {
if (t1_tapCount > 0 && (millis() - t1_upTime > 400)) {
if (t1_tapCount == 2) {
// --- DOUBLE TAP CONFIRMED ---
continuousScan = !continuousScan;
currentMode = 0; // Snap to solid mode so we can clearly see the live scan

if (continuousScan) {
digitalWrite(INDICATOR_LED, HIGH);
Serial.println("LIVE SCAN: ON");

// NOTIFICATION: BLINK TWICE (Entering Live Mode)
for(int i=0; i<2; i++) {
fill_solid(leds, NUM_LEDS, CRGB::White);
FastLED.show();
delay(120);
fill_solid(leds, NUM_LEDS, CRGB::Black);
FastLED.show();
delay(120);
}
} else {
digitalWrite(INDICATOR_LED, LOW);
Serial.println("LIVE SCAN: OFF (Locked)");

// NOTIFICATION: BLINK ONCE (Exiting Live Mode)
fill_solid(leds, NUM_LEDS, activeColor);
FastLED.show();
delay(200);
fill_solid(leds, NUM_LEDS, CRGB::Black);
FastLED.show();
delay(100);
}
}
t1_tapCount = 0;
}
}
t1_wasActive = t1_active;

// ==========================================
// TOUCH 2: THE ENTERTAINER (Animations)
// ==========================================

if (t2_active && !t2_wasActive) {
t2_downTime = millis();
t2_tapCount++;
}
if (!t2_active && t2_wasActive) {
t2_upTime = millis();
}
if (!t2_active && !t2_wasActive) {
if (t2_tapCount > 0 && (millis() - t2_upTime > 400)) {
if (t2_tapCount == 2) {
// --- DOUBLE TAP CONFIRMED ---
currentMode = (currentMode + 1) % 11;
fill_solid(leds, NUM_LEDS, CRGB::Black); // Flash black to confirm tap
FastLED.show();
delay(50);
Serial.print("ANIMATION MODE: "); Serial.println(currentMode);
}
t2_tapCount = 0;
}
}
t2_wasActive = t2_active;

// ==========================================
// LIVE BACKGROUND SCANNER
// ==========================================
if (continuousScan) {
// Updates every 100ms so the strip animations remain smooth
EVERY_N_MILLISECONDS(100) {
runScanner();
}
}

// ==========================================
// RENDER OUTPUT
// ==========================================
runAnimations();
FastLED.show();
delay(10); // Very brief delay to keep the touch sensing hyper-responsive
}

// ==========================================
// THE COLOR ACCURACY ENGINE
// ==========================================
void runScanner() {
uint16_t r, g, b, c;
tcs.getRawData(&r, &g, &b, &c);

if (c > 50) {
float r_ratio = (float)r / c;
float g_ratio = (float)g / c;
float b_ratio = (float)b / c;

// 1. YOUR CUSTOM WHITE-BALANCE MULTIPLIERS (Based on your raw data)
float rf = r_ratio * 1.00;
float gf = g_ratio * 1.21;
float bf = b_ratio * 1.88;

// 2. SATURATION BOOSTER (Stripping the white glare)
float min_val = min(rf, min(gf, bf));
rf = (rf - min_val * 0.85) * 255.0;
gf = (gf - min_val * 0.85) * 255.0;
bf = (bf - min_val * 0.85) * 255.0;

// 3. BRIGHTNESS NORMALIZATION
float max_val = max(rf, max(gf, bf));
if (max_val > 0) {
float scale = 255.0 / max_val;
rf *= scale;
gf *= scale;
bf *= scale;
}

// 4. GAMMA CORRECTION (Mapping to human eye curves)
int final_r = 255.0 * pow(rf / 255.0, 2.5);
int final_g = 255.0 * pow(gf / 255.0, 2.5);
int final_b = 255.0 * pow(bf / 255.0, 2.5);

// 5. SMOOTH BLENDING
activeColor.r = (activeColor.r * 0.90) + (constrain(final_r, 0, 255) * 0.10);
activeColor.g = (activeColor.g * 0.90) + (constrain(final_g, 0, 255) * 0.10);
activeColor.b = (activeColor.b * 0.90) + (constrain(final_b, 0, 255) * 0.10);
}
}

// ==========================================
// 10-MODE ANIMATION SUITE
// ==========================================
void runAnimations() {
EVERY_N_MILLISECONDS(20) { gHue++; }

switch (currentMode) {
case 0: fill_solid(leds, NUM_LEDS, activeColor); break;
case 1: fill_rainbow(leds, NUM_LEDS, gHue, 7); break;
case 2:
fadeToBlackBy(leds, NUM_LEDS, 10);
if(random8() < 40) leds[random16(NUM_LEDS)] += CHSV(gHue + random8(64), 200, 255);
break;
case 3:
fill_solid(leds, NUM_LEDS, activeColor);
FastLED.setBrightness(beatsin8(15, 30, BRIGHTNESS));
break;
case 4:
fadeToBlackBy(leds, NUM_LEDS, 30);
leds[beatsin16(25, 0, NUM_LEDS-1)] = activeColor;
break;
case 5:
fadeToBlackBy(leds, NUM_LEDS, 40);
for(int i=0; i<NUM_LEDS; i++) if((i+(millis()/100))%5==0) leds[i]=activeColor;
break;
case 6:
fadeToBlackBy(leds, NUM_LEDS, 20);
for(int i=0; i<8; i++) leds[beatsin16(i+7, 0, NUM_LEDS-1)] |= CHSV(gHue+(i*32), 200, 255);
break;
case 7:
for(int i=0; i<NUM_LEDS; i++) leds[i] = ColorFromPalette(PartyColors_p, gHue+(i*2), beatsin8(62,64,255));
break;
case 8:
fill_solid(leds, NUM_LEDS, CRGB(0,0,30));
if(random8()<20) leds[random16(NUM_LEDS)]=CRGB::White;
fadeToBlackBy(leds, NUM_LEDS, 10);
break;
case 9:
fadeToBlackBy(leds, NUM_LEDS, 20);
leds[beatsin16(25, 0, NUM_LEDS-1)] = CRGB::Red;
break;
case 10:
fadeToBlackBy(leds, NUM_LEDS, 50);
for(int i=0; i<NUM_LEDS; i++) if(i%3==(millis()/100)%3) leds[i]=activeColor;
break;
}

// Ensure the brightness restores perfectly if you cycle out of breathing mode
if (currentMode != 3) FastLED.setBrightness(BRIGHTNESS);
}
