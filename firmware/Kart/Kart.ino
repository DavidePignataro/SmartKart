/*
 * CLIENT HARDWARE SMART KART (v15.0 - Race Control Slave)
 * * LOGICA DI CONTROLLO:
 * - Riceve "pista/global/flags".
 * - Se force == true (Direzione Gara): Ignora i sensori e usa quel colore.
 * - Se force == false (Auto): Usa i sensori locali (MPU) per decidere i LED.
 */

#include <WiFi.h>
#include "secrets.h"  // WIFI_SSID, WIFI_PASSWORD, MQTT_SERVER_IP (non versionato)
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include <TM1637Display.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>

// --- CONFIGURAZIONE ---
const char* KART_ID = "kart_01"; 

// --- PINOUT ---
const int LED_RED_PIN = 32;
const int LED_YELLOW_PIN = 33;
const int LED_GREEN_PIN = 13; 
const int SERVO_PIN = 4;
const int TM1637_CLK_PIN = 27;
const int TM1637_DIO_PIN = 26;
const int HALL_SENSOR_PIN = 34;

// --- OGGETTI ---
Servo mioServo;
TM1637Display display(TM1637_CLK_PIN, TM1637_DIO_PIN);
Adafruit_MPU6050 mpu;
WiFiClient espClient;
PubSubClient client(espClient);

// --- TARATURA ---
const int HALL_THRESHOLD_SENSITIVE = 10; 
const float TH_RED_MAX = 1.00;    
const float TH_YELLOW_MAX = 1.30; 
const float TILT_LIMIT = 4.0; 

// --- VARIABILI GLOBALI ---
int hallBaseline = 0;
unsigned long lastLapTimestamp = 0;
bool isLapSensorActive = false; 
float currentSpeed = 0.0; 
int g_fuelPressure = 0;
int g_servoAngle = 90;

// Media Mobile
const int NUM_SAMPLES = 500;     
float samples[NUM_SAMPLES];     
int sampleIndex = 0;            
float vibrationAverage = 0.0;   

// --- RACE CONTROL OVERRIDE ---
bool overrideActive = false;
String overrideColor = "green";

// --- FUNZIONI ---

void setup_wifi() {
  Serial.print("WiFi...");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500); Serial.print("."); retry++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ WiFi OK");
  } else {
    Serial.println("\n❌ Errore WiFi");
  }
}

void sendTelemetry(bool isLap, float lapTime, float ax, float ay, float az, String status) {
  StaticJsonDocument<350> doc;
  
  doc["speed"] = currentSpeed;
  doc["accel_x"] = ax; doc["accel_y"] = ay; doc["accel_z"] = az;
  
  // Inviamo lo stato corrente (se siamo in override, lo stato è "FORCED_xxx")
  if (overrideActive) doc["flag_color"] = overrideColor;
  else doc["flag_color"] = status;
  
  if (isLap) {
    doc["lap_time"] = lapTime;
    doc["sim_fuel"] = 1.5; doc["sim_tires"] = 0.8;
  }
  
  char buffer[350];
  serializeJson(doc, buffer);
  client.publish(("pista/" + String(KART_ID) + "/telemetria").c_str(), buffer);
  if(isLap) Serial.println("📤 Giro inviato!");
}

void applyLeds(String color) {
  digitalWrite(LED_RED_PIN, LOW); 
  digitalWrite(LED_YELLOW_PIN, LOW); 
  digitalWrite(LED_GREEN_PIN, LOW);

  if (color == "red") digitalWrite(LED_RED_PIN, HIGH);
  else if (color == "yellow") digitalWrite(LED_YELLOW_PIN, HIGH);
  else if (color == "green") digitalWrite(LED_GREEN_PIN, HIGH);
}

void checkSensors() {
  int hallVal = analogRead(HALL_SENSOR_PIN);
  sensors_event_t a, g, temp;
  float ax=0, ay=0, az=9.8; 
  if (mpu.getAccelerometerRange() >= 0) { 
      mpu.getEvent(&a, &g, &temp);
      ax = a.acceleration.x; ay = a.acceleration.y; az = a.acceleration.z;
  }

  // --- 1. LOGICA LED (Override vs Local) ---
  String currentFlag = "green";

  if (overrideActive) {
      // MODALITÀ RACE CONTROL (WebApp decide)
      currentFlag = overrideColor;
      applyLeds(overrideColor);
  } else {
      // MODALITÀ AUTO (MPU decide)
      float rawVibration = abs(sqrt(ax*ax + ay*ay + az*az) - 9.81);
      samples[sampleIndex] = rawVibration;
      sampleIndex = (sampleIndex + 1) % NUM_SAMPLES; 
      float sum = 0; for (int i = 0; i < NUM_SAMPLES; i++) sum += samples[i];
      vibrationAverage = sum / NUM_SAMPLES;

      if (abs(az) < TILT_LIMIT) currentFlag = "red"; 
      else if (vibrationAverage <= TH_RED_MAX) currentFlag = "red"; 
      else if (vibrationAverage <= TH_YELLOW_MAX) currentFlag = "yellow"; 
      else currentFlag = "green"; 
      
      applyLeds(currentFlag);
  }

  // --- 2. LOGICA GIRO ---
  int diff = abs(hallVal - hallBaseline);
  if (diff > HALL_THRESHOLD_SENSITIVE) {
    if (!isLapSensorActive) {
      unsigned long now = millis();
      if (now - lastLapTimestamp > 3000) {
        float lapTime = (now - lastLapTimestamp) / 1000.0;
        currentSpeed = (lapTime > 0) ? (10.0 / lapTime) * 5.0 : 0; 
        lastLapTimestamp = now;
        Serial.println("🏁 GIRO!");
        sendTelemetry(true, lapTime, ax, ay, az, currentFlag); 
      }
      isLapSensorActive = true;
    }
  } else {
    isLapSensorActive = false;
  }
  
  if (millis() - lastLapTimestamp > 5000) currentSpeed = 0;

  static unsigned long lastTelem = 0;
  if (millis() - lastTelem > 500) {
    sendTelemetry(false, 0, ax, ay, az, currentFlag);
    lastTelem = millis();
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  char msg[length+1]; memcpy(msg, payload, length); msg[length] = '\0';
  StaticJsonDocument<300> doc; deserializeJson(doc, msg);
  
  if (String(topic).indexOf("/comandi") > 0) {
    const char* action = doc["action"];
    int val = doc["value"];
    if (strcmp(action, "set_servo") == 0) mioServo.write(val);
    else if (strcmp(action, "set_fuel_pressure") == 0) display.showNumberDec(val, false);
  }

  // --- GESTIONE BANDIERE (Override) ---
  if (String(topic) == "pista/global/flags") {
    // Leggiamo se il server impone un "force"
    bool force = doc["force"];
    const char* color = doc["color"];
    
    if (force) {
        overrideActive = true;
        overrideColor = String(color);
        Serial.print("👮 FORCE MODE: "); Serial.println(overrideColor);
    } else {
        overrideActive = false;
        // Serial.println("🔄 AUTO MODE");
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    if (client.connect(("ESP32_Kart_" + String(KART_ID)).c_str())) {
      Serial.println("MQTT OK");
      client.subscribe(("pista/" + String(KART_ID) + "/comandi/#").c_str());
      client.subscribe("pista/global/flags"); 
    } else {
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n--- AVVIO KART (v15.0 - Race Control) ---");

  pinMode(LED_RED_PIN, OUTPUT); pinMode(LED_YELLOW_PIN, OUTPUT); pinMode(LED_GREEN_PIN, OUTPUT);
  for (int i=0; i<NUM_SAMPLES; i++) samples[i] = 0.0;

  digitalWrite(LED_RED_PIN, HIGH); delay(200); digitalWrite(LED_RED_PIN, LOW);
  digitalWrite(LED_YELLOW_PIN, HIGH); delay(200); digitalWrite(LED_YELLOW_PIN, LOW);
  digitalWrite(LED_GREEN_PIN, HIGH); delay(200); digitalWrite(LED_GREEN_PIN, LOW);

  display.setBrightness(0x0f); display.showNumberDec(0);
  mioServo.attach(SERVO_PIN); mioServo.write(90);

  if (!mpu.begin()) Serial.println("⚠️ MPU Fail");
  else { mpu.setAccelerometerRange(MPU6050_RANGE_8_G); mpu.setFilterBandwidth(MPU6050_BAND_21_HZ); }
  
  pinMode(HALL_SENSOR_PIN, INPUT);
  long sum = 0; 
  Serial.print("Calibrazione Hall...");
  for(int i=0; i<20; i++) { sum += analogRead(HALL_SENSOR_PIN); delay(50); }
  hallBaseline = sum / 20; Serial.println(hallBaseline);

  setup_wifi();
  client.setServer(MQTT_SERVER_IP, 1883);
  client.setCallback(callback);
  
  lastLapTimestamp = millis();
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();
  checkSensors();
}








