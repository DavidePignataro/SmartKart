# 🏎️ Smart Kart

**Same kart, new heart.** Smart Kart turns a karting club's rental fleet into connected, customizable vehicles without replacing a single kart: each kart gets an ESP32 board with sensors and actuators, drivers sign in with a badge at the pit lane, and race control manages the safety flags remotely.

IoT project by **Davide Pignataro**, **Giuseppe Arcuti** and **Valerio Barra**.

---

## Table of contents

- [The problem](#the-problem)
- [The solution](#the-solution)
- [Architecture](#architecture)
- [Repository structure](#repository-structure)
- [Kart firmware](#kart-firmware)
- [Pit lane station (RFID login)](#pit-lane-station-rfid-login)
- [MQTT topics](#mqtt-topics)
- [Web dashboard](#web-dashboard)
- [Setup](#setup)
- [Future work](#future-work)
- [Authors](#authors)

---

## The problem

A typical karting club runs 10–20 karts on one or two tracks. The karts are all identical and don't adapt to the driver: there are no engine maps, no adjustments and no setup tailored to whoever is driving. Track safety still relies on flags waved by hand by the marshals.

## The solution

- **Automatic safety:** every kart has an LED flag light (green, yellow, red) that switches on its own based on the on-board sensors, or on command from race control.
- **Driver login:** at the pit lane the driver taps an RFID badge, and the system links them to the kart and to their profile.
- **Real-time telemetry:** the kart sends accelerations, estimated speed and lap times, which are stored for session analysis.
- **Remote tuning:** the dashboard sends commands to the kart, such as fuel pressure or a servo position.

---

## Architecture

```
 ┌──────────────┐    MQTT     ┌──────────────────┐            ┌─────────────────────┐
 │  Kart ESP32  │◄───────────►│                  │            │   AWS cloud         │
 │ sensors/LEDs │             │  MQTT broker +   │◄──────────►│   API Gateway       │
 └──────────────┘             │  backend server  │            │   Lambda, DynamoDB  │
 ┌──────────────┐    MQTT     │  (port 1883)     │            └──────────┬──────────┘
 │  Pit ESP32   │────────────►│                  │                       │ HTTPS
 │  RFID + LEDs │◄────────────│                  │            ┌──────────▼──────────┐
 └──────────────┘             └──────────────────┘            │  React dashboard    │
                                                              └─────────────────────┘
```

The karts and the pit lane station talk to an MQTT broker on the local network. The dashboard reads data and sends commands through a REST API on AWS.

> The MQTT broker, the backend server and the cloud functions are not part of this repository.

---

## Repository structure

```
SmartKart/
├── firmware/
│   ├── Kart/
│   │   ├── Kart.ino              # kart firmware
│   │   └── secrets.example.h     # credentials template
│   └── Box_Login/
│       ├── Box_Login.ino         # pit lane station firmware
│       └── secrets.example.h
├── kart-dashboard/               # React web dashboard
│   ├── public/
│   └── src/
│       ├── App.js                # list of telemetry readings
│       └── AdminPanel.js         # panel for sending commands to a kart
├── .gitignore
└── README.md
```

---

## Kart firmware

`firmware/Kart/Kart.ino` runs on an ESP32 mounted on the kart.

### Hardware

| Component                    | Purpose                                | ESP32 pin         |
|------------------------------|----------------------------------------|-------------------|
| Red / yellow / green LEDs    | On-board flag light                    | 32 / 33 / 13      |
| Servo motor                  | Remotely adjustable actuator           | 4                 |
| TM1637 4-digit display       | Shows the fuel pressure value          | CLK 27 · DIO 26   |
| Hall effect sensor           | Detects crossing the finish line       | 34 (analog)       |
| MPU6050 accelerometer        | Kart vibration and tilt                | I²C (SDA/SCL)     |

### How it works

**Flags: two modes**

- **Automatic:** the kart computes a moving average of the vibration measured by the MPU6050 over 500 samples.
  - High vibration, meaning the kart is moving: 🟢 green.
  - Medium vibration: 🟡 yellow.
  - Low vibration, meaning the kart is stopped: 🔴 red.
  - Kart tilted past the threshold, for example flipped over: 🔴 red.
- **Race control:** when a message with `"force": true` arrives on the `pista/global/flags` topic, the kart ignores its sensors and shows the color it was sent. With `"force": false` it goes back to automatic mode.

**Lap timing.** On startup the kart calibrates the Hall sensor. Every time it passes the magnet at the finish line it records a lap, with at least 3 seconds between crossings, and sends the lap time. Speed is estimated from the lap time and drops back to zero if no crossing is detected for 5 seconds.

**Telemetry.** Every 500 ms the kart publishes speed, acceleration on all three axes and the flag color. On each lap it also adds the lap time.

**Remote commands.** The kart accepts JSON commands of the form `{"action": "...", "value": N}`:

| `action`             | Effect                                      |
|----------------------|---------------------------------------------|
| `set_servo`          | Moves the servo to angle `value`            |
| `set_fuel_pressure`  | Shows `value` on the TM1637 display         |

On startup the three LEDs light up in sequence as a self-test.

---

## Pit lane station (RFID login)

`firmware/Box_Login/Box_Login.ino` runs on an ESP32 at the pit lane, with an MFRC522 RFID reader and an LED flag light.

| Component                    | ESP32 pin                     |
|------------------------------|-------------------------------|
| MFRC522 (SPI)                | SDA/SS 5 · RST 22             |
| Red / yellow / green LEDs    | 32 / 33 / 25                  |

- When a driver taps a badge, the station reads its UID and publishes it on `pista/box/login` together with the location (`pit_lane`). The backend looks up the UID in the driver database.
- The same badge is ignored for 3 seconds, so a single tap isn't sent more than once. Each valid read briefly flashes the yellow LED as confirmation.
- The pit lane light always shows the global track flag, so drivers waiting at the pits know the track status.

---

## MQTT topics

| Topic                          | Direction         | Payload                                                               |
|--------------------------------|-------------------|-----------------------------------------------------------------------|
| `pista/<KART_ID>/telemetria`   | Kart → server     | `speed`, `accel_x/y/z`, `flag_color`, plus `lap_time` on each lap     |
| `pista/<KART_ID>/comandi/#`    | Server → kart     | `{"action": "set_servo" \| "set_fuel_pressure", "value": N}`          |
| `pista/global/flags`           | Server → all      | `{"color": "green" \| "yellow" \| "red", "force": true \| false}`     |
| `pista/box/login`              | Pit lane → server | `{"pilot_id": "<badge UID>", "location": "pit_lane"}`                 |

`KART_ID` is set in the firmware (`kart_01` by default). The broker listens on port **1883**.

---

## Web dashboard

`kart-dashboard/` is a React app (Create React App) that talks to a REST API on AWS API Gateway.

- **Latest readings** (`App.js`): loads data from `GET /dati` and shows one card per reading, newest first. Each card shows the driver, kart, speed, lateral G-force, coordinates and time.
- **Command panel** (`AdminPanel.js`): sends a target fuel pressure to a kart via `POST /kart/<id>/command`.

The API address is set at the top of `src/App.js` and `src/AdminPanel.js`.

---

## Setup

### Firmware (Arduino IDE)

1. Install **ESP32** board support in the Arduino IDE.
2. Install these libraries from the Library Manager:
   - PubSubClient
   - ArduinoJson
   - ESP32Servo
   - TM1637Display
   - Adafruit MPU6050
   - Adafruit Unified Sensor
   - MFRC522
3. In each sketch folder, copy `secrets.example.h` to a new file named `secrets.h` and fill it in:
   ```cpp
   #define WIFI_SSID      "wifi-network-name"
   #define WIFI_PASSWORD  "wifi-password"
   #define MQTT_SERVER_IP "192.168.1.100"   // MQTT broker IP
   ```
   `secrets.h` is excluded from git, so passwords never end up in the repository.
4. Open `firmware/Kart/Kart.ino` or `firmware/Box_Login/Box_Login.ino` and upload it to the ESP32.
5. Open the Serial Monitor at **115200 baud** to see the connection status.

### Dashboard

Requires [Node.js](https://nodejs.org/) 18 or later.

```bash
cd kart-dashboard
npm install
npm start
```

The dashboard opens at http://localhost:3000. For a production build, run `npm run build`.

---

## Future work

- **Driver digital profile:** after login, the kart configures itself with the driver's preferred settings.
- **Machine learning:** analyze past sessions to give each driver personalized suggestions.
- **Connected tournaments:** competitions between different clubs with shared leaderboards.

---

## Authors
Davide Pignataro Giuseppe Arcuti Valerio Barra
