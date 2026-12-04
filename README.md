# Smart Kart

Progetto IoT: kart con ESP32, stazione box con lettore RFID per il login dei piloti e dashboard web.

## Struttura

```
firmware/
  Kart/          sketch ESP32 del kart (MPU6050, servo, display TM1637, MQTT)
  Box_Login/     sketch ESP32 della stazione box (badge RFID MFRC522, MQTT)
kart-dashboard/  dashboard React (dati e pannello admin via API AWS)
```

## Firmware

1. In ogni cartella dello sketch copia `secrets.example.h` in `secrets.h` e inserisci WiFi e IP del broker MQTT.
   `secrets.h` non viene caricato su git.
2. Apri `Kart/Kart.ino` o `Box_Login/Box_Login.ino` con l'Arduino IDE.
3. Librerie richieste: PubSubClient, ArduinoJson, ESP32Servo, TM1637Display, Adafruit MPU6050, Adafruit Unified Sensor, MFRC522.

## Dashboard

```bash
cd kart-dashboard
npm install
npm start
```
