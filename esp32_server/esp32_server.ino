#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "USB.h"
#include "USBHIDKeyboard.h"

// Pin definition: ESP32-S3 DevKits usually define RGB_BUILTIN (GPIO 48 or GPIO 38).
// If your board variant doesn't define it automatically, set your pin here:
#ifndef RGB_BUILTIN
  #define RGB_BUILTIN 48  // Common default for ESP32-S3 DevKitC-1
#endif

// --- CONFIGURATION ---
#define DEVICE_NAME        "RemoteKeeb-ESP32"
#define PRESHARED_PASSWORD "secret_password"

// Nordic UART Service (NUS) UUIDs
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// USB Keyboard
USBHIDKeyboard Keyboard;

// Global State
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

// Trigger brief LED flash when a key is typed
void triggerKeyFlash() {
  isFlashing = true;
  flashTimer = millis();
}

// Non-blocking LED update function
void updateStatusLED() {
  // 1. Handle Keystroke Flash (White)
  if (isFlashing) {
    if (millis() - flashTimer < 60) {
      neopixelWrite(RGB_BUILTIN, 100, 100, 100); // Flash White
      return;
    } else {
      isFlashing = false; // Flash finished
    }
  }

  // 2. Disconnected Mode: Blinking Blue
  if (!deviceConnected) {
    if (millis() - blinkTimer >= 500) {
      blinkTimer = millis();
      blinkState = !blinkState;
    }
    if (blinkState) {
      neopixelWrite(RGB_BUILTIN, 0, 0, 40); // Soft Blue
    } else {
      neopixelWrite(RGB_BUILTIN, 0, 0, 0);  // Off
    }
  } 
  // 3. Connected but Unauthenticated Mode: Solid Yellow
  else if (deviceConnected && !isAuthenticated) {
    neopixelWrite(RGB_BUILTIN, 40, 20, 0); // Yellow/Orange
  } 
  // 4. Authenticated & Ready Mode: Solid Green
  else if (deviceConnected && isAuthenticated) {
    neopixelWrite(RGB_BUILTIN, 0, 40, 0); // Green
  }
}

// Send BLE notifications back to Python client
void sendResponse(String message) {
  if (deviceConnected && pTxCharacteristic) {
    pTxCharacteristic->setValue(message.c_str());
    pTxCharacteristic->notify();
  }
}

// BLE Server Connection Callbacks
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    deviceConnected = true;
    isAuthenticated = false;
    Serial.println("[BLE] Client Connected.");
  }

  void onDisconnect(BLEServer* pServer) override {
    deviceConnected = false;
    isAuthenticated = false;
    Serial.println("[BLE] Client Disconnected.");
  }
};

// BLE Data Receiver Callbacks
class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String rxValue = pCharacteristic->getValue().c_str();
    if (rxValue.length() == 0) return;

    // Authentication Command
    if (rxValue.startsWith("AUTH:")) {
      String providedPass = rxValue.substring(5);
      if (providedPass == PRESHARED_PASSWORD) {
        isAuthenticated = true;
        sendResponse("AUTH:OK");
        Serial.println("[AUTH] Success");
      } else {
        isAuthenticated = false;
        sendResponse("AUTH:FAIL");
        Serial.println("[AUTH] Failed");
      }
    } 
    else if (!isAuthenticated) {
      sendResponse("ERR:UNAUTHENTICATED");
    } 
    // Live Typing Command
    else if (rxValue.startsWith("LIVE:")) {
      String data = rxValue.substring(5);
      Keyboard.print(data);
      triggerKeyFlash(); // Flash LED on keypress
      sendResponse("ACK:LIVE");
    } 
    // Preset Typing Command
    else if (rxValue.startsWith("PRESET:")) {
      String data = rxValue.substring(7);
      Keyboard.print(data);
      triggerKeyFlash(); // Flash LED on keypress
      sendResponse("ACK:PRESET_TYPED");
    } 
    else {
      sendResponse("ERR:UNKNOWN_CMD");
    }
  }
};

void setup() {
  Serial.begin(115200);

  // Initialize USB HID Keyboard
  Keyboard.begin();
  USB.begin();

  // Initialize BLE
  BLEDevice::init(DEVICE_NAME);
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  // TX Characteristic
  pTxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_TX,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxCharacteristic->addDescriptor(new BLE2902());

  // RX Characteristic
  BLECharacteristic* pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_RX,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pRxCharacteristic->setCallbacks(new RxCallbacks());

  pService->start();

  // BLE Advertising Setup
  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("[Ready] ESP32-S3 Remote Keeb initialized.");
}

void loop() {
  // Update LED State (Non-blocking)
  updateStatusLED();

  // Restart Advertising on disconnection
  if (!deviceConnected && oldDeviceConnected) {
    delay(500);
    pServer->startAdvertising();
    Serial.println("[BLE] Restarting Advertising...");
    oldDeviceConnected = deviceConnected;
  }

  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = deviceConnected;
  }

  delay(10);
}
