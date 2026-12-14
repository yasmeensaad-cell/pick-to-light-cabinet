/*
  Mini Pick-to-Light Cabinet - Phase 1: Wokwi simulation
  ESP32 + WS2812B (NeoPixel) strip, RFID simulated by buttons / serial commands.

  Serial commands (115200 baud, end with Enter):
    take N     request tool N (green LED on its slot)
    return N   request return of tool N (blue LED on its slot)
    scan N     simulate scanning the RFID tag of tool N
    cancel     cancel the current request
    status     show the state of every tool
    help       show this list

  Buttons:
    Badge OK       = scan the correct tag for the current request
    Mauvais badge  = scan a wrong tag (error: red blink + buzzer)

  State machine: IDLE -> REQUESTED -> (OK -> IDLE | wrong tag -> ERROR -> REQUESTED | 30 s -> IDLE)
*/

#include <Adafruit_NeoPixel.h>

// ---------- Configuration ----------
#define LED_PIN             4
#define BTN_OK_PIN          13
#define BTN_WRONG_PIN       14
#define BUZZER_PIN          27
#define NUM_SLOTS           10        // 1 LED per slot; set to 20 later (and "cols" in diagram.json)
#define REQUEST_TIMEOUT_MS  30000UL
#define ERROR_DURATION_MS   2000UL
#define BLINK_PERIOD_MS     250UL

Adafruit_NeoPixel strip(NUM_SLOTS, LED_PIN, NEO_GRB + NEO_KHZ800);

const uint32_t COLOR_TAKE   = Adafruit_NeoPixel::Color(0, 200, 0);
const uint32_t COLOR_RETURN = Adafruit_NeoPixel::Color(0, 0, 200);
const uint32_t COLOR_ERROR  = Adafruit_NeoPixel::Color(220, 0, 0);

// ---------- State ----------
enum State { STATE_IDLE, STATE_REQUESTED, STATE_ERROR };
enum ReqType { REQ_TAKE, REQ_RETURN };

State state = STATE_IDLE;
ReqType reqType = REQ_TAKE;
int reqTool = 0;                       // tool id = slot number in the simulation
unsigned long reqStart = 0;
unsigned long errStart = 0;
int lastBlinkPhase = -1;
bool inCabinet[NUM_SLOTS + 1];         // index 1..NUM_SLOTS

// Buzzer (non-blocking square wave, about 1 kHz)
bool buzzerActive = false;
bool buzzerLevel = false;
unsigned long lastBuzz = 0;

// Buttons
struct Button {
  uint8_t pin;
  bool lastState;
  unsigned long lastChange;
};
Button btnOk    = { BTN_OK_PIN, HIGH, 0 };
Button btnWrong = { BTN_WRONG_PIN, HIGH, 0 };

String cmdBuffer;

// ---------- Helpers ----------
const char* typeName(ReqType t) {
  return (t == REQ_TAKE) ? "RETRAIT" : "RETOUR";
}

uint32_t typeColor(ReqType t) {
  return (t == REQ_TAKE) ? COLOR_TAKE : COLOR_RETURN;
}

void logEvent(int tool, const char* action, const char* result) {
  Serial.printf("[EVENT] t=%lus tool=%d action=%s result=%s\n", millis() / 1000, tool, action, result);
}

void clearAll() {
  strip.clear();
  strip.show();
}

void showSlot(int slot, uint32_t color) {
  strip.clear();
  strip.setPixelColor(slot - 1, color);
  strip.show();
}

void startBuzzer() { buzzerActive = true; }

void stopBuzzer() {
  buzzerActive = false;
  buzzerLevel = false;
  digitalWrite(BUZZER_PIN, LOW);
}

void updateBuzzer() {
  if (!buzzerActive) return;
  unsigned long now = micros();
  if (now - lastBuzz >= 500) {
    lastBuzz = now;
    buzzerLevel = !buzzerLevel;
    digitalWrite(BUZZER_PIN, buzzerLevel);
  }
}

// ---------- Actions ----------
void requestTool(ReqType type, int tool) {
  if (state != STATE_IDLE) {
    Serial.println("Busy: finish or cancel the current request first.");
    return;
  }
  if (tool < 1 || tool > NUM_SLOTS) {
    Serial.printf("Unknown tool. Use a number from 1 to %d.\n", NUM_SLOTS);
    return;
  }
  if (type == REQ_TAKE && !inCabinet[tool]) {
    Serial.printf("Tool %d is already out of the cabinet.\n", tool);
    logEvent(tool, typeName(type), "REJECTED");
    return;
  }
  if (type == REQ_RETURN && inCabinet[tool]) {
    Serial.printf("Tool %d is already in the cabinet.\n", tool);
    logEvent(tool, typeName(type), "REJECTED");
    return;
  }

  reqType = type;
  reqTool = tool;
  reqStart = millis();
  state = STATE_REQUESTED;
  showSlot(tool, typeColor(type));
  Serial.printf("Request: %s tool %d. LED %d on, waiting for the badge (%lu s).\n",
                typeName(type), tool, tool, REQUEST_TIMEOUT_MS / 1000);
}

void confirmRequest() {
  inCabinet[reqTool] = (reqType == REQ_RETURN);
  clearAll();
  logEvent(reqTool, typeName(reqType), "OK");
  state = STATE_IDLE;
}

void handleScan(int tool) {
  if (state == STATE_IDLE) {
    Serial.printf("Scan of tool %d ignored: no active request.\n", tool);
    return;
  }
  if (state == STATE_ERROR) return;

  if (tool == reqTool) {
    confirmRequest();
  } else {
    Serial.printf("Wrong tag: expected tool %d, got tool %d.\n", reqTool, tool);
    logEvent(tool, typeName(reqType), "WRONG_TAG");
    state = STATE_ERROR;
    errStart = millis();
    lastBlinkPhase = -1;
    startBuzzer();
  }
}

void cancelRequest() {
  if (state == STATE_IDLE) {
    Serial.println("Nothing to cancel.");
    return;
  }
  stopBuzzer();
  clearAll();
  logEvent(reqTool, typeName(reqType), "CANCELLED");
  state = STATE_IDLE;
}

void updateState() {
  if (state == STATE_IDLE) return;
  unsigned long now = millis();

  if (now - reqStart >= REQUEST_TIMEOUT_MS) {
    stopBuzzer();
    clearAll();
    logEvent(reqTool, typeName(reqType), "TIMEOUT");
    state = STATE_IDLE;
    return;
  }

  if (state == STATE_ERROR) {
    int phase = (now - errStart) / BLINK_PERIOD_MS;
    if (phase != lastBlinkPhase) {
      lastBlinkPhase = phase;
      if (phase % 2 == 0) showSlot(reqTool, COLOR_ERROR);
      else clearAll();
    }
    if (now - errStart >= ERROR_DURATION_MS) {
      stopBuzzer();
      showSlot(reqTool, typeColor(reqType));
      state = STATE_REQUESTED;
      Serial.println("Back to waiting for the correct badge.");
    }
  }
}

// ---------- Inputs ----------
bool wasPressed(Button& b) {
  bool s = digitalRead(b.pin);
  unsigned long now = millis();
  if (s != b.lastState && now - b.lastChange > 50) {
    b.lastChange = now;
    b.lastState = s;
    if (s == LOW) return true;
  }
  return false;
}

void printHelp() {
  Serial.println("Commands: take N | return N | scan N | cancel | status | help");
}

void printStatus() {
  const char* names[] = { "IDLE", "REQUESTED", "ERROR" };
  Serial.printf("State: %s\n", names[state]);
  for (int i = 1; i <= NUM_SLOTS; i++) {
    Serial.printf("  Tool %d: %s\n", i, inCabinet[i] ? "in cabinet" : "OUT");
  }
}

void handleCommand(String line) {
  line.trim();
  line.toLowerCase();
  int sp = line.indexOf(' ');
  String verb = (sp < 0) ? line : line.substring(0, sp);
  int n = (sp < 0) ? 0 : line.substring(sp + 1).toInt();

  if (verb == "take") requestTool(REQ_TAKE, n);
  else if (verb == "return") requestTool(REQ_RETURN, n);
  else if (verb == "scan") handleScan(n);
  else if (verb == "cancel") cancelRequest();
  else if (verb == "status") printStatus();
  else printHelp();
}

void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (cmdBuffer.length() > 0) {
        handleCommand(cmdBuffer);
        cmdBuffer = "";
      }
    } else {
      cmdBuffer += c;
    }
  }
}

// ---------- Arduino ----------
void setup() {
  Serial.begin(115200);
  pinMode(BTN_OK_PIN, INPUT_PULLUP);
  pinMode(BTN_WRONG_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  strip.begin();
  strip.setBrightness(60);
  clearAll();

  for (int i = 1; i <= NUM_SLOTS; i++) inCabinet[i] = true;

  // Start-up test: sweep a white LED across all slots
  for (int i = 1; i <= NUM_SLOTS; i++) {
    showSlot(i, Adafruit_NeoPixel::Color(80, 80, 80));
    delay(60);
  }
  clearAll();

  Serial.println("Pick-to-Light cabinet ready.");
  printHelp();
}

void loop() {
  readSerial();

  if (wasPressed(btnOk)) {
    if (state == STATE_REQUESTED) handleScan(reqTool);
    else Serial.println("Badge OK button: no active request.");
  }
  if (wasPressed(btnWrong)) {
    if (state == STATE_REQUESTED) handleScan(reqTool % NUM_SLOTS + 1);
    else Serial.println("Wrong badge button: no active request.");
  }

  updateState();
  updateBuzzer();
}
