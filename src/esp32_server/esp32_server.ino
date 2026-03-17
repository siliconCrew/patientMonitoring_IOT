typedef struct struct_message {
    int patientID;    // Unique ID for each node (1, 2, 3...)
    int heartRate;    // Heart rate value
    float temp;       // Body temperature
    float spo2;       // Oxygen saturation
} struct_message;

#include <esp_now.h>
#include <WiFi.h>

struct_message incomingData;

// Callback when data is received from a Node
void OnDataRecv(const uint8_t * mac, const uint8_t *data, int len) {
  memcpy(&incomingData, data, sizeof(incomingData));
  
  Serial.print(">>> Patient ID: "); Serial.println(incomingData.patientID);
  Serial.print("Heart Rate: "); Serial.println(incomingData.heartRate);
  Serial.print("Temp: "); Serial.println(incomingData.temp);
  Serial.println("-----------------------");
  
  // TO DO: Add your code here to push 'incomingData' to your Phone App via WiFi
}

void setup() {
  Serial.begin(115200);

  // 1. Connect to Phone Hotspot/WiFi first (this sets the channel)
  WiFi.begin("Your_Phone_SSID", "Password123");
  while (WiFi.status() != WL_CONNECTED) { delay(500); }
  Serial.println("Connected to Phone Hub");

  // 2. Init ESP-NOW
  if (esp_now_init() != ESP_OK) { return; }
  
  // 3. Register callback to handle incoming patient data
  esp_now_register_recv_cb(OnDataRecv);
}

void loop() {
  // The Master is busy listening; no code needed in loop for basic RX
}