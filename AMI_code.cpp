#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <FS.h>
#include <SPIFFS.h>
#include <AudioFileSourceSPIFFS.h>
#include <AudioGeneratorWAV.h>
#include <AudioOutputI2S.h>
#include <FastLED.h>

// --- Configuration ---
#define BUTTON_PIN_1 13
#define BUTTON_PIN_2 14
#define I2S_BCLK 26
#define I2S_LRC 33
#define I2S_DOUT 25

// --- WS2812 LED Configuration ---
#define LED_PIN 4
#define NUM_LEDS 8
#define LED_TYPE WS2812
#define COLOR_ORDER GRB

// --- Global Objects ---
Adafruit_MPR121 cap = Adafruit_MPR121();
AudioGeneratorWAV *wav = nullptr;
AudioFileSourceSPIFFS *file = nullptr;
AudioOutputI2S *out = nullptr;

// --- LED Objects ---
CRGB leds[NUM_LEDS];

// --- State and Debounce Variables ---
// 0=Inst 1 (1-12), 1=Inst 2 (13-24), 2=Inst 3 (25-36), 3=Inst 4 (37-48)
int currentInstrument = 0; 

// Debounce for Button 1
int lastButtonState_1 = HIGH;
int currentButtonState_1 = HIGH;
unsigned long lastDebounceTime_1 = 0;

// Debounce for Button 2
int lastButtonState_2 = HIGH;
int currentButtonState_2 = HIGH;
unsigned long lastDebounceTime_2 = 0;

const unsigned long buttonDebounceDelay = 50;
int lastTouch = -1;
unsigned long lastTouchTime = 0;
const unsigned long touchDebounceDelay = 150;

// --- LED Animation Variables ---
unsigned long lastLEDUpdate = 0;
const unsigned long ledUpdateInterval = 50;
int ledAnimationStep = 0;
bool isPlaying = false;

// --- Instrument Names ---
String instrumentNames[4] = {"Instrument 1", "Instrument 2", "Instrument 3", "Instrument 4"};

/**
 * @brief LED Functions
 */
void clearLEDs() {
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();
}

void showInstrumentColor() {
  CRGB color;
  switch(currentInstrument) {
    case 0: color = CRGB::Blue; break;     // Instrument 1 = Blue
    case 1: color = CRGB::Green; break;    // Instrument 2 = Green  
    case 2: color = CRGB::Purple; break;   // Instrument 3 = Purple
    case 3: color = CRGB::Orange; break;   // Instrument 4 = Orange
    default: color = CRGB::White; break;
  }
  fill_solid(leds, NUM_LEDS, color);
  FastLED.setBrightness(50);
  FastLED.show();
}

void showNoteAnimation(int noteNumber) {
  // Map note (1-12) to LED position (0-7)
  int ledIndex = map(noteNumber - 1, 0, 11, 0, NUM_LEDS - 1);
  
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  
  CRGB color;
  switch(currentInstrument) {
    case 0: color = CRGB::Red; break;      // Instrument 1 = Red
    case 1: color = CRGB::Yellow; break;   // Instrument 2 = Yellow
    case 2: color = CRGB::Cyan; break;     // Instrument 3 = Cyan
    case 3: color = CRGB::Magenta; break;  // Instrument 4 = Magenta
    default: color = CRGB::White; break;
  }
  leds[ledIndex] = color;
  
  FastLED.setBrightness(255);
  FastLED.show();
  
  isPlaying = true;
  ledAnimationStep = 0;
}

void showDirectNoteAnimation(int finalNote) {
  // Map final note (1-48) to LED position
  int ledIndex = map(finalNote - 1, 0, 47, 0, NUM_LEDS - 1);
  
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  
  CRGB color;
  if (finalNote <= 12) {
    color = CRGB::Red;      // Instrument 1
  } else if (finalNote <= 24) {
    color = CRGB::Yellow;   // Instrument 2
  } else if (finalNote <= 36) {
    color = CRGB::Cyan;     // Instrument 3
  } else {
    color = CRGB::Magenta;  // Instrument 4
  }
  
  leds[ledIndex] = color;
  FastLED.setBrightness(255);
  FastLED.show();
  
  isPlaying = true;
  ledAnimationStep = 0;
}

void updateLEDAnimation() {
  if (!isPlaying) return;
  
  unsigned long now = millis();
  if (now - lastLEDUpdate < ledUpdateInterval) return;
  
  lastLEDUpdate = now;
  ledAnimationStep++;
  
  if (ledAnimationStep < 20) {
    int brightness = 255 - (ledAnimationStep * 12);
    if (brightness < 0) brightness = 0;
    FastLED.setBrightness(brightness);
    FastLED.show();
  } else {
    isPlaying = false;
    showInstrumentColor();
  }
}

/**
 * @brief Plays a note based on the selected instrument (for touch pads).
 * @param noteNumber A number from 1-12.
 */
void playNote(int noteNumber) {
  if (noteNumber < 1 || noteNumber > 12) return;
  
  int noteOffset = currentInstrument * 12;
  int finalNote = noteNumber + noteOffset;
  char filename[20];
  sprintf(filename, "/%05d.wav", finalNote);
  
  Serial.print("▶️ Playing note "); Serial.print(finalNote);
  Serial.print(" ("); Serial.print(instrumentNames[currentInstrument]); Serial.println(")");
  
  showNoteAnimation(noteNumber);
  
  if (wav && wav->isRunning()) {
    wav->stop();
    delete wav;
    delete file;
  }
  
  file = new AudioFileSourceSPIFFS(filename);
  wav = new AudioGeneratorWAV();
  wav->begin(file, out);
}

/**
 * @brief Plays a specific note number directly (for serial input).
 * @param finalNote The exact file number to play (1-48).
 */
void playDirectNote(int finalNote) {
  if (finalNote < 1 || finalNote > 48) return;
  
  char filename[20];
  sprintf(filename, "/%05d.wav", finalNote);
  
  Serial.print("▶️ Playing note "); Serial.println(finalNote);
  
  showDirectNoteAnimation(finalNote);
  
  if (wav && wav->isRunning()) {
    wav->stop();
    delete wav;
    delete file;
  }
  
  file = new AudioFileSourceSPIFFS(filename);
  wav = new AudioGeneratorWAV();
  wav->begin(file, out);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  pinMode(BUTTON_PIN_1, INPUT_PULLUP);
  pinMode(BUTTON_PIN_2, INPUT_PULLUP);
  
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setBrightness(100);
  clearLEDs();
  
  // LED startup animation
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CRGB::White;
    FastLED.show();
    delay(100);
  }
  delay(500);
  clearLEDs();
  
  Wire.begin();
  
  if (!cap.begin(0x5A)) {
    Serial.println("❌ MPR121 not found. Check wiring!");
    for (int i = 0; i < 5; i++) {
      fill_solid(leds, NUM_LEDS, CRGB::Red); FastLED.show(); delay(200);
      clearLEDs(); delay(200);
    }
  } else {
    cap.setAutoconfig(true);
    cap.setThresholds(35, 15);
    Serial.println("✅ MPR121 initialized.");
  }
  
  if (!SPIFFS.begin(true)) {
    Serial.println("❌ Failed to mount SPIFFS");
    while (1) {
      fill_solid(leds, NUM_LEDS, CRGB::Red); FastLED.show(); delay(500);
      clearLEDs(); delay(500);
    }
  }
  
  out = new AudioOutputI2S();
  out->SetPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  out->SetGain(0.7);
  
  Serial.print("🎵 Current Instrument: "); 
  Serial.println(instrumentNames[currentInstrument]);
  Serial.println("✅ System ready. Touch a pad or enter a number (1-48) to play.");
  
  showInstrumentColor();
}

void loop() {
  uint16_t touchState = cap.touched();
  unsigned long now = millis();
  
  updateLEDAnimation();
  
  // --- Serial Input now accepts 1-48 ---
  if (Serial.available()) {
    String input = Serial.readStringUntil('\n');
    input.trim();
    int note = input.toInt();
    if (note >= 1 && note <= 48) {
      playDirectNote(note);
    } else {
      Serial.println("⚠️ Invalid input. Use a number from 1 to 48.");
    }
  }
  
  // --- MPR121 Touch Input ---
  for (int i = 0; i < 12; i++) {
    if ((touchState & (1 << i)) && lastTouch != i) {
      if (now - lastTouchTime > touchDebounceDelay) {
        playNote(i + 1);
        lastTouch = i;
        lastTouchTime = now;
        break;
      }
    }
  }
  if (touchState == 0) {
    lastTouch = -1;
  }
  
  // --- Instrument Change Button 1 (Toggles between Instrument 1 and 2) ---
  int reading1 = digitalRead(BUTTON_PIN_1);
  if (reading1 != lastButtonState_1) {
    lastDebounceTime_1 = now;
  }
  if ((now - lastDebounceTime_1) > buttonDebounceDelay) {
    if (reading1 != currentButtonState_1) {
      currentButtonState_1 = reading1;
      if (currentButtonState_1 == LOW) {
        // Toggle between instrument 0 and 1
        currentInstrument = (currentInstrument == 0) ? 1 : 0;
        
        Serial.print("🔄 Switched to: ");
        Serial.println(instrumentNames[currentInstrument]);
        if (!isPlaying) { showInstrumentColor(); }
      }
    }
  }
  lastButtonState_1 = reading1;

  // --- Instrument Change Button 2 (Toggles between Instrument 3 and 4) ---
  int reading2 = digitalRead(BUTTON_PIN_2);
  if (reading2 != lastButtonState_2) {
    lastDebounceTime_2 = now;
  }
  if ((now - lastDebounceTime_2) > buttonDebounceDelay) {
    if (reading2 != currentButtonState_2) {
      currentButtonState_2 = reading2;
      if (currentButtonState_2 == LOW) {
        // Toggle between instrument 2 and 3
        currentInstrument = (currentInstrument == 2) ? 3 : 2;

        Serial.print("🔄 Switched to: ");
        Serial.println(instrumentNames[currentInstrument]);
        if (!isPlaying) { showInstrumentColor(); }
      }
    }
  }
  lastButtonState_2 = reading2;
  
  // --- Audio Playback Loop ---
  if (wav && wav->isRunning()) {
    wav->loop();
  }
}