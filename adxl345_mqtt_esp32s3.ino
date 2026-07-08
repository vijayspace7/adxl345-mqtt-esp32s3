/*
 * ADXL345 Accelerometer → MQTT over WiFi
 * Hardware: ESP32-S3-WROOM + ADXL345
 *
 * What this does:
 *   1. Reads X, Y, Z acceleration from ADXL345 over I2C
 *   2. Connects to WiFi
 *   3. Connects to an MQTT broker (test.mosquitto.org)
 *   4. Publishes JSON {"x": val, "y": val, "z": val} every 100ms
 *
 * Wiring (ESP32-S3 default I2C pins):
 *   ADXL345 SDA  →  GPIO 8
 *   ADXL345 SCL  →  GPIO 9
 *   ADXL345 VCC  →  3.3V
 *   ADXL345 GND  →  GND
 *   ADXL345 SDO  →  GND  (sets I2C address to 0x53)
 *   ADXL345 CS   →  3.3V (enables I2C mode)
 *
 * Libraries required (install via Arduino Library Manager):
 *   - PubSubClient by Nick O'Leary  (MQTT)
 *   - WiFi (built-in with ESP32 board package)
 *   - Wire (built-in)
 *
 * Author: VJ
 * Board:  ESP32-S3-WROOM (select "ESP32S3 Dev Module" in Arduino IDE)
 */

#include <Wire.h>          // I2C communication library (built-in)
#include <WiFi.h>          // WiFi library for ESP32 (built-in)
#include <PubSubClient.h>  // MQTT client library

// ─────────────────────────────────────────────
//  WiFi Credentials  ← UPDATE THESE
// ─────────────────────────────────────────────
#define WIFI_SSID     "your_wifi_name"
#define WIFI_PASSWORD "your_wifi_password"

// ─────────────────────────────────────────────
//  MQTT Broker Settings
// ─────────────────────────────────────────────
#define MQTT_BROKER   "test.mosquitto.org"  // Free public broker
#define MQTT_PORT     1883                  // Default unencrypted port
#define MQTT_TOPIC    "vijay/adxl345/xyz"   // Topic to publish to
#define MQTT_CLIENT_ID "ESP32_ADXL345"      // Unique ID for this device on broker

// ─────────────────────────────────────────────
//  ADXL345 I2C Registers
//  (from ADXL345 datasheet, section Register Map)
// ─────────────────────────────────────────────
#define ADXL345_ADDR  0x53   // I2C address when SDO pin is connected to GND
                              // (use 0x1D if SDO is connected to 3.3V)

#define REG_POWER_CTL  0x2D  // Power control register — controls measurement mode
#define REG_DATA_FORMAT 0x31 // Data format register — sets resolution and range
#define REG_DATAX0     0x32  // First data register (X-axis low byte)
                              // ADXL345 packs 6 bytes: X_L, X_H, Y_L, Y_H, Z_L, Z_H

// ─────────────────────────────────────────────
//  I2C Pin Definitions (ESP32-S3 WROOM)
// ─────────────────────────────────────────────
#define I2C_SDA  8   // GPIO 8 = SDA
#define I2C_SCL  9   // GPIO 9 = SCL

// ─────────────────────────────────────────────
//  Publish interval
// ─────────────────────────────────────────────
#define PUBLISH_INTERVAL_MS  100  // Publish XYZ data every 100 milliseconds

// ─────────────────────────────────────────────
//  Global Objects
// ─────────────────────────────────────────────
WiFiClient   espClient;           // TCP socket (underlying layer for MQTT)
PubSubClient mqttClient(espClient); // MQTT client wraps the WiFiClient

unsigned long lastPublishTime = 0; // Tracks when we last published

// ─────────────────────────────────────────────
//  ADXL345: Write one byte to a register
//  reg   = register address (e.g. 0x2D)
//  value = byte to write
// ─────────────────────────────────────────────
void adxl345_write(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(ADXL345_ADDR); // Open I2C connection to ADXL345
  Wire.write(reg);                      // Send register address
  Wire.write(value);                    // Send data byte
  Wire.endTransmission();               // Send STOP condition, end transaction
}

// ─────────────────────────────────────────────
//  ADXL345: Read multiple bytes starting from a register
//  reg   = starting register address
//  buf   = pointer to buffer where data will be stored
//  len   = number of bytes to read
// ─────────────────────────────────────────────
void adxl345_read(uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(ADXL345_ADDR); // Open I2C connection
  Wire.write(reg);                      // Tell ADXL345 which register to read from
  Wire.endTransmission(false);          // Repeated START (don't release bus yet)
  Wire.requestFrom(ADXL345_ADDR, len); // Request 'len' bytes from ADXL345
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = Wire.read();              // Read each byte into buffer
  }
}

// ─────────────────────────────────────────────
//  ADXL345: Initialize sensor
//  Must be called once before reading data
// ─────────────────────────────────────────────
void adxl345_init() {
  // POWER_CTL register: bit 3 = Measure bit
  // Writing 0x08 = 0b00001000 → sets Measure bit = 1
  // This wakes the sensor from standby and starts measuring
  adxl345_write(REG_POWER_CTL, 0x08);

  // DATA_FORMAT register: controls range and resolution
  // 0x00 = ±2g range, 10-bit resolution (default, sufficient for motion detection)
  // 0x01 = ±4g, 0x02 = ±8g, 0x03 = ±16g
  adxl345_write(REG_DATA_FORMAT, 0x00);

  Serial.println("ADXL345 initialized.");
}

// ─────────────────────────────────────────────
//  ADXL345: Read X, Y, Z raw values
//  Returns 16-bit signed integers for each axis
//  Raw values are in LSB (Least Significant Bits)
//  At ±2g range: 1 LSB = ~3.9 mg (milli-g)
// ─────────────────────────────────────────────
void adxl345_read_xyz(int16_t *x, int16_t *y, int16_t *z) {
  uint8_t raw[6]; // 6 bytes: X_L, X_H, Y_L, Y_H, Z_L, Z_H

  adxl345_read(REG_DATAX0, raw, 6);

  // Combine low byte and high byte using bitwise OR and left shift
  // The ADXL345 stores data in little-endian format (low byte first)
  // Cast to int16_t to preserve the sign bit for negative values
  *x = (int16_t)((raw[1] << 8) | raw[0]);
  *y = (int16_t)((raw[3] << 8) | raw[2]);
  *z = (int16_t)((raw[5] << 8) | raw[4]);
}

// ─────────────────────────────────────────────
//  WiFi: Connect to access point
// ─────────────────────────────────────────────
void wifi_connect() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Poll connection status until connected
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi connected!");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP()); // Print the IP assigned by router/hotspot
}

// ─────────────────────────────────────────────
//  MQTT: Connect (or reconnect) to broker
//  Called from loop() whenever connection drops
// ─────────────────────────────────────────────
void mqtt_reconnect() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting to MQTT broker: ");
    Serial.println(MQTT_BROKER);

    // Attempt connection with a client ID
    // connect() returns true if successful
    if (mqttClient.connect(MQTT_CLIENT_ID)) {
      Serial.println("MQTT connected!");
    } else {
      // Print error code for debugging
      // -2 = MQTT_CONNECT_FAILED, -4 = MQTT_CONNECTION_TIMEOUT
      Serial.print("Failed, error code = ");
      Serial.print(mqttClient.state());
      Serial.println(" — retrying in 5 seconds...");
      delay(5000);
    }
  }
}

// ─────────────────────────────────────────────
//  Setup: Runs once at power-on or reset
// ─────────────────────────────────────────────
void setup() {
  Serial.begin(115200);   // UART for debug output
  delay(1000);            // Wait for Serial Monitor to open
  Serial.println("\n=== ADXL345 MQTT Publisher ===");

  // Initialize I2C bus with custom SDA/SCL pins
  Wire.begin(I2C_SDA, I2C_SCL);

  // Initialize ADXL345 sensor
  adxl345_init();

  // Connect to WiFi
  wifi_connect();

  // Configure MQTT client with broker address and port
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);

  // Connect to MQTT broker
  mqtt_reconnect();

  Serial.println("Setup complete. Publishing XYZ data...\n");
}

// ─────────────────────────────────────────────
//  Loop: Runs repeatedly after setup()
// ─────────────────────────────────────────────
void loop() {
  // If MQTT connection dropped, reconnect
  if (!mqttClient.connected()) {
    mqtt_reconnect();
  }

  // IMPORTANT: Must call regularly to process incoming MQTT messages
  // and maintain the connection (sends keepalive pings to broker)
  mqttClient.loop();

  // Publish at PUBLISH_INTERVAL_MS rate (non-blocking, using millis)
  unsigned long now = millis(); // Current time in milliseconds since boot
  if (now - lastPublishTime >= PUBLISH_INTERVAL_MS) {
    lastPublishTime = now;

    // Read XYZ acceleration data
    int16_t x, y, z;
    adxl345_read_xyz(&x, &y, &z);

    // Format as JSON string
    // snprintf writes to 'payload' buffer safely (bounded write)
    char payload[64];
    snprintf(payload, sizeof(payload), "{\"x\": %d, \"y\": %d, \"z\": %d}", x, y, z);

    // Publish to MQTT broker
    // publish(topic, payload) returns true if message was sent
    bool success = mqttClient.publish(MQTT_TOPIC, payload);

    // Print to Serial Monitor for debugging
    Serial.print("Published [");
    Serial.print(MQTT_TOPIC);
    Serial.print("]: ");
    Serial.println(payload);

    if (!success) {
      Serial.println("  WARNING: Publish failed!");
    }
  }
}
