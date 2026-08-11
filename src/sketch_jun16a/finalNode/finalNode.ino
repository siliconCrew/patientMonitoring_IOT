
#define BLYNK_TEMPLATE_ID "TMPL6oz1NUxnc"
#define BLYNK_TEMPLATE_NAME "Patient Monitoring"
#define BLYNK_AUTH_TOKEN "agnxulSLM8lFLcStqQk7UGTVJuw4bYTF"

#include <Wire.h>
#include "MAX30105.h"
#include "spo2_algorithm.h"
#include <esp_now.h>
#include <Preferences.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>

MAX30105 particleSensor;
BlynkTimer timer;

char ssid[] = "Susay";
char pass[] = "12345678";

#define LM75_ADDR 0x48 
#define MAX_BRIGHTNESS 255

uint32_t irBuffer[100];  // infrared sensor data
uint32_t redBuffer[100]; // red led sensor data

int32_t bufferLength = 100;
int32_t spo2;            // calculated SpO2
int8_t validSPO2;        // validity check 
int32_t heartRate;       // calculated Heart Rate
int8_t validHeartRate;   // validity check 
float temp;              // Temperature

void readTemp(float &tempVal) {
  Wire.beginTransmission(LM75_ADDR);
  Wire.write(0x00); 
  if (Wire.endTransmission() != 0) {
    Serial.println("LM75 connection failed.");
    tempVal = -99.0;
    return;
  }
  
  Wire.requestFrom(LM75_ADDR, 2);
  if (Wire.available() >= 2) {
    uint8_t msb = Wire.read(); 
    uint8_t lsb = Wire.read(); 
    int16_t rawData = (msb << 8) | lsb;
    int16_t tempCount = rawData >> 5;
    
    if (tempCount & 0x0400) {
      tempCount |= 0xF800; 
    }
    
    tempVal = tempCount * 0.125;
  }
}

void particleSensorSetup(MAX30105 &sensor) {
  byte ledBrightness = 60; 
  byte sampleAverage = 4;  
  byte ledMode = 2;        
  byte sampleRate = 100;   
  int pulseWidth = 411;    
  int adcRange = 4096;     

  sensor.setup(ledBrightness, sampleAverage, ledMode, sampleRate, pulseWidth, adcRange);
}

void particleSensorBufferFill(MAX30105 &sensor, uint32_t *irBuf, uint32_t *redBuf) {
  for(int i = 0; i < bufferLength; i++) {
    while(sensor.available() == false) {
      sensor.check();
    }
    redBuf[i] = sensor.getRed();
    irBuf[i] = sensor.getIR();
    sensor.nextSample();
  }
}

void particleSensorBufferUpdate(MAX30105 &sensor, uint32_t *irBuf, uint32_t *redBuf) {
  for (byte i = 25; i < 100; i++) {
    redBuf[i - 25] = redBuf[i];
    irBuf[i - 25] = irBuf[i];
  }

  for (byte i = 75; i < 100; i++) {
    while (sensor.available() == false) {
      sensor.check(); 
    }
    redBuf[i] = sensor.getRed(); 
    irBuf[i] = sensor.getIR();   
    sensor.nextSample();
  }
}

void readHeartRateandSpO2(uint32_t *irBuf, uint32_t *redBuf, int32_t &spo2Val, int8_t &validSpo2Val, int32_t &hrVal, int8_t &validHrVal) {
  maxim_heart_rate_and_oxygen_saturation(irBuf, bufferLength, redBuf, &spo2Val, &validSpo2Val, &hrVal, &validHrVal);
}

void sendSensorData(){
  // Only push physiological data if the reading is currently stable/valid
  if (validHeartRate) {
    Blynk.virtualWrite(V0, heartRate);
  }
  if (validSPO2) {
    Blynk.virtualWrite(V1, spo2);
  }
  
  // Always send temp, but maybe ignore the -99.0 error state
  if (temp > 0) {
    Blynk.virtualWrite(V2, temp);
  }
}

void setup() {
  Serial.begin(115200);

  Wire.begin(6, 7);
  // Use a while loop to trap execution here until the sensor actually connects
  while (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("MAX30102 was not found. Please check wiring.");
    delay(1000); 
  }
  
  particleSensorSetup(particleSensor);
  
  // Initialize Blynk connection
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  timer.setInterval(10000L, sendSensorData); // Trigger sendSensorData every 10 seconds

  Serial.println("Filling buffer. Please wait...");
  particleSensorBufferFill(particleSensor, irBuffer, redBuffer); 
}

void loop() {
  // 1. Shift the arrays and grab 25 new samples
  particleSensorBufferUpdate(particleSensor, irBuffer, redBuffer);

  // 2. Calculate the SpO2 and Heart Rate using the updated buffer
  readHeartRateandSpO2(irBuffer, redBuffer, spo2, validSPO2, heartRate, validHeartRate);

  // 3. Read the Temperature
  readTemp(temp);

  // 4. Print the results sequentially 
  Serial.print("Temp: ");
  Serial.print(temp, 2);
  Serial.print(" °C | SpO2: ");
  
  if (validSPO2) {
    Serial.print(spo2);
  } else {
    Serial.print("--");
  }
  
  Serial.print("% | HR: ");
  
  if (validHeartRate) {
    Serial.print(heartRate);
  } else {
    Serial.print("--");
  }
  
  Serial.println(" bpm");

  // 5. Keep Blynk running and trigger timer functions
  Blynk.run();
  timer.run(); // FIXED: Changed uppercase 'T' to lowercase 't'
}