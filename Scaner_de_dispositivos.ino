#include <Arduino.h>           // Librería base de Arduino
#include <BLEDevice.h>         // Librería para manejar BLE en ESP32
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include "BluetoothSerial.h"    // Librería para Bluetooth clásico
#include "WiFi.h"               // Librería para WiFi

// ---------------- Inicialización ----------------
BluetoothSerial SerialBT;       // Instancia para Bluetooth clásico
BLEScan* pBLEScan;              // Instancia para escaneo BLE

// Estructura para almacenar información de dispositivos detectados
struct Dispositivo {
  String mac;                   // Dirección MAC
  String nombre;                // Nombre del dispositivo
  String tipo;                  // Tipo (celular, IoT, PC, etc.)
  int rssi;                     // Intensidad de señal
  unsigned long lastSeen;       // Última vez detectado
};

#define MAX_DISPOSITIVOS 50
Dispositivo dispositivos[MAX_DISPOSITIVOS]; // Array de dispositivos detectados
int totalDispositivos = 0;                   // Contador

// ---------------- Funciones auxiliares ----------------

// Verifica si el dispositivo ya existe y actualiza lastSeen
bool existeDispositivo(String mac) {
  for (int i = 0; i < totalDispositivos; i++) {
    if (dispositivos[i].mac == mac) {
      dispositivos[i].lastSeen = millis();
      return true;
    }
  }
  return false;
}

// Actualiza un dispositivo existente con nuevos datos
void actualizarDispositivo(String mac, String nombre, String tipo, int rssi) {
  for (int i = 0; i < totalDispositivos; i++) {
    if (dispositivos[i].mac == mac) {
      dispositivos[i].rssi = rssi;
      if (nombre != "") dispositivos[i].nombre = nombre;
      if (tipo != "") dispositivos[i].tipo = tipo;
      dispositivos[i].lastSeen = millis();
      return;
    }
  }
}

// Agrega un nuevo dispositivo al array o actualiza si ya existe
void agregarDispositivo(String mac, String nombre, String tipo, int rssi) {
  if (existeDispositivo(mac)) {
    actualizarDispositivo(mac, nombre, tipo, rssi);
    return;
  }

  if (totalDispositivos < MAX_DISPOSITIVOS) {
    dispositivos[totalDispositivos++] = {mac, nombre, tipo, rssi, millis()};
    Serial.printf("%s | MAC: %s | Tipo: %s | RSSI: %d\n",
                  nombre.c_str(), mac.c_str(), tipo.c_str(), rssi);
  }
}

// ---------------- Heurísticas ----------------

// Intenta determinar tipo de dispositivo BLE según nombre y MAC
String heuristicaBLE(String nombre, String mac) {
  String tipo = "BLE posible dispositivo";
  nombre.toLowerCase();

  // Por nombre
  if (nombre.indexOf("iphone") >= 0 || nombre.indexOf("android") >= 0) tipo = "Celular/Tablet";
  else if (nombre.indexOf("watch") >= 0 || nombre.indexOf("band") >= 0) tipo = "Smartwatch";
  else if (nombre.indexOf("airpods") >= 0 || nombre.indexOf("head") >= 0 || nombre.indexOf("ear") >= 0) tipo = "Auricular/Altavoz";

  // Por prefijo de MAC
  String prefix = mac.substring(0, 8);
  if (prefix == "c4:30:18") tipo = "Xiaomi (posible celular/IoT)";
  else if (prefix == "3d:b3:94") tipo = "Samsung (posible celular/Tablet)";
  else if (prefix == "e0:9d:13") tipo = "Apple (iPhone/iPad/AirPods)";

  return tipo;
}

// Intenta determinar tipo de dispositivo WiFi según SSID y MAC
String heuristicaWiFi(String ssid, String mac) {
  String tipo = "WiFi posible dispositivo";
  ssid.toLowerCase();

  if (ssid.indexOf("iphone") >= 0 || ssid.indexOf("android") >= 0) tipo = "Celular/Tablet";
  else if (ssid.indexOf("windows") >= 0 || ssid.indexOf("laptop") >= 0) tipo = "Laptop/PC";
  else if (ssid.indexOf("esp") >= 0 || ssid.indexOf("iot") >= 0) tipo = "Dispositivo IoT";

  String prefix = mac.substring(0, 8);
  if (prefix == "3c:5a:b4") tipo = "Apple (celular/Tablet)";
  else if (prefix == "fc:db:b3") tipo = "Samsung (celular/Tablet)";
  else if (prefix == "5c:cf:7f") tipo = "Laptop/PC";

  return tipo;
}

// ---------------- BLE ----------------

// Callback para procesar cada dispositivo BLE detectado
class MiCallback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertisedDevice) {
    String nombre = advertisedDevice.getName().c_str();
    if (nombre == "" && advertisedDevice.haveServiceData()) {
      nombre = advertisedDevice.getServiceData().c_str();
    }
    String tipo = heuristicaBLE(nombre, advertisedDevice.getAddress().toString().c_str());

    agregarDispositivo(advertisedDevice.getAddress().toString().c_str(),
                       (nombre != "" ? nombre : "(BLE sin nombre)"),
                       tipo,
                       advertisedDevice.getRSSI());
  }
};

// ---------------- Bluetooth clásico ----------------
void btClassicCallback(BTAdvertisedDevice* device) {
  String nombre = device->getName().c_str();
  String mac = device->getAddress().toString().c_str();
  uint32_t cod = device->getCOD(); // Código de clase
  String tipo = "Classic posible dispositivo";

  uint8_t major = (cod & 0x1F00) >> 8; // Clase mayor
  switch (major) {
    case 0x01: tipo = "Computadora/PC"; break;
    case 0x02: tipo = "Teléfono"; break;
    case 0x03: tipo = "LAN/Red"; break;
    case 0x04: tipo = "Audio/Video"; break;
    case 0x05: tipo = "Periférico"; break;
    case 0x06: tipo = "Cámara/Imagen"; break;
    case 0x07: tipo = "Wearable"; break;
  }

  agregarDispositivo(mac, (nombre != "" ? nombre : "(Classic sin nombre)"), tipo, 0);
}

void btClassicScan() {
  SerialBT.discoverAsync(btClassicCallback); // Escanea Bluetooth clásico de forma asíncrona
}

// ---------------- WiFi ----------------
void wifiScan() {
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    String mac = WiFi.BSSIDstr(i);
    int rssi = WiFi.RSSI(i);
    String tipo = heuristicaWiFi(ssid, mac);

    agregarDispositivo(mac, ssid, tipo, rssi);
  }
  WiFi.scanDelete(); // Limpiar resultados
}

// ---------------- Setup ----------------
void setup() {
  Serial.begin(115200);
  Serial.println("Iniciando radar inteligente de equipos electrónicos...");

  // BLE
  BLEDevice::init("");
  pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MiCallback());
  pBLEScan->setActiveScan(true);
  pBLEScan->start(0, nullptr, false);

  // Bluetooth clásico
  SerialBT.begin("ESP32_Classic");

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
}

// ---------------- Loop ----------------
void loop() {
  static unsigned long lastScan = 0;
  static bool scanBT = true;

  // Alterna escaneo Classic y WiFi cada 5 segundos
  if (millis() - lastScan > 5000) {
    if (scanBT) btClassicScan();
    else wifiScan();
    scanBT = !scanBT;
    lastScan = millis();
  }

  delay(1000);
}
