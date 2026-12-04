/*
 * PIT LANE STATION (RFID + FLAGS)
 * Hardware: ESP32 + MFRC522 (RFID) + 3 LED (Traffic Light)
 * Ruolo: 
 * 1. Legge il badge pilota e invia richiesta login/logout via MQTT.
 * 2. Mostra lo stato globale della bandiera (Verde/Gialla/Rossa).
 */

#include <SPI.h>
#include <MFRC522.h>
#include <WiFi.h>
#include "secrets.h"  // WIFI_SSID, WIFI_PASSWORD, MQTT_SERVER_IP (non versionato)
#include <PubSubClient.h>
#include <ArduinoJson.h>

// --- CONFIGURAZIONE WIFI/MQTT (Usa le stesse del Kart) ---

// --- PINOUT (Adatta se necessario) ---
#define SS_PIN  5  // SDA del modulo RFID
#define RST_PIN 22 // RST del modulo RFID

// LED Bandiere (Semaforo ai box)
const int LED_RED_PIN = 32;
const int LED_YELLOW_PIN = 33;
const int LED_GREEN_PIN = 25; 

// --- OGGETTI ---
MFRC522 rfid(SS_PIN, RST_PIN);
WiFiClient espClient;
PubSubClient client(espClient);

// Variabili per evitare letture multiple dello stesso badge
String lastReadUID = "";
unsigned long lastReadTime = 0;
const int READ_DELAY = 3000; // 3 secondi tra una lettura e l'altra

void setup_wifi() {
  delay(10);
  Serial.print("Connessione WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connesso - IP Box: ");
  Serial.println(WiFi.localIP());
}

void callback(char* topic, byte* payload, unsigned int length) {
  // Gestione Bandiere (Copia logica dal Kart per coerenza)
  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, payload);
  
  if (error) return;

  if (String(topic) == "pista/global/flags") {
    const char* color = doc["color"];
    Serial.print("🏳️ BANDIERA BOX: "); Serial.println(color);
    
    digitalWrite(LED_RED_PIN, LOW);
    digitalWrite(LED_YELLOW_PIN, LOW);
    digitalWrite(LED_GREEN_PIN, LOW);
    
    if (strcmp(color, "red") == 0) digitalWrite(LED_RED_PIN, HIGH);
    else if (strcmp(color, "yellow") == 0) digitalWrite(LED_YELLOW_PIN, HIGH);
    else if (strcmp(color, "green") == 0) digitalWrite(LED_GREEN_PIN, HIGH);
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Tentativo connessione MQTT Box... ");
    // ID univoco per il Box
    if (client.connect("ESP32_PitLane_Controller")) {
      Serial.println("CONNESSO!");
      // Sottoscrizione alle bandiere per mostrarle ai piloti in attesa
      client.subscribe("pista/global/flags");
    } else {
      Serial.print("Fallito rc="); Serial.print(client.state());
      Serial.println(" Riprovo tra 5s");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  SPI.begin(); 
  rfid.PCD_Init(); // Inizializza RFID

  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(LED_YELLOW_PIN, OUTPUT);
  pinMode(LED_GREEN_PIN, OUTPUT);
  
  // Test Luci all'avvio
  digitalWrite(LED_RED_PIN, HIGH); delay(500); digitalWrite(LED_RED_PIN, LOW);
  digitalWrite(LED_YELLOW_PIN, HIGH); delay(500); digitalWrite(LED_YELLOW_PIN, LOW);
  digitalWrite(LED_GREEN_PIN, HIGH); delay(500); digitalWrite(LED_GREEN_PIN, LOW);

  setup_wifi();
  client.setServer(MQTT_SERVER_IP, 1883);
  client.setCallback(callback);
  
  Serial.println("--- BOX STATION PRONTA: Passa un badge ---");
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  // --- LOGICA RFID ---
  // Se c'è una nuova carta E se il seriale è stato letto
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    
    String currentUID = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      currentUID += String(rfid.uid.uidByte[i] < 0x10 ? "0" : "");
      currentUID += String(rfid.uid.uidByte[i], HEX);
    }
    currentUID.toUpperCase();

    // Debounce: Evita di leggere la stessa carta 50 volte al secondo
    if (currentUID != lastReadUID || (millis() - lastReadTime > READ_DELAY)) {
      Serial.print("💳 TESSERA RILEVATA: "); Serial.println(currentUID);
      
      // Prepara il JSON per il backend
      StaticJsonDocument<200> doc;
      doc["pilot_id"] = currentUID; // Questo ID verrà cercato nel DB sqlite
      doc["location"] = "pit_lane";
      
      char buffer[200];
      serializeJson(doc, buffer);
      
      // Pubblica sul topic che il backend ascolta (vedi backend_server.py riga 179)
      client.publish("pista/box/login", buffer);
      
      // Feedback visivo rapido (lampeggio giallo)
      digitalWrite(LED_YELLOW_PIN, HIGH); delay(200); digitalWrite(LED_YELLOW_PIN, LOW);

      lastReadUID = currentUID;
      lastReadTime = millis();
    }
    
    // Ferma la comunicazione con la carta
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }
}