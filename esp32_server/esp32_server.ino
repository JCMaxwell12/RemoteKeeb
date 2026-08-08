#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "USB.h"
#include "USBHIDKeyboard.h"

#ifndef RGB_BUILTIN
  #define RGB_BUILTIN 48  // GPIO 48 on DevKitC-1, GPIO 38 on mini boards
#endif

#define DEVICE_NAME        "RemoteKeeb-ESP32"
#define PRESHARED_PASSWORD "secret_password"

#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

USBHIDKeyboard Keyboard;

BLEServer* pServer = NULL;
BLECharacteristic* pTxCharacteristic = NULL;
bool deviceConnected = false;
bool oldDeviceConnected = false;
bool isAuthenticated = false;

// LED Timing State
unsigned long flashTimer = 0;
bool isFlashing = false;
unsigned long blinkTimer = 0;
bool blinkState = false;

void triggerKeyFlash() {
  isFlashing = true;
  flashTimer = millis();
}

void updateStatusLED() {
  if (isFlashing) {
    if (millis() - flashTimer < 60) {
      neopixelWrite(RGB_BUILTIN, 100, 100, 100); // White
      return;
    } else {
      isFlashing = false;
    }
  }

  if (!deviceConnected) {
    if (millis() - blinkTimer >= 500) {
      blinkTimer = millis();
      blinkState = !blinkState;
    }
    neopixelWrite(RGB_BUILTIN, 0, 0, blinkState ? 40 : 0); // Blinking Blue
  } 
  else if (deviceConnected && !isAuthenticated) {
    neopixelWrite(RGB_BUILTIN, 40, 20, 0); // Yellow
  } 
  else if (deviceConnected && isAuthenticated) {
    neopixelWrite(RGB_BUILTIN, 0, 40, 0); // Green
  }
}

void sendResponse(String message) {
  if (deviceConnected && pTxCharacteristic) {
    pTxCharacteristic->setValue(message.c_str());
    pTxCharacteristic->notify();
  }
}

// Special Key Handler
void handleSpecialKey(String keyName) {
  // Basic Editing Keys
  if (keyName == "BACKSPACE")      Keyboard.write(KEY_BACKSPACE);
  else if (keyName == "ENTER" || keyName == "RETURN") Keyboard.write(KEY_RETURN);
  else if (keyName == "TAB")        Keyboard.write(KEY_TAB);
  else if (keyName == "ESC")        Keyboard.write(KEY_ESC);
  else if (keyName == "DELETE")     Keyboard.write(KEY_DELETE);
  else if (keyName == "INS")        Keyboard.write(KEY_INSERT);

  // Navigation Keys
  else if (keyName == "UP")         Keyboard.write(KEY_UP_ARROW);
  else if (keyName == "DOWN")       Keyboard.write(KEY_DOWN_ARROW);
  else if (keyName == "LEFT")       Keyboard.write(KEY_LEFT_ARROW);
  else if (keyName == "RIGHT")      Keyboard.write(KEY_RIGHT_ARROW);
  else if (keyName == "HOME")       Keyboard.write(KEY_HOME);
  else if (keyName == "END")        Keyboard.write(KEY_END);
  else if (keyName == "PGUP")       Keyboard.write(KEY_PAGE_UP);
  else if (keyName == "PGDN")       Keyboard.write(KEY_PAGE_DOWN);

  // System & Modifier Keys
  else if (keyName == "SUPER" || keyName == "WIN" || keyName == "GUI") Keyboard.write(KEY_LEFT_GUI);
  else if (keyName == "PRTSC")      Keyboard.write(KEY_PRINT_SCREEN);

  // Common Shortcuts
  else if (keyName == "CTRL_C") { Keyboard.press(KEY_LEFT_CTRL); Keyboard.press('c'); delay(10); Keyboard.releaseAll(); }
  else if (keyName == "CTRL_V") { Keyboard.press(KEY_LEFT_CTRL); Keyboard.press('v'); delay(10); Keyboard.releaseAll(); }
  else if (keyName == "CTRL_A") { Keyboard.press(KEY_LEFT_CTRL); Keyboard.press('a'); delay(10); Keyboard.releaseAll(); }
}

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    deviceConnected = true;
    isAuthenticated = false;
  }
  void onDisconnect(BLEServer* pServer) override {
    deviceConnected = false;
    isAuthenticated = false;
  }
};

class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String rxValue = pCharacteristic->getValue().c_str();
    if (rxValue.length() == 0) return;

    if (rxValue.startsWith("AUTH:")) {
      String providedPass = rxValue.substring(5);
      if (providedPass == PRESHARED_PASSWORD) {
        isAuthenticated = true;
        sendResponse("AUTH:OK");
      } else {
        isAuthenticated = false;
        sendResponse("AUTH:FAIL");
      }
    } 
    else if (!isAuthenticated) {
      sendResponse("ERR:UNAUTHENTICATED");
    } 
    else if (rxValue.startsWith("LIVE:")) {
      String data = rxValue.substring(5);
      Keyboard.print(data);
      triggerKeyFlash();
      sendResponse("ACK:LIVE");
    } 
    else if (rxValue.startsWith("KEY:")) {
      String keyName = rxValue.substring(4);
      handleSpecialKey(keyName);
      triggerKeyFlash();
      sendResponse("ACK:KEY");
    }
    else if (rxValue.startsWith("PRESET:")) {
      String data = rxValue.substring(7);
      Keyboard.print(data);
      triggerKeyFlash();
      sendResponse("ACK:PRESET_TYPED");
    } 
  }
};

void setup() {
  Serial.begin(115200);
  Keyboard.begin();
  USB.begin();

  BLEDevice::init(DEVICE_NAME);
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  pTxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_TX,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxCharacteristic->addDescriptor(new BLE2902());

  BLECharacteristic* pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_RX,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pRxCharacteristic->setCallbacks(new RxCallbacks());

  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();
}

void loop() {
  updateStatusLED();

  if (!deviceConnected && oldDeviceConnected) {
    delay(500);
    pServer->startAdvertising();
    oldDeviceConnected = deviceConnected;
  }
  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = deviceConnected;
  }
  delay(10);
}
