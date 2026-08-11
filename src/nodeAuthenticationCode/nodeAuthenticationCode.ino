#include <WiFi.h>
#include <esp_now.h>
#include <Preferences.h>

#include <Wire.h>
#include "MAX30105.h"
#include "spo2_algorithm.h"

#define LM75_ADDR 0x48 
#define MAX_BRIGHTNESS 255

MAX30105 particleSensor;
BlynkTimer timer;

Preferences preferences;

//////////////////////////////////////

uint32_t irBuffer[100];  // infrared sensor data
uint32_t redBuffer[100]; // red led sensor data

int32_t bufferLength = 100;
int32_t spo2_b;            // calculated SpO2
int8_t validSPO2_b;        // validity check 
int32_t heartRate_b;       // calculated Heart Rate
int8_t validHeartRate_b;   // validity check 
float temperature_b;              // Temperature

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


//////////////////////////////////////


// Data Structure (Must match Hub)
typedef struct struct_message {
  uint8_t msgType;  // 0: Pair Req, 1: Pair Accept, 2: Vital Data 
  float heartRate;
  float temperature;
  float spo2;
} struct_message;

struct_message incomingData;
struct_message outgoingData;

uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t hubAddress[6];

bool isPaired = false;
int currentChannel = 1;
unsigned long lastPairAttempt = 0;   //time at which it is connected for the last time
unsigned long lastDataSend = 0;      //time at which it sent a data

// Receive Callback
void OnDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
  struct_message *msg = (struct_message *)incomingData;
  
  if (msg->msgType == 1 && !isPaired) { 
    // Received Accept from Hub
    isPaired = true;
    memcpy(hubAddress, mac, 6);    //storing the mac received from the hub on the hubaddress buffer
    
    // Save Hub MAC to NVS  (Non volatile storage)
    preferences.begin("node_store", false);   //opens the flash storage and sets it to write mode
    preferences.putBytes("hub_mac", hubAddress, 6);
    preferences.putBool("is_paired", true);

    // Save the successful channel
    preferences.putInt("channel", currentChannel);   
    preferences.end();
    
    // Add Hub as a peer to send direct data
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, hubAddress, 6);
    peerInfo.channel = currentChannel; 
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  }
}

void setup() {
  Serial.begin(115200);

  //////
  Wire.begin(6, 7);
  // Use a while loop to trap execution here until the sensor actually connects
  while (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("MAX30102 was not found. Please check wiring.");
    delay(1000); 
  }
  
  particleSensorSetup(particleSensor);

  Serial.println("Filling buffer. Please wait...");
  particleSensorBufferFill(particleSensor, irBuffer, redBuffer);
  //////
  
  WiFi.mode(WIFI_STA);    //sets the esp32 to connect to other networks
  WiFi.disconnect();
  
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed");
    return;
  }
  
  esp_now_register_recv_cb(OnDataRecv);   
  //how does this know how to give input to the OnDataRecv, the functino knows how to give the input, whenever a message arrives esp_now parses the data and give it to the OnDataRecv callback

  // Check if already paired
  preferences.begin("node_store", true);    //sets the NVS to read only mode
  isPaired = preferences.getBool("is_paired", false);   //checks the is_paired buffer in NVS and returns false if found returns true
  if (isPaired) {
    preferences.getBytes("hub_mac", hubAddress, 6);
    currentChannel = preferences.getInt("channel", 1);    //if already paired the currentChannel will be available in the NVS
    WiFi.setChannel(currentChannel);
    
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, hubAddress, 6);
    peerInfo.channel = currentChannel;    //had to store the channel at the peerinfo also to send the data with espnow    
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  } else {
    // Add broadcast peer for channel scanning
    esp_now_peer_info_t broadcastPeer = {};
    memcpy(broadcastPeer.peer_addr, broadcastAddress, 6);
    broadcastPeer.encrypt = false;
    esp_now_add_peer(&broadcastPeer);
  }
  preferences.end();
}

void loop() {
  if (!isPaired) {
    // Channel sweeping: Broadcast every 500ms   sweeps through every wifi channel to find the channel at which the hub is transmitting
    if (millis() - lastPairAttempt > 500) {
      WiFi.setChannel(currentChannel);
      
      // Update broadcast peer channel
      esp_now_peer_info_t broadcastPeer = {};
      memcpy(broadcastPeer.peer_addr, broadcastAddress, 6);
      broadcastPeer.channel = currentChannel;
      broadcastPeer.encrypt = false;
      esp_now_mod_peer(&broadcastPeer);

      outgoingData.msgType = 0; // Pairing Req
      esp_now_send(broadcastAddress, (uint8_t *) &outgoingData, sizeof(outgoingData));
      
      currentChannel++;
      if (currentChannel > 13) currentChannel = 1;
      
      lastPairAttempt = millis();   //millis returns the total time after boot up
    }
  } else {
    // We are paired. Read sensors and send data.
    if (millis() - lastDataSend > 1000) { // Send every second
      outgoingData.msgType = 2; // Vital Data

      // 1. Shift the arrays and grab 25 new samples
      particleSensorBufferUpdate(particleSensor, irBuffer, redBuffer);

      // 2. Calculate the SpO2 and Heart Rate using the updated buffer
      readHeartRateandSpO2(irBuffer, redBuffer, spo2_b, validSPO2_b, heartRate_b, validHeartRate_b);

      // 3. Read the Temperature
      readTemp(temperature_b);

      // 4. Output the results sequentially 
      Serial.print("Temp: ");
      outgoingData.temperature = temperature_b;
      Serial.print(temperature_b, 2);

      Serial.print(" °C | SpO2: ");
      if (validSPO2_b){
        Serial.print(spo2_b);
        outgoingData.spo2 = spo2_b;
      }
      else{
        Serial.print("--");
        outgoingData.spo2 = 0;
      }

      Serial.print("% | HR: ");
  
      if (validHeartRate) {
        Serial.print(heartRate);
        outgoingData.heartRate = heartRate_b;
      } else {
        Serial.print("--");
        outgoingData.heartRate = 0;
      }
      Serial.println(" bpm");
      
      esp_now_send(hubAddress, (uint8_t *) &outgoingData, sizeof(outgoingData));
      lastDataSend = millis();
    }
  }
}