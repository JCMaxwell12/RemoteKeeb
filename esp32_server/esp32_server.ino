#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "USB.h"
#include "USBHIDKeyboard.h"

// --- CONFIGURATION ---
#define DEVICE_NAME        "RemoteKeeb-ESP32"
#define PRESHARED_PASSWORD "secret_password" // Change this to your password

// Nordic UART Service (NUS) UUIDs
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// USB Keyboard object (For ESP32-S2 / ESP32-S3)
USBHIDKeyboard Keyboard;

// Global State
BLEServer* pServer = NULL;
BLECharacteristic* pTxCharacteristic = NULL;
bool deviceConnected = false;
bool oldDeviceConnected = false;
bool isAuthenticated = false;

// Function to send text responses back to the Python client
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
    isAuthenticated = false; // Reset auth on new connection
    Serial.println("[BLE] Client Connected. Waiting for authentication...");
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

    Serial.print("[BLE Received]: ");
    Serial.println(rxValue);

    // Command Parsing
    if (rxValue.startsWith("AUTH:")) {
      String providedPass = rxValue.substring(5);
      if (providedPass == PRESHARED_PASSWORD) {
        isAuthenticated = true;
        sendResponse("AUTH:OK");
        Serial.println("[AUTH] Authentication Successful!");
      } else {
        isAuthenticated = false;
        sendResponse("AUTH:FAIL");
        Serial.println("[AUTH] Authentication Failed!");
      }
    } 
    else if (!isAuthenticated) {
      sendResponse("ERR:UNAUTHENTICATED");
      Serial.println("[REJECTED] Action blocked: Not authenticated.");
    } 
    else if (rxValue.startsWith("LIVE:")) {
      // Live typing single character or raw key stream
      String data = rxValue.substring(5);
      Keyboard.print(data);
      sendResponse("ACK:LIVE");
    } 
    else if (rxValue.startsWith("PRESET:")) {
      // Predefined string typing
      String data = rxValue.substring(7);
      Keyboard.print(data);
      sendResponse("ACK:PRESET_TYPED");
      Serial.print("[USB Keybaord Typed]: ");
      Serial.println(data);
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

  // Create BLE Server
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  // Create BLE Service
  BLEService* pService = pServer->createService(SERVICE_UUID);

  // Create TX Characteristic (ESP32 -> Client notifications)
  pTxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_TX,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxCharacteristic->addDescriptor(new BLE2902());

  // Create RX Characteristic (Client -> ESP32 writes)
  BLECharacteristic* pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_RX,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pRxCharacteristic->setCallbacks(new RxCallbacks());

  // Start Service
  pService->start();

  // Start Advertising
  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06); // Functions for iPhone connection issues
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("[Ready] BLE Keyboard Server running. Waiting for connections...");
}

void loop() {
  // Re-enable advertising if client disconnects
  if (!deviceConnected && oldDeviceConnected) {
    delay(500); // Give the Bluetooth stack time to get ready
    pServer->startAdvertising();
    Serial.println("[BLE] Restarted Advertising");
    oldDeviceConnected = deviceConnected;
  }

  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = deviceConnected;
  }

  delay(10);
}
