#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP32Servo.h>

// --- WIFI
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// --- CANAL A: TELEMETRIA
const char* TS_TEL_WRITE_KEY = "I3TPXBJN5L1QZX6X";
const char* TS_UPDATE_URL    = "https://api.thingspeak.com/update";

// --- CANAL B: COMANDOS
const long CMD_CHANNEL_ID = 3271355;

// --- HARDWARE PINS
const int LED_PIN = 12;      // Bomba de riego
const int ADC_TEMP_PIN = 34; // Sensor de Temperatura
const int ADC_HUM_PIN = 35;  // Sensor de Humedad
const int SERVO_PIN = 13;    // Ventana de ventilación

// --- OBJETOS
Servo ventanaServo;

// --- ESTADO
bool EstadoBomba = false;
int EstadoVentana = 0; // 0 = cerrada, 90 = abierta

// --- TIMERS
unsigned long ultimoEnvioMs = 0;
const unsigned long ENVIO_CADA_MS = 25000;

unsigned long ultimaLecturaCmdMs = 0;
const unsigned long LECTURA_CMD_CADA_MS = 10000;

int campoALeer = 1; // alternaremos entre campo 1 y 2

void wifiConnect() {
  Serial.print("Conectando a WiFi");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK. IP: " + WiFi.localIP().toString());
}

float leerTemperatura() {
  int raw = analogRead(ADC_TEMP_PIN);
  return (raw / 4095.0f) * 50.0f; // escala 0..50 ºC
}

float leerHumedad() {
  int raw = analogRead(ADC_HUM_PIN);
  return (raw / 4095.0f) * 100.0f; // escala 0..100 %
}

void aplicarBomba(bool on) {
  EstadoBomba = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

void aplicarVentana(int grados) {
  EstadoVentana = grados;
  ventanaServo.write(grados);
}

// funcion modificada para leer diferentes campos (field1 = Bomba, field2 = Ventana)
int leerComandoRemoto(int field) {
  if (WiFi.status() != WL_CONNECTED) wifiConnect();

  // usamos HTTP 
  String url = "http://api.thingspeak.com/channels/" + String(CMD_CHANNEL_ID) + "/fields/" + String(field) + "/last.txt";

  HTTPClient http;
  http.begin(url);
  int httpCode = http.GET();
  String payload = http.getString();
  http.end();

  if (httpCode != 200) {
    Serial.printf("Error leyendo Field %d: HTTP %d (¿Canal privado?)\n", field, httpCode);
    return -1;
  }

  payload.trim();
  if (payload.length() == 0) {
    Serial.printf("Field %d está vacío. Envía un comando desde la web primero.\n", field);
    return -1;
  }

  return payload.toInt(); 
}

bool enviarTelemetria(float tempC, int bomba, float humedad, int ventana) {
  if (WiFi.status() != WL_CONNECTED) wifiConnect();

  // enviamos 4 campos al canal de telemetria
  String url = String(TS_UPDATE_URL) +
               "?api_key=" + TS_TEL_WRITE_KEY +
               "&field1=" + String(tempC, 2) +
               "&field2=" + String(bomba) +
               "&field3=" + String(humedad, 2) +
               "&field4=" + String(ventana);

  HTTPClient http;
  http.begin(url);
  int httpCode = http.GET();
  String resp = http.getString();
  http.end();

  if (httpCode == 200 && resp.toInt() > 0) {
    Serial.printf("Telemetría OK | Temp: %.2fºC | Hum: %.2f%% | Bomba: %d | Ventana: %dº\n", tempC, humedad, bomba, ventana);
    return true;
  }
  Serial.println("Telemetría ERROR | HTTP=" + String(httpCode));
  return false;
}

void setup() {
  Serial.begin(115200);

  // configurar hardware
  pinMode(LED_PIN, OUTPUT);
  aplicarBomba(false);
  
  ventanaServo.attach(SERVO_PIN);
  aplicarVentana(0); // empezamos con la ventana cerrada

  wifiConnect();
  Serial.println("Invernadero Iniciado. Telemetría cada 25s. Comandos cada 10s.");
}

void loop() {
  unsigned long now = millis();

  // 1) leer comandos remotos (alternando campos para no saturar)
  if (now - ultimaLecturaCmdMs >= LECTURA_CMD_CADA_MS) {
    ultimaLecturaCmdMs = now;

    int valor = leerComandoRemoto(campoALeer);
    
    if (valor != -1) {
      if (campoALeer == 1) { // logica de la Bomba
        bool nuevo = (valor == 1);
        if (nuevo != EstadoBomba) {
          Serial.println("-> Comando Bomba: " + String(nuevo ? "ON" : "OFF"));
          aplicarBomba(nuevo);
        }
      } 
      else if (campoALeer == 2) { // logica de la Ventana
        if (valor != EstadoVentana) {
          Serial.println("-> Comando Ventana: " + String(valor) + " grados");
          aplicarVentana(valor);
        }
      }
    }

    // cambiamos de campo para la proxima vez
    campoALeer = (campoALeer == 1) ? 2 : 1;
  }

  // 2) enviar telemetria
  if (now - ultimoEnvioMs >= ENVIO_CADA_MS) {
    ultimoEnvioMs = now;
    float temp = leerTemperatura();
    float hum = leerHumedad();
    enviarTelemetria(temp, EstadoBomba ? 1 : 0, hum, EstadoVentana);
  }
}