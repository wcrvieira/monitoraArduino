#include <WiFi.h>
#include <WiFiClient.h>
#include <WebServer.h>
#include <DHT.h>
#include "index.h"
#include "ThingSpeak.h"

WebServer server(80);

#define DHTPIN 32
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

#define TRIG_PIN 26
#define ECHO_PIN 27 // Corrigido: movido do GPIO 32 para evitar conflito com o DHT22

const char* ssid = "NOME_DA_REDE";
const char* password = "SENHA_DA_REDE";

unsigned long channelNumber = NÚMERO_CANAL;
const char* writeAPIKey = "CHAVE API";

WiFiClient client;

unsigned long lastThingSpeakUpdate = 0;
const unsigned long thingSpeakInterval = 20000; // 20 s (mínimo 15 s no plano gratuito)

unsigned long lastSensorRead = 0;
const unsigned long sensorInterval = 2000; // 2 s (respeita taxa de amostragem do DHT22)

float lastTemp = 0.0;
float lastHum = 0.0;
unsigned int lastDistanceCm = 0;

unsigned int readUltrasonicCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // Timeout de 30000 us (~5 m) evita travamento do loop
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0) {
    return lastDistanceCm;
  }
  return (unsigned int)(duration / 58);
}

void updateSensors() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (!isnan(t)) lastTemp = t;
  if (!isnan(h)) lastHum = h;

  lastDistanceCm = readUltrasonicCm();
}

void handleRoot() {
  server.send(200, "text/html", MAIN_page);
}

void XML_response() {
  String content = "<?xml version=\"1.0\" ?>";
  content += "<inputs>";
  content += "<analog>" + String((int)lastTemp) + "</analog>";
  content += "<analog>" + String((int)lastHum) + "</analog>";
  content += "<analog>" + String((int)lastDistanceCm) + "</analog>";
  content += "</inputs>";

  server.sendHeader("Cache-Control", "no-cache");
  server.send(200, "text/xml", content);
}

void setupWiFiNonBlocking(unsigned long timeoutMs = 15000) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  Serial.print("Conectando ao Wi-Fi ");
  Serial.println(ssid);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startAttempt < timeoutMs)) {
    delay(250);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nAviso: Wi-Fi ainda nao conectou. Servidor local iniciara mesmo assim.");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nInicializando Sketch...");

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  dht.begin();
  setupWiFiNonBlocking();
  ThingSpeak.begin(client);

  server.on("/", handleRoot);
  server.on("/readADC", XML_response);
  server.begin();
  Serial.println("HTTP server started");

  updateSensors();
}

void loop() {
  server.handleClient();

  unsigned long now = millis();

  if (now - lastSensorRead >= sensorInterval) {
    lastSensorRead = now;
    updateSensors();
  }

  if (WiFi.status() == WL_CONNECTED && (now - lastThingSpeakUpdate >= thingSpeakInterval)) {
    lastThingSpeakUpdate = now;

    ThingSpeak.setField(1, lastTemp);
    ThingSpeak.setField(2, lastHum);
    ThingSpeak.setField(3, (int)lastDistanceCm);

    int statusCode = ThingSpeak.writeFields(channelNumber, writeAPIKey);
    if (statusCode == 200) {
      Serial.println("Dados enviados com sucesso ao ThingSpeak!");
    } else {
      Serial.println("Erro ao enviar para o ThingSpeak. Codigo HTTP: " + String(statusCode));
    }
  }
}