# 🏎️ Smart Kart

**Stesso kart, cuore nuovo.** Smart Kart trasforma i kart da noleggio di un club in mezzi connessi e personalizzabili, senza sostituire la flotta: ogni kart riceve una scheda ESP32 con sensori e attuatori, i piloti si identificano con un badge ai box e la direzione gara gestisce le bandiere di sicurezza da remoto.

Progetto IoT realizzato da **Davide Pignataro**, **Giuseppe Arcuti** e **Valerio Barra**.

---

## Indice

- [Il problema](#il-problema)
- [La soluzione](#la-soluzione)
- [Architettura](#architettura)
- [Struttura del repository](#struttura-del-repository)
- [Firmware del kart](#firmware-del-kart)
- [Stazione box (login RFID)](#stazione-box-login-rfid)
- [Topic MQTT](#topic-mqtt)
- [Dashboard web](#dashboard-web)
- [Installazione](#installazione)
- [Sviluppi futuri](#sviluppi-futuri)
- [Autori](#autori)

---

## Il problema

Un kart club tipico gestisce 10–20 kart e una o due piste. I mezzi sono tutti uguali e non si adattano al pilota: mancano mappature motore, regolazioni e un assetto pensato per chi guida. La sicurezza in pista si basa ancora sulle bandiere esposte a mano dai commissari.

## La soluzione

- **Sicurezza automatica:** ogni kart ha un semaforo a LED (verde, giallo, rosso) che si accende da solo in base ai sensori di bordo, oppure su comando della direzione gara.
- **Login del pilota:** ai box il pilota passa il suo badge RFID e il sistema lo associa al kart e al suo profilo.
- **Telemetria in tempo reale:** il kart invia accelerazioni, velocità stimata e tempi sul giro, che vengono salvati per l'analisi delle sessioni.
- **Parametri regolabili da remoto:** dalla dashboard si inviano comandi al kart, come la pressione della benzina o la posizione di un servo.

---

## Architettura

```
 ┌──────────────┐    MQTT     ┌──────────────────┐            ┌─────────────────────┐
 │  Kart ESP32  │◄───────────►│                  │            │   Cloud AWS         │
 │  sensori/LED │             │  Broker MQTT +   │◄──────────►│   API Gateway       │
 └──────────────┘             │  backend server  │            │   Lambda, DynamoDB  │
 ┌──────────────┐    MQTT     │  (porta 1883)    │            └──────────┬──────────┘
 │  Box ESP32   │────────────►│                  │                       │ HTTPS
 │  RFID + LED  │◄────────────│                  │            ┌──────────▼──────────┐
 └──────────────┘             └──────────────────┘            │  Dashboard React    │
                                                              └─────────────────────┘
```

Kart e stazione box parlano con un broker MQTT sulla rete locale. La dashboard legge i dati e invia i comandi tramite un'API REST su AWS.

> Il broker MQTT, il backend server e le funzioni cloud non fanno parte di questo repository.

---

## Struttura del repository

```
SmartKart/
├── firmware/
│   ├── Kart/
│   │   ├── Kart.ino              # firmware del kart
│   │   └── secrets.example.h     # modello per le credenziali
│   └── Box_Login/
│       ├── Box_Login.ino         # firmware della stazione box
│       └── secrets.example.h
├── kart-dashboard/               # dashboard web in React
│   ├── public/
│   └── src/
│       ├── App.js                # elenco dei rilevamenti di telemetria
│       └── AdminPanel.js         # pannello per inviare comandi al kart
├── .gitignore
└── README.md
```

---

## Firmware del kart

`firmware/Kart/Kart.ino` gira su un ESP32 montato sul kart.

### Hardware

| Componente                   | Funzione                               | Pin ESP32         |
|------------------------------|----------------------------------------|-------------------|
| LED rosso / giallo / verde   | Semaforo di bandiera a bordo           | 32 / 33 / 13      |
| Servomotore                  | Attuatore regolabile da remoto         | 4                 |
| Display TM1637 a 4 cifre     | Mostra il valore di pressione benzina  | CLK 27 · DIO 26   |
| Sensore a effetto Hall       | Rileva il passaggio sul traguardo      | 34 (analogico)    |
| Accelerometro MPU6050        | Vibrazioni e inclinazione del kart     | I²C (SDA/SCL)     |

### Come funziona

**Bandiere: due modalità**

- **Automatica:** il kart calcola la media mobile delle vibrazioni misurate dall'MPU6050 su 500 campioni.
  - Vibrazioni alte, cioè kart in movimento: 🟢 verde.
  - Vibrazioni medie: 🟡 giallo.
  - Vibrazioni basse, cioè kart fermo: 🔴 rosso.
  - Kart inclinato oltre la soglia, per esempio ribaltato: 🔴 rosso.
- **Direzione gara:** quando sul topic `pista/global/flags` arriva un messaggio con `"force": true`, il kart ignora i sensori e mostra il colore imposto. Con `"force": false` torna in automatico.

**Tempi sul giro.** All'avvio il kart calibra il sensore Hall. Ogni volta che passa sul magnete del traguardo registra il giro, con almeno 3 secondi tra un passaggio e l'altro, e invia il tempo. La velocità viene stimata dal tempo sul giro e torna a zero se per 5 secondi non arrivano nuovi passaggi.

**Telemetria.** Ogni 500 ms il kart pubblica velocità, accelerazioni sui tre assi e colore della bandiera. A ogni giro aggiunge anche il tempo sul giro.

**Comandi da remoto.** Il kart riceve comandi JSON nella forma `{"action": "...", "value": N}`:

| `action`             | Effetto                                     |
|----------------------|---------------------------------------------|
| `set_servo`          | Porta il servo all'angolo `value`           |
| `set_fuel_pressure`  | Mostra `value` sul display TM1637           |

All'avvio i tre LED si accendono in sequenza come test.

---

## Stazione box (login RFID)

`firmware/Box_Login/Box_Login.ino` gira su un ESP32 ai box, con un lettore RFID MFRC522 e un semaforo a LED.

| Componente                   | Pin ESP32                     |
|------------------------------|-------------------------------|
| MFRC522 (SPI)                | SDA/SS 5 · RST 22             |
| LED rosso / giallo / verde   | 32 / 33 / 25                  |

- Quando un pilota avvicina il badge, la stazione legge l'UID e lo pubblica su `pista/box/login` insieme alla posizione (`pit_lane`). Il backend cerca l'UID nel database dei piloti.
- Lo stesso badge viene ignorato per 3 secondi, così una lettura non viene inviata più volte. A ogni lettura valida il LED giallo lampeggia come conferma.
- Il semaforo dei box mostra sempre la bandiera globale della pista, così i piloti in attesa sanno lo stato della pista.

---

## Topic MQTT

| Topic                          | Direzione        | Contenuto                                                             |
|--------------------------------|------------------|-----------------------------------------------------------------------|
| `pista/<KART_ID>/telemetria`   | Kart → server    | `speed`, `accel_x/y/z`, `flag_color`, e a ogni giro `lap_time`        |
| `pista/<KART_ID>/comandi/#`    | Server → kart    | `{"action": "set_servo" \| "set_fuel_pressure", "value": N}`          |
| `pista/global/flags`           | Server → tutti   | `{"color": "green" \| "yellow" \| "red", "force": true \| false}`     |
| `pista/box/login`              | Box → server     | `{"pilot_id": "<UID badge>", "location": "pit_lane"}`                 |

Il `KART_ID` è impostato nel firmware (`kart_01` di default). Il broker è in ascolto sulla porta **1883**.

---

## Dashboard web

`kart-dashboard/` è un'app React (Create React App) che comunica con un'API REST su AWS API Gateway.

- **Ultimi rilevamenti** (`App.js`): legge i dati da `GET /dati` e mostra una scheda per ogni rilevamento, dal più recente. Ogni scheda riporta pilota, kart, velocità, forza G laterale, coordinate e orario.
- **Pannello comandi** (`AdminPanel.js`): invia a un kart la pressione della benzina desiderata con `POST /kart/<id>/command`.

L'indirizzo dell'API è definito in cima a `src/App.js` e `src/AdminPanel.js`.

---

## Installazione

### Firmware (Arduino IDE)

1. Installa il supporto per le schede **ESP32** nell'Arduino IDE.
2. Installa queste librerie dal Library Manager:
   - PubSubClient
   - ArduinoJson
   - ESP32Servo
   - TM1637Display
   - Adafruit MPU6050
   - Adafruit Unified Sensor
   - MFRC522
3. In ogni cartella dello sketch copia `secrets.example.h` in un nuovo file `secrets.h` e compilalo:
   ```cpp
   #define WIFI_SSID      "nome-rete-wifi"
   #define WIFI_PASSWORD  "password-wifi"
   #define MQTT_SERVER_IP "192.168.1.100"   // IP del broker MQTT
   ```
   `secrets.h` è escluso da git, quindi le password non finiscono sul repository.
4. Apri `firmware/Kart/Kart.ino` oppure `firmware/Box_Login/Box_Login.ino` e caricalo sull'ESP32.
5. Apri il Monitor seriale a **115200 baud** per vedere lo stato della connessione.

### Dashboard

Serve [Node.js](https://nodejs.org/) 18 o più recente.

```bash
cd kart-dashboard
npm install
npm start
```

La dashboard si apre su http://localhost:3000. Per la versione di produzione usa `npm run build`.

---

## Sviluppi futuri

- **Profilo digitale del pilota:** dopo il login il kart si configura da solo con le impostazioni preferite del pilota.
- **Machine learning:** analisi delle sessioni passate per dare a ogni pilota suggerimenti personalizzati.
- **Tornei connessi:** competizioni tra club diversi con classifiche condivise.

---

## Autori

| Nome                 |
|----------------------|
| **Davide Pignataro** |
| **Giuseppe Arcuti**  |
| **Valerio Barra**    |
