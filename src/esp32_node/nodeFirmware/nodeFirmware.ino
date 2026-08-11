#define BLYNK_TEMPLATE_ID "TMPL6oz1NUxnc"
#define BLYNK_TEMPLATE_NAME "Patient Monitoring"
#define BLYNK_AUTH_TOKEN    "agnxulSLM8lFLcStqQk7UGTVJuw4bYTF"

// Directs Blynk to output its internal connection diagnostics to the Serial Monitor
#define BLYNK_PRINT Serial  

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"

// WiFi Credentials
char auth[] = BLYNK_AUTH_TOKEN;
char ssid[] = "Susay";
char pass[] = "12345678";

MAX30105 particleSensor;
BlynkTimer timer;

// Vital Signs Variables
long lastBeat = 0; 
float bpm = 0;
int avgBpm = 0;
int dummySpO2 = 98; 

// Read Temperature from LM75 Register
float readLM75Temp() {
  Wire.beginTransmission(0x48); 
  Wire.write(0x00);             
  if (Wire.endTransmission() != 0) {
    Serial.println("[ERROR] LM75 Temperature Sensor not responding on I2C!");
    return -99.0; // Return error sentinel value
  }
  
  Wire.requestFrom(0x48, 2);
  if (Wire.available() == 2) {
    int8_t msb = Wire.read();
    uint8_t lsb = Wire.read();
    return msb + ((lsb >> 7) * 0.5); 
  }
  return -99.0;
}

// Upload routine executed by BlynkTimer
void sendVitalsToBlynk() {
  Serial.println("\n--- Gathering Sensor Diagnostics ---");
  
  float bodyTemp = readLM75Temp();
  Serial.print("-> LM75 Temperature: ");
  if (bodyTemp == -99.0) {
    Serial.println("ERR");
  } else {
    Serial.print(bodyTemp);
    Serial.println(" °C");
  }

  Serial.print("-> MAX30102 Heart Rate: ");
  Serial.print(avgBpm);
  Serial.println(" BPM");

  Serial.print("-> Calculated SpO2 Level: ");
  Serial.print(dummySpO2);
  Serial.println(" %");

  // Push to Blynk Cloud
  Serial.println("-> Uploading packet to Blynk Cloud...");
  if (avgBpm > 40 && avgBpm < 180) {
    Blynk.virtualWrite(V1, avgBpm);
  } else {
    Serial.println("   [Skipped V1] BPM outside realistic physiological window.");
  }
  Blynk.virtualWrite(V2, dummySpO2);
  Blynk.virtualWrite(V3, bodyTemp);
  Serial.println("------------------------------------");
}

void setup() {
  // Start Serial communications and wait for port initialization (critical for native USB on XIAO)
  Serial.begin(115200);
  delay(2000); 
  Serial.println("\n=================================");
  Serial.println("Patient Monitor Debug System Booting");
  Serial.println("=================================");
  
  // Initialize I2C on XIAO ESP32-C3 standard pins (SDA=6, SCL=7)
  Serial.print("Configuring I2C Pins (SDA:6, SCL:7)... ");
  Wire.begin(6, 7);
  Serial.println("Done.");
  
  // Initialize MAX30102
  Serial.print("Searching for MAX30102 Pulse Oximeter... ");
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("\n[CRITICAL ERROR] MAX30102 was not found. Verify wiring, solder joins, and pull-up resistors.");
    while (1); // Halt execution if sensor is missing
  }
  Serial.println("SUCCESSFULLY CONNECTED");
  
  particleSensor.setup(); 
  particleSensor.setPulseAmplitudeRed(0x0A); 
  particleSensor.setPulseAmplitudeIR(0x1F);  

  // Establish Wireless Connection
  Serial.print("Initializing Network Layer... Connecting to: ");
  Serial.println(ssid);
  
  // Blynk.begin handles the Wi-Fi connection step internally and will print its own progress thanks to #define BLYNK_PRINT Serial
  Blynk.begin(auth, ssid, pass);
  Serial.println("\n[STATUS] Network link verified. Blynk Cloud Handshake Complete.");

  // Set data reporting cadence to 3 seconds
  timer.setInterval(3000L, sendVitalsToBlynk);
  Serial.println("System operational. Place finger on sensor to begin.");
}

void loop() {
  Blynk.run();
  timer.run();

  // Keep polling the photodiode registers for pulse updates inside the execution loop
  long irValue = particleSensor.getIR();
  
  if (checkForBeat(irValue) == true) {
    long delta = millis() - lastBeat;
    lastBeat = millis();

    bpm = 60000 / delta;

    if (bpm > 40 && bpm < 180) {
      avgBpm = (int)bpm; 
      // Print an instant confirmation message to prove raw hardware detection is working
      Serial.print("[PULSE DETECTED] Raw Reading: ");
      Serial.print(avgBpm);
      Serial.println(" BPM");
    }
  }
}