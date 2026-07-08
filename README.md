# ADXL345 MQTT Publisher — ESP32-S3-WROOM

Stream real-time 3-axis accelerometer data from an **ADXL345** sensor over **WiFi** to any **MQTT broker** using an **ESP32-S3-WROOM** development board.

---

## What It Does

```
ADXL345 ──I2C──▶ ESP32-S3 ──WiFi──▶ MQTT Broker ──▶ Any Subscriber
                                     (test.mosquitto.org)  (MQTT Explorer, Node-RED, etc.)
```

- Reads X, Y, Z acceleration values from ADXL345 over I2C every 100 ms
- Publishes a JSON payload to an MQTT topic every 100 ms
- Automatically reconnects to WiFi and broker if the connection drops

**Published payload example:**
```json
{"x": 14, "y": -5, "z": 243}
```

> Raw values in LSB units. At ±2g range: 1 LSB ≈ 3.9 mg. Divide by ~256 to get g-force.

---

## Hardware

| Component | Part |
|-----------|------|
| Microcontroller | ESP32-S3-WROOM-1 |
| Accelerometer | ADXL345 breakout board |

### Wiring

| ADXL345 Pin | ESP32-S3 Pin | Notes |
|-------------|--------------|-------|
| VCC | 3.3V | Do NOT use 5V |
| GND | GND | |
| SDA | GPIO 8 | I2C data |
| SCL | GPIO 9 | I2C clock |
| SDO | GND | Sets I2C address to 0x53 |
| CS | 3.3V | Enables I2C mode (disables SPI) |

---

## Software Requirements

### Arduino IDE Setup
1. Install **ESP32 board package** — File → Preferences → add URL:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
   Then Tools → Board Manager → search "esp32" → install

2. Select board: **Tools → Board → ESP32 Arduino → ESP32S3 Dev Module**

### Libraries (Tools → Manage Libraries)
| Library | Author | Purpose |
|---------|--------|---------|
| PubSubClient | Nick O'Leary | MQTT client |
| Wire | Built-in | I2C communication |
| WiFi | Built-in (ESP32) | WiFi connection |

---

## Configuration

Open `adxl345_mqtt_esp32s3.ino` and update these defines at the top:

```cpp
#define WIFI_SSID     "your_wifi_name"      // ← Your WiFi network name
#define WIFI_PASSWORD "your_wifi_password"  // ← Your WiFi password

#define MQTT_BROKER   "test.mosquitto.org"  // ← Broker address
#define MQTT_PORT     1883                  // ← Broker port
#define MQTT_TOPIC    "vijay/adxl345/xyz"   // ← Topic to publish to
```

> **Tip:** For production use, replace `test.mosquitto.org` with your private broker (AWS IoT, HiveMQ Cloud, Mosquitto on Raspberry Pi, etc.)

---

## How to Flash

1. Connect ESP32-S3 to PC via USB
2. Select the correct COM port: Tools → Port → COMx (Windows) or /dev/ttyUSBx (Linux/Mac)
3. Click **Upload** (→ arrow button)
4. Open **Serial Monitor** at **115200 baud** to see output

**Expected Serial Monitor output:**
```
=== ADXL345 MQTT Publisher ===
ADXL345 initialized.
Connecting to WiFi: MyNetwork
....
WiFi connected!
IP address: 192.168.1.42
Connecting to MQTT broker: test.mosquitto.org
MQTT connected!
Setup complete. Publishing XYZ data...

Published [vijay/adxl345/xyz]: {"x": 14, "y": -5, "z": 243}
Published [vijay/adxl345/xyz]: {"x": 13, "y": -6, "z": 244}
```

---

## Viewing Live Data

### Option 1: MQTT Explorer (GUI — recommended)
1. Download from [mqtt-explorer.com](https://mqtt-explorer.com)
2. Connect to `test.mosquitto.org` on port `1883`
3. Browse to topic `vijay → adxl345 → xyz`
4. See live JSON messages streaming in

### Option 2: mosquitto_sub (command line)
```bash
mosquitto_sub -h test.mosquitto.org -t "vijay/adxl345/xyz"
```

### Option 3: HiveMQ Websocket Client (browser)
Go to [hivemq.com/demos/websocket-client](https://www.hivemq.com/demos/websocket-client/), connect to `test.mosquitto.org:8080/mqtt`, subscribe to `vijay/adxl345/xyz`.

---

## Project Structure

```
adxl345-mqtt-esp32s3/
├── adxl345_mqtt_esp32s3.ino    # Main Arduino sketch
├── README.md                   # This file
└── .gitignore                  # Ignores build artifacts
```

---

## How It Works — Key Concepts

### I2C Communication
The ADXL345 communicates over I2C (Inter-Integrated Circuit) — a 2-wire protocol using SDA (data) and SCL (clock). The ESP32 acts as the **master** and ADXL345 as the **slave** at address `0x53`.

```
ESP32 (Master) ──SDA/SCL──▶ ADXL345 (Slave @ 0x53)
```

### MQTT Protocol
MQTT (Message Queuing Telemetry Transport) is a lightweight publish-subscribe protocol designed for IoT devices with limited bandwidth.

```
Publisher (ESP32)                 Broker                 Subscriber (MQTT Explorer)
      │                      (test.mosquitto.org)               │
      │──── PUBLISH ──────────────▶│                            │
      │     topic: vijay/adxl345/xyz                            │
      │     payload: {"x":14,...}   │──── FORWARD ────────────▶│
```

- **Broker** = server that routes messages (like a post office)
- **Topic** = address for messages (like a channel name, uses `/` hierarchy)
- **QoS 0** = fire-and-forget (default used here, fastest, no delivery guarantee)

### Register Configuration
| Register | Address | Value Written | Meaning |
|----------|---------|---------------|---------|
| POWER_CTL | 0x2D | 0x08 | Bit 3 = 1: start measuring |
| DATA_FORMAT | 0x31 | 0x00 | ±2g range, 10-bit resolution |
| DATAX0 | 0x32 | read 6 bytes | X_L, X_H, Y_L, Y_H, Z_L, Z_H |

---

## Troubleshooting

| Problem | Likely Cause | Fix |
|---------|-------------|-----|
| WiFi won't connect | Wrong SSID/password | Double-check credentials |
| MQTT connect failed (-2) | Broker unreachable | Check WiFi is connected; try different broker |
| All XYZ values are 0 | ADXL345 not responding | Check wiring, CS=3.3V, SDO=GND |
| Upload fails | Wrong board/port selected | Select "ESP32S3 Dev Module" and correct COM port |
| No topic in MQTT Explorer | Retention off + not publishing | Make sure ESP32 is running and publishing |

---

## License

MIT License — free to use, modify, and distribute.
