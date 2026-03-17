
#include <esp_now.h>
#include <WiFi.h>

typedef struct struct_message {
    int patientID;    // Unique ID for each node (1, 2, 3...)
    int heartRate;    // Heart rate value
    float temp;       // Body temperature
    float spo2;       // Oxygen saturation
} struct_message;

// REPLACE WITH THE MASTER'S MAC ADDRESS
// EC:E3:34:22:21:C8
uint8_t masterAddress[] = {0xEC, 0xE3, 0x34, 0x22, 0x21, 0xC8}; 

struct_message myData;
esp_now_peer_info_t peerInfo;

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA); // Must be in Station mode for ESP-NOW

  if (esp_now_init() != ESP_OK) { return; }

  // Register the Master Hub as a peer
  memcpy(peerInfo.peer_addr, masterAddress, 6);
  peerInfo.channel = 0;  // 0 means it will find the current Wi-Fi channel
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);

  // Set this node's unique Patient ID
  myData.patientID = 1; 
}

void loop() {
  // Read your real sensors here
  myData.heartRate = random(65, 85);
  myData.temp = 36.5 + (random(0, 10) / 10.0);
  myData.spo2 = random(95, 100);

  // Send data to Master Hub
  esp_now_send(masterAddress, (uint8_t *) &myData, sizeof(myData));
  
  delay(2000); // Send vitals every 2 seconds
}