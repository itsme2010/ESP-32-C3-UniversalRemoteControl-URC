
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <Preferences.h>

// ======================================
// PIN CONFIGURATION 
// Заполни GPIO самостоятельно
// ======================================

#define PIN_BTN_UP       0
#define PIN_BTN_DOWN     1
#define PIN_BTN_OK       2

#define PIN_IR_RX        21
#define PIN_IR_TX        20

#define PIN_OLED_SDA     10
#define PIN_OLED_SCL     9

// ======================================
// HARDWARE
// ======================================

U8G2_SSD1306_128X64_NONAME_F_HW_I2C
display(U8G2_R0, U8X8_PIN_NONE);

IRrecv irrecv(PIN_IR_RX, 1024, 50, true);
IRsend irsend(PIN_IR_TX);

decode_results results;

Preferences storage;

// ======================================
// SETTINGS
// ======================================

#define MAX_RAW 300
#define IR_FREQUENCY 38

struct IRCode {
  uint16_t length;
  uint16_t raw[MAX_RAW];
};

IRCode recordedCode;

// ======================================
// BRANDS
// ======================================

const char* brands[] = {
  "Samsung",
  "LG",
  "Sony",
  "Philips",
  "Panasonic",
  "Xiaomi",
  "Hisense",
  "TCL",
  "Haier",
  "Other"
};

const int BRAND_COUNT =
  sizeof(brands) / sizeof(brands[0]);

// ======================================
// DEVICE TYPES
// ======================================

const char* devices[] = {
  "Television",
  "Air Conditioner",
  "DVD / Blu-ray",
  "Audio System",
  "Projector",
  "Set-top Box",
  "Fan"
};

const int DEVICE_COUNT =
  sizeof(devices) / sizeof(devices[0]);

// ======================================
// SIGNAL NAMES
// ======================================

const char* signals[] = {
  "Power",
  "Volume +",
  "Volume -",
  "Channel +",
  "Channel -",
  "Mute",
  "OK",
  "Back",
  "Menu",
  "Up",
  "Down",
  "Left",
  "Right",
  "Play",
  "Pause",
  "Stop",
  "Temp +",
  "Temp -",
  "Mode",
  "Fan Speed"
};

const int SIGNAL_COUNT =
  sizeof(signals) / sizeof(signals[0]);

// ======================================
// MENU SYSTEM
// ======================================

enum MenuState {
  MAIN_MENU,
  BRAND_MENU,
  DEVICE_MENU,
  SIGNAL_MENU,
  RECORD_BRAND,
  RECORD_DEVICE,
  RECORD_SIGNAL,
  RECEIVING,
  MESSAGE
};

MenuState state = MAIN_MENU;

const char* mainMenu[] = {
  "TV Brands",
  "Device Types",
  "Record Signal",
  "Saved Signals"
};

int mainCount = 4;

int cursor = 0;
int scroll = 0;

int selectedBrand = 0;
int selectedDevice = 0;
int selectedSignal = 0;

bool recordingMode = false;

String messageText = "";

// ======================================
// BUTTONS
// ======================================

bool lastUp = HIGH;
bool lastDown = HIGH;
bool lastOK = HIGH;

bool pressed(int pin, bool &lastState) {

  bool current = digitalRead(pin);

  bool result =
    (lastState == HIGH && current == LOW);

  lastState = current;

  if (result) {
    delay(130);
  }

  return result;
}

// ======================================
// STORAGE
// ======================================

String makeKey(int brand, int device, int signal) {

  return "b" + String(brand) +
         "d" + String(device) +
         "s" + String(signal);
}

bool saveSignal() {

  String key = makeKey(
    selectedBrand,
    selectedDevice,
    selectedSignal
  );

  size_t written = storage.putBytes(
    key.c_str(),
    &recordedCode,
    sizeof(recordedCode)
  );

  return written == sizeof(recordedCode);
}

bool loadSignal() {

  String key = makeKey(
    selectedBrand,
    selectedDevice,
    selectedSignal
  );

  if (storage.getBytesLength(key.c_str())
      != sizeof(recordedCode)) {
    return false;
  }

  storage.getBytes(
    key.c_str(),
    &recordedCode,
    sizeof(recordedCode)
  );

  return recordedCode.length > 0 &&
         recordedCode.length <= MAX_RAW;
}

// ======================================
// DISPLAY
// ======================================

void drawHeader(const char* title) {

  display.clearBuffer();

  display.setFont(u8g2_font_6x10_tf);

  display.drawStr(0, 10, title);

  display.drawHLine(0, 13, 128);
}

void drawMenu(
  const char* title,
  const char** items,
  int count
) {

  drawHeader(title);

  if (cursor < scroll) {
    scroll = cursor;
  }

  if (cursor >= scroll + 5) {
    scroll = cursor - 4;
  }

  for (int i = 0; i < 5; i++) {

    int index = scroll + i;

    if (index >= count) break;

    int y = 25 + i * 10;

    if (index == cursor) {
      display.drawBox(0, y - 8, 128, 10);
      display.setDrawColor(0);
    }

    display.drawStr(
      3,
      y,
      items[index]
    );

    display.setDrawColor(1);
  }

  display.sendBuffer();
}

void drawMessage(String text) {

  drawHeader("UNIVERSAL REMOTE");

  display.setFont(u8g2_font_6x12_tf);

  display.drawStr(
    0, 34, text.c_str()
  );

  display.sendBuffer();
}

// ======================================
// IR RECEIVING
// ======================================

bool receiveSignal() {

  drawMessage("Waiting for IR...");

  unsigned long start = millis();

  while (millis() - start < 15000) {

    if (irrecv.decode(&results)) {

      if (results.overflow ||
          results.rawlen < 2 ||
          results.rawlen > MAX_RAW + 1) {

        irrecv.resume();
        drawMessage("Signal too long!");
        delay(1000);
        return false;
      }

      recordedCode.length = results.rawlen - 1;

      for (int i = 1; i < results.rawlen; i++) {

        recordedCode.raw[i - 1] =
          results.rawbuf[i] * kRawTick;
      }

      irrecv.resume();

      drawMessage("Signal received!");
      delay(700);

      return true;
    }

    if (pressed(PIN_BTN_OK, lastOK)) {
      drawMessage("Cancelled");
      delay(700);
      return false;
    }
  }

  drawMessage("Timeout!");
  delay(1000);

  return false;
}

// ======================================
// IR TRANSMITTING
// ======================================

void transmitSignal() {

  if (!loadSignal()) {

    drawMessage("No saved signal!");
    delay(1000);

    return;
  }

  drawMessage("Sending IR...");

  irsend.sendRaw(
    recordedCode.raw,
    recordedCode.length,
    IR_FREQUENCY
  );

  delay(500);

  drawMessage("Signal sent!");
  delay(700);
}

// ======================================
// RECORDING
// ======================================

void startRecording() {

  recordingMode = true;

  if (!receiveSignal()) {
    recordingMode = false;
    return;
  }

  if (saveSignal()) {

    drawMessage("Saved successfully!");

  } else {

    drawMessage("Save error!");

  }

  delay(1000);

  recordingMode = false;
}

// ======================================
// MENU NAVIGATION
// ======================================

void enterMenu() {

  cursor = 0;
  scroll = 0;
}

void handleNavigation(
  int count,
  MenuState nextState
) {

  if (pressed(PIN_BTN_UP, lastUp)) {

    cursor--;

    if (cursor < 0) {
      cursor = count - 1;
    }
  }

  if (pressed(PIN_BTN_DOWN, lastDown)) {

    cursor++;

    if (cursor >= count) {
      cursor = 0;
    }
  }

  if (pressed(PIN_BTN_OK, lastOK)) {

    switch (state) {

      case MAIN_MENU:

        if (cursor == 0) {
          state = BRAND_MENU;
        }

        else if (cursor == 1) {
          state = DEVICE_MENU;
        }

        else if (cursor == 2) {
          state = RECORD_BRAND;
        }

        else if (cursor == 3) {
          state = BRAND_MENU;
        }

        enterMenu();
        break;

      case BRAND_MENU:

        selectedBrand = cursor;

        state = DEVICE_MENU;

        enterMenu();
        break;

      case DEVICE_MENU:

        selectedDevice = cursor;

        state = SIGNAL_MENU;

        enterMenu();
        break;

      case SIGNAL_MENU:

        selectedSignal = cursor;

        transmitSignal();

        break;

      case RECORD_BRAND:

        selectedBrand = cursor;

        state = RECORD_DEVICE;

        enterMenu();
        break;

      case RECORD_DEVICE:

        selectedDevice = cursor;

        state = RECORD_SIGNAL;

        enterMenu();
        break;

      case RECORD_SIGNAL:

        selectedSignal = cursor;

        startRecording();

        state = MAIN_MENU;

        enterMenu();
        break;
    }
  }
}

// ======================================
// SETUP
// ======================================

void setup() {

  Serial.begin(115200);

  pinMode(PIN_BTN_UP, INPUT_PULLUP);
  pinMode(PIN_BTN_DOWN, INPUT_PULLUP);
  pinMode(PIN_BTN_OK, INPUT_PULLUP);

  Wire.begin(
    PIN_OLED_SDA,
    PIN_OLED_SCL
  );

  display.begin();

  display.setContrast(255);

  irrecv.enableIRIn();
  irsend.begin();

  storage.begin("IRRemote", false);

  drawMessage("Universal Remote");

  delay(1200);

  enterMenu();
}

// ======================================
// MAIN LOOP
// ======================================

void loop() {

  switch (state) {

    case MAIN_MENU:

      drawMenu(
        "UNIVERSAL REMOTE",
        mainMenu,
        mainCount
      );

      handleNavigation(mainCount, MAIN_MENU);

      break;

    case BRAND_MENU:

      drawMenu(
        "SELECT BRAND",
        brands,
        BRAND_COUNT
      );

      handleNavigation(BRAND_COUNT, DEVICE_MENU);

      break;

    case DEVICE_MENU:

      drawMenu(
        "DEVICE TYPE",
        devices,
        DEVICE_COUNT
      );

      handleNavigation(DEVICE_COUNT, SIGNAL_MENU);

      break;

    case SIGNAL_MENU:

      drawMenu(
        "SAVED COMMANDS",
        signals,
        SIGNAL_COUNT
      );

      handleNavigation(SIGNAL_COUNT, MAIN_MENU);

      break;

    case RECORD_BRAND:

      drawMenu(
        "RECORD: BRAND",
        brands,
        BRAND_COUNT
      );

      handleNavigation(BRAND_COUNT, RECORD_DEVICE);

      break;

    case RECORD_DEVICE:

      drawMenu(
        "RECORD: DEVICE",
        devices,
        DEVICE_COUNT
      );

      handleNavigation(DEVICE_COUNT, RECORD_SIGNAL);

      break;

    case RECORD_SIGNAL:

      drawMenu(
        "SELECT COMMAND",
        signals,
        SIGNAL_COUNT
      );

      handleNavigation(SIGNAL_COUNT, MAIN_MENU);

      break;

    default:

      state = MAIN_MENU;

      enterMenu();

      break;
  }
}
