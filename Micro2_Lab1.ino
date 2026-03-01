#include <Keypad.h>

// Assembly timer functions (500 ms cadence gives half-second resolution for flashing/buzzer cues)
extern "C" {
  void timer_init_500ms(void);
  uint8_t timer_poll_and_clear_tick(void);
}

// Digital pins for traffic lights and buzzer output
const int PIN_RED    = 25;
const int PIN_GREEN  = 27;
const int PIN_YELLOW = 29;
const int PIN_BUZZ   = 23;

const uint8_t LED_ON  = HIGH;
const uint8_t LED_OFF = LOW;
const uint8_t BUZ_ON  = HIGH;
const uint8_t BUZ_OFF = LOW;

const byte ROWS = 4;
const byte COLS = 4;

char Keys[ROWS][COLS] = {
  {'D','C','B','A'},
  {'#','9','6','3'},
  {'0','8','5','2'},
  {'*','7','4','1'}
};

byte rowPins[COLS] = {22,24,26,28};
byte colPins[ROWS] = {30,32,34,36};

Keypad customKeypad = Keypad(makeKeymap(Keys), rowPins, colPins, ROWS, COLS);

// Modes cover setup entry, normal cycle, and fault flashing
typedef enum {
  STARTUP,
  ENTER_RED,
  ENTER_GREEN,
  NORMAL_RED,
  NORMAL_GREEN,
  NORMAL_YELLOW,
  FAILURE
} Mode;

const char* modeName(Mode m);
void enterMode(Mode m);
void startNormal();
void handleKey(char k);
void onTick500ms();
void allOff();
void setOnly(bool r, bool g, bool y);
bool isDigit(char k);

Mode mode = STARTUP;

int redSeconds = 0;
int greenSeconds = 0;
const int yellowSeconds = 3;

bool redSet = false;
bool greenSet = false;

long buildNumber = 0;    // accumulator for multi-digit entry
char lastKey = 0;
uint8_t hashCount = 0;   // detects double-# while running

int secondsLeft = 0;         // full seconds remaining in the current phase
uint16_t halfTicksLeft = 0;  // half-second ticks remaining; keeps buzzer cadence tight
bool flashHalf = false;

inline void redOn()     { digitalWrite(PIN_RED, LED_ON); }
inline void redOff()    { digitalWrite(PIN_RED, LED_OFF); }
inline void greenOn()   { digitalWrite(PIN_GREEN, LED_ON); }
inline void greenOff()  { digitalWrite(PIN_GREEN, LED_OFF); }
inline void yellowOn()  { digitalWrite(PIN_YELLOW, LED_ON); }
inline void yellowOff() { digitalWrite(PIN_YELLOW, LED_OFF); }
inline void buzzOn()    { digitalWrite(PIN_BUZZ, BUZ_ON); }
inline void buzzOff()   { digitalWrite(PIN_BUZZ, BUZ_OFF); }

void allOff() {
  redOff(); greenOff(); yellowOff(); buzzOff();
}

void setOnly(bool r, bool g, bool y) {
  redOff(); greenOff(); yellowOff();
  if (r) redOn();
  if (g) greenOn();
  if (y) yellowOn();
}

bool isDigit(char k) { return (k >= '0' && k <= '9'); }

const char* modeName(Mode m) {
  switch (m) {
    case STARTUP:       return "STARTUP";
    case ENTER_RED:     return "ENTER_RED";
    case ENTER_GREEN:   return "ENTER_GREEN";
    case NORMAL_RED:    return "NORMAL_RED";
    case NORMAL_GREEN:  return "NORMAL_GREEN";
    case NORMAL_YELLOW: return "NORMAL_YELLOW";
    case FAILURE:       return "FAILURE";
    default:            return "?";
  }
}

void enterMode(Mode m) {
  mode = m;
  Serial.print("MODE -> ");
  Serial.println(modeName(m));
}

void startNormal() {
  // Seed timing state with configured red duration and drop into the cycle
  secondsLeft = redSeconds;
  halfTicksLeft = (uint16_t)redSeconds * 2;
  flashHalf = false;
  enterMode(NORMAL_RED);
}

void handleKey(char k) {
  if (!k) return;

  Serial.print("KEY: ");
  Serial.println(k);

  bool inNormal = (mode == NORMAL_RED || mode == NORMAL_GREEN || mode == NORMAL_YELLOW);
  if (inNormal) {
    if (k == '#') {
      hashCount++;
      if (hashCount >= 2) {
        hashCount = 0;
        redSet = false;
        greenSet = false;
        enterMode(FAILURE);
        return;
      }
    } else {
      hashCount = 0;
    }
  } else {
    hashCount = 0;
  }

  if (k == 'A') { buildNumber = 0; enterMode(ENTER_RED); return; }
  if (k == 'B') { buildNumber = 0; enterMode(ENTER_GREEN); return; }

  if (mode == ENTER_RED) {
    if (isDigit(k)) {
      // Number entry behaves like an integer builder; no timeout between digits
      buildNumber = buildNumber * 10 + (k - '0');
      Serial.print("RED build="); Serial.println(buildNumber);
    } else if (k == '#') {
      redSeconds = (int)buildNumber;
      if (redSeconds < 3) redSeconds = 3;
      redSet = true;
      Serial.print("RED set="); Serial.println(redSeconds);
      enterMode(STARTUP);
    }
    return;
  }

  if (mode == ENTER_GREEN) {
    if (isDigit(k)) {
      // Same builder logic for green duration
      buildNumber = buildNumber * 10 + (k - '0');
      Serial.print("GREEN build="); Serial.println(buildNumber);
    } else if (k == '#') {
      greenSeconds = (int)buildNumber;
      if (greenSeconds < 3) greenSeconds = 3;
      greenSet = true;
      Serial.print("GREEN set="); Serial.println(greenSeconds);
      enterMode(STARTUP);
    }
    return;
  }

  if (k == '*') {
    Serial.print("STAR: redSet="); Serial.print(redSet);
    Serial.print(" greenSet="); Serial.println(greenSet);
    if (redSet && greenSet) startNormal();
    return;
  }

  lastKey = k;
}

void onTick500ms() {
  // Called from the 500 ms timer; drives the state machine animation
  flashHalf = !flashHalf;

  switch (mode) {
    case STARTUP: {
      if (!flashHalf) {
        static bool r = false;
        r = !r;
        setOnly(r, false, false);
        buzzOff();
      }
      break;
    }

    case FAILURE: {
      static bool r = false;
      r = !r;
      setOnly(r, false, false);
      buzzOff();
      break;
    }

    case NORMAL_RED: {
      // Red phase counts down; last three seconds flash and buzz
      if (halfTicksLeft > 0) halfTicksLeft--;
      secondsLeft = (halfTicksLeft + 1) / 2;

      bool last3 = (halfTicksLeft <= 6);
      bool r = true;
      if (last3) r = flashHalf;

      setOnly(r, false, false);
      if (last3) buzzOn(); else buzzOff();

      if (halfTicksLeft == 0) {
        secondsLeft = greenSeconds;
        halfTicksLeft = (uint16_t)greenSeconds * 2;
        flashHalf = false;
        enterMode(NORMAL_GREEN);
      }
      break;
    }

    case NORMAL_GREEN: {
      // Same behaviour as red phase but applies to the green LED
      if (halfTicksLeft > 0) halfTicksLeft--;
      secondsLeft = (halfTicksLeft + 1) / 2;

      bool last3 = (halfTicksLeft <= 6);
      bool g = true;
      if (last3) g = flashHalf;

      setOnly(false, g, false);
      if (last3) buzzOn(); else buzzOff();

      if (halfTicksLeft == 0) {
        secondsLeft = yellowSeconds;
        halfTicksLeft = (uint16_t)yellowSeconds * 2;
        flashHalf = false;
        enterMode(NORMAL_YELLOW);
      }
      break;
    }

    case NORMAL_YELLOW: {
      // Yellow is a fixed duration warning zone; buzzer stays on
      if (halfTicksLeft > 0) halfTicksLeft--;
      secondsLeft = (halfTicksLeft + 1) / 2;

      setOnly(false, false, true);
      buzzOn();

      if (halfTicksLeft == 0) {
        secondsLeft = redSeconds;
        halfTicksLeft = (uint16_t)redSeconds * 2;
        flashHalf = false;
        enterMode(NORMAL_RED);
      }
      break;
    }

    case ENTER_RED:
    case ENTER_GREEN:
      break;
  }
}

void setup() {
  digitalWrite(PIN_RED, LED_OFF);
  digitalWrite(PIN_GREEN, LED_OFF);
  digitalWrite(PIN_YELLOW, LED_OFF);
  digitalWrite(PIN_BUZZ, BUZ_OFF);

  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_YELLOW, OUTPUT);
  pinMode(PIN_BUZZ, OUTPUT);

  allOff();

  Serial.begin(9600);
  Serial.println("BOOT");

  timer_init_500ms();
  enterMode(STARTUP);
}

void loop() {
  char k = customKeypad.getKey();
  if (k) handleKey(k);

  if (timer_poll_and_clear_tick()) {
    onTick500ms();
  }
}