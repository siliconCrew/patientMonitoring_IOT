// --- 1. BLYNK CREDENTIALS (MUST BE AT THE VERY TOP) ---
#define BLYNK_TEMPLATE_ID "TMPL6oz1NUxnc"
#define BLYNK_TEMPLATE_NAME "Patient Monitoring"
#define BLYNK_AUTH_TOKEN "agnxulSLM8lFLcStqQk7UGTVJuw4bYTF"

#include <WiFi.h>
#include <esp_now.h>
#include <BlynkSimpleEsp32.h>

// --- 2. WI-FI CREDENTIALS ---
char ssid[] = "Susay";
char pass[] = "12345678";

// --- 3. DATA STRUCTURE ---
// This must exactly match the structure in the Node code
typedef struct struct_message {
  int id;           // 1 for Watch 1, 2 for Watch 2
  int32_t hr;       // Heart Rate
  int32_t spo2;     // SpO2
  float temp;       // Temperature
  bool validHR;     // Is HR valid?
  bool validSPO2;   // Is SpO2 valid?
} struct_message;

struct_message incomingReadings;

// --- 4. ESP-NOW RECEIVE CALLBACK ---
// This function fires automatically every time a watch sends data
void OnDataRecv(const uint8_t * mac_addr, const uint8_t *incomingData, int len) {
  // Copy the raw bytes into our structured variable
  memcpy(&incomingReadings, incomingData, sizeof(incomingReadings));
  
  Serial.print("Received Data from Bed/Node: ");
  Serial.println(incomingReadings.id);
  
  // Route the data to the correct Blynk pins based on the Watch ID
  if (incomingReadings.id == 1) {
    if (incomingReadings.validHR) Blynk.virtualWrite(V0, incomingReadings.hr);
    if (incomingReadings.validSPO2) Blynk.virtualWrite(V1, incomingReadings.spo2);
    if (incomingReadings.temp > -50.0) Blynk.virtualWrite(V2, incomingReadings.temp);
  } 
  else if (incomingReadings.id == 2) {
    if (incomingReadings.validHR) Blynk.virtualWrite(V3, incomingReadings.hr);
    if (incomingReadings.validSPO2) Blynk.virtualWrite(V4, incomingReadings.spo2);
    if (incomingReadings.temp > -50.0) Blynk.virtualWrite(V5, incomingReadings.temp);
  }
}

void setup() {
  Serial.begin(115200);

  // 1. Connect to Wi-Fi and Blynk FIRST
  // (Doing this first ensures the ESP32 locks onto the router's Wi-Fi channel)
  Serial.println("Connecting to Blynk...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // 2. Print the Hub's MAC Address (You need this for the Node code!)
  Serial.println("=====================================");
  Serial.print("HUB MAC ADDRESS: ");
  Serial.println(WiFi.macAddress());
  Serial.println("=====================================");

  // 3. Initialize ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }

  // 4. Register the receive callback
  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("Hub is ready. Listening for watches...");
}

void loop() {
  // Keep the Blynk connection alive
  Blynk.run();
}
