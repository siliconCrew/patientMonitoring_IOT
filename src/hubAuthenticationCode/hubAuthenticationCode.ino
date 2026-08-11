#define BLYNK_TEMPLATE_ID "TMPL6oz1NUxnc"
#define BLYNK_TEMPLATE_NAME "Patient Monitoring"
#define BLYNK_AUTH_TOKEN "agnxulSLM8lFLcStqQk7UGTVJuw4bYTF"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>

char ssid[] = "Susay";
char pass[] = "12345678";

Preferences preferences;

// Data Structure
typedef struct struct_message {
  uint8_t msgType; // 0: Pair Req, 1: Pair Accept, 2: Vital Data
  float heartRate;
  float temperature;
  float spo2;
} struct_message;

struct_message incomingData;
struct_message outgoingData;

uint8_t pendingNodeMac[6];
uint8_t pairedNodeMac[6];
bool isPairingPending = false;
bool nodePaired = false;

// Receive Callback
void OnDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
  struct_message *msg = (struct_message *)incomingData;
  
  if (msg->msgType == 0 && !nodePaired) { 
    // Received a Pairing Request from a new node
    memcpy(pendingNodeMac, mac, 6);
    isPairingPending = true;
    
    char macStr[18];
    snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x", 
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
             
    // Print to Blynk Terminal with instruction
    Blynk.virtualWrite(V0, String("Auth Req: ") + macStr + "\n");
    Blynk.virtualWrite(V0, "Type 'approve' to connect.\n");
  } 
  else if (msg->msgType == 2 && nodePaired) {
    // Check if the sender is our paired node
    if (memcmp(mac, pairedNodeMac, 6) == 0) {
      Blynk.virtualWrite(V3, msg->heartRate);
      Blynk.virtualWrite(V4, msg->temperature);
      Blynk.virtualWrite(V5, msg->spo2);
    }
  }
}

// Terminal Input Handler (V0)
BLYNK_WRITE(V0) {
  // Read the input, trim whitespace, and convert to lowercase for easy matching
  String cmd = param.asStr();
  cmd.trim();
  cmd.toLowerCase();

  // --- APPROVE COMMAND ---
  if (cmd == "approve") {
    if (isPairingPending && !nodePaired) {
      memcpy(pairedNodeMac, pendingNodeMac, 6);
      nodePaired = true;
      isPairingPending = false;
      
      // Register peer on the current Wi-Fi channel
      esp_now_peer_info_t peerInfo = {};
      memcpy(peerInfo.peer_addr, pairedNodeMac, 6);
      peerInfo.channel = WiFi.channel(); 
      peerInfo.encrypt = false;
      esp_now_add_peer(&peerInfo);
      
      // Save to Non-Volatile Memory
      preferences.begin("hub_store", false);
      preferences.putBytes("node_mac", pairedNodeMac, 6);
      preferences.putBool("is_paired", true);
      preferences.end();
      
      // Send Accept Ack to the Node
      outgoingData.msgType = 1;
      esp_now_send(pairedNodeMac, (uint8_t *) &outgoingData, sizeof(outgoingData));
      
      Blynk.virtualWrite(V0, ">> Pairing Successful. Reading Vitals.\n");
    } else {
      Blynk.virtualWrite(V0, ">> Error: No pending authentication requests.\n");
    }
  }
  
  // --- FORGET COMMAND ---
  else if (cmd == "forget") {
    if (nodePaired) {
      esp_now_del_peer(pairedNodeMac);
      nodePaired = false;
      
      preferences.begin("hub_store", false);
      preferences.putBool("is_paired", false);
      preferences.end();
      
      // Zero out dashboard to signify discharge
      Blynk.virtualWrite(V3, 0);
      Blynk.virtualWrite(V4, 0);
      Blynk.virtualWrite(V5, 0);
      
      Blynk.virtualWrite(V0, ">> Device Forgotten. Ready for new Node.\n");
    } else {
      Blynk.virtualWrite(V0, ">> Error: No device is currently paired.\n");
    }
  }
  
  // --- UNKNOWN COMMAND ---
  else {
    Blynk.virtualWrite(V0, ">> Unknown command. Type 'approve' or 'forget'.\n");
  }
}

void setup() {
  Serial.begin(115200);
  
  WiFi.mode(WIFI_STA);
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  
  // CRITICAL: Disable Wi-Fi power save to prevent dropped ESP-NOW packets
  esp_wifi_set_ps(WIFI_PS_NONE); 
  
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }
  
  esp_now_register_recv_cb(OnDataRecv);
  
  // Check memory for existing paired device upon reboot
  preferences.begin("hub_store", true); // true = Read Only
  nodePaired = preferences.getBool("is_paired", false);
  if (nodePaired) {
    preferences.getBytes("node_mac", pairedNodeMac, 6);
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, pairedNodeMac, 6);
    peerInfo.channel = WiFi.channel();
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
    
    Blynk.virtualWrite(V0, ">> Rebooted. Resumed connection with paired Node.\n");
  } else {
    Blynk.virtualWrite(V0, ">> Hub Online. Waiting for Node broadcasts...\n");
  }
  preferences.end();
}

void loop() {
  Blynk.run();
}