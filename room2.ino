#include <WiFi.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>

// WiFi credentials
const char* ssid = "CMRIT IC";
const char* password = "";

// MQTT Broker settings
const char* mqtt_server = "q02b2b22.ala.us-east-1.emqxsl.com";
const int mqtt_port = 8883;
const char* mqtt_user = "santh123";
const char* mqtt_password = "santh123";
const char* mqtt_client_id = "sandy_room2";  // Different client ID

// Input status topics (publish to web) - ROOM 2
const char* topic_input1 = "room2/input1";
const char* topic_input2 = "room2/input2";
const char* topic_input3 = "room2/input3";
const char* topic_input4 = "room2/input4";

// Control topics (receive from web) - ROOM 2
const char* topic_control1 = "room2/control1";
const char* topic_control2 = "room2/control2";
const char* topic_control3 = "room2/control3";
const char* topic_control4 = "room2/control4";

// Input pins for monitoring (GPIO 13, 12, 14, 27)
const int INPUT_PINS[] = {13, 12, 14, 27};
const char* INPUT_NAMES[] = {"GPIO 13", "GPIO 12", "GPIO 14", "GPIO 27"};

// Relay output pins - ACTIVE LOW (GPIO 23, 18, 19, 2)
const int RELAY_PINS[] = {23, 18, 19, 2};
const char* RELAY_NAMES[] = {"Relay 1 (GPIO 23)", "Relay 2 (GPIO 18)", "Relay 3 (GPIO 19)", "Relay 4 (GPIO 2)"};

const int NUM_INPUTS = 4;

// Input monitoring variables
unsigned long lastDebounceTime[NUM_INPUTS] = {0, 0, 0, 0};
int lastPinState[NUM_INPUTS] = {HIGH, HIGH, HIGH, HIGH};
bool currentStatus[NUM_INPUTS] = {false, false, false, false};
bool lastPublishedStatus[NUM_INPUTS] = {false, false, false, false};

const unsigned long DEBOUNCE_DELAY = 50;

WiFiClientSecure espClient;
PubSubClient client(espClient);

unsigned long lastPublishTime = 0;
const unsigned long PUBLISH_INTERVAL = 100;
unsigned long lastDebugTime = 0;
const unsigned long DEBUG_INTERVAL = 10000;
unsigned long wifiReconnectTime = 0;
unsigned long mqttReconnectTime = 0;

void setup() {
  Serial.begin(9600);
  delay(1000);
  
  Serial.println();
  Serial.println("========================================");
  Serial.println("  ESP32 ROOM 2 CONTROL SYSTEM");
  Serial.println("  Inputs: GPIO 13,12,14,27");
  Serial.println("  Relays: GPIO 23,18,19,2 (Active LOW)");
  Serial.println("  Node: ROOM 2 (No Energy Meter)");
  Serial.println("========================================");
  Serial.println();
  
  // Configure input pins for monitoring
  Serial.println("🔧 Configuring Input Pins (Monitoring)...");
  for (int i = 0; i < NUM_INPUTS; i++) {
    pinMode(INPUT_PINS[i], INPUT_PULLUP);
    Serial.print("  ✓ ");
    Serial.print(INPUT_NAMES[i]);
    Serial.println(" - INPUT_PULLUP");
  }
  Serial.println();
  
  // Configure relay output pins (ACTIVE LOW)
  Serial.println("🔧 Configuring Relay Pins (Control)...");
  for (int i = 0; i < NUM_INPUTS; i++) {
    pinMode(RELAY_PINS[i], OUTPUT);
    digitalWrite(RELAY_PINS[i], HIGH); // HIGH = Relay OFF (active low)
    Serial.print("  ✓ ");
    Serial.print(RELAY_NAMES[i]);
    Serial.println(" - OFF (HIGH)");
  }
  Serial.println();
  
  setup_wifi();
  
  Serial.println("🔒 SSL Setup...");
  espClient.setInsecure();
  Serial.println("  ✓ Certificate validation disabled");
  Serial.println();
  
  Serial.println("📡 MQTT Configuration...");
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);
  client.setKeepAlive(60);
  client.setSocketTimeout(30);
  Serial.print("  ✓ Server: ");
  Serial.println(mqtt_server);
  Serial.print("  ✓ Port: ");
  Serial.println(mqtt_port);
  Serial.print("  ✓ Client ID: ");
  Serial.println(mqtt_client_id);
  Serial.println();
}

void setup_wifi() {
  Serial.println("📶 Connecting to WiFi...");
  Serial.print("  SSID: ");
  Serial.println(ssid);
  Serial.println("  Type: Open Network");
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 60) {
    delay(500);
    Serial.print(".");
    attempts++;
    
    if (attempts % 20 == 0) {
      Serial.println();
      Serial.print("  Time: ");
      Serial.print(attempts / 2);
      Serial.println("s");
    }
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("  ✅ WiFi Connected!");
    Serial.print("  IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("  RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
    Serial.println();
  } else {
    Serial.println();
    Serial.println("  ❌ Connection timeout! Restarting...");
    delay(1000);
    ESP.restart();
  }
}

void reconnect() {
  if (millis() - mqttReconnectTime < 5000) return;
  mqttReconnectTime = millis();
  
  if (!client.connected()) {
    Serial.println("🔄 Attempting MQTT connection...");
    Serial.print("  Broker: ");
    Serial.println(mqtt_server);
    Serial.print("  Room: ROOM 2");
    Serial.println();
    
    if (client.connect(mqtt_client_id, mqtt_user, mqtt_password)) {
      Serial.println("  ✅ MQTT Connected Successfully!");
      Serial.print("  Client ID: ");
      Serial.println(mqtt_client_id);
      Serial.println();
      
      // Subscribe to ROOM 2 control topics
      Serial.println("📥 Subscribing to ROOM 2 control topics...");
      client.subscribe(topic_control1);
      client.subscribe(topic_control2);
      client.subscribe(topic_control3);
      client.subscribe(topic_control4);
      
      Serial.println("  ✓ room2/control1");
      Serial.println("  ✓ room2/control2");
      Serial.println("  ✓ room2/control3");
      Serial.println("  ✓ room2/control4");
      Serial.println();
      
      // Publish initial input status
      publishAllStatus(true);
      
    } else {
      Serial.print("  ❌ MQTT Connection Failed! Error Code: ");
      Serial.println(client.state());
      
      switch (client.state()) {
        case -4: Serial.println("     MQTT_CONNECTION_TIMEOUT"); break;
        case -3: Serial.println("     MQTT_CONNECTION_LOST"); break;
        case -2: Serial.println("     MQTT_CONNECT_FAILED"); break;
        case -1: Serial.println("     MQTT_DISCONNECTED"); break;
        case 1: Serial.println("     MQTT_CONNECT_BAD_PROTOCOL"); break;
        case 2: Serial.println("     MQTT_CONNECT_BAD_CLIENT_ID"); break;
        case 3: Serial.println("     MQTT_CONNECT_UNAVAILABLE"); break;
        case 4: Serial.println("     MQTT_CONNECT_BAD_CREDENTIALS"); break;
        case 5: Serial.println("     MQTT_CONNECT_UNAUTHORIZED"); break;
      }
      Serial.println("  ⏳ Retrying in 5 seconds...");
      Serial.println();
    }
  }
}

// MQTT Callback - receives commands from web
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  
  Serial.print("📨 Command Received: ");
  Serial.print(topic);
  Serial.print(" = ");
  Serial.println(message);
  
  // Determine which relay to toggle
  if (String(topic) == topic_control1) {
    toggleRelay(0);
  } else if (String(topic) == topic_control2) {
    toggleRelay(1);
  } else if (String(topic) == topic_control3) {
    toggleRelay(2);
  } else if (String(topic) == topic_control4) {
    toggleRelay(3);
  }
}

// Toggle relay - check current state and invert (ACTIVE LOW)
void toggleRelay(int relayIndex) {
  int currentState = digitalRead(RELAY_PINS[relayIndex]);
  int newState = (currentState == HIGH) ? LOW : HIGH;
  
  digitalWrite(RELAY_PINS[relayIndex], newState);
  
  Serial.print("🎮 ");
  Serial.print(RELAY_NAMES[relayIndex]);
  Serial.print(" toggled: ");
  
  if (currentState == HIGH) {
    Serial.print("OFF (HIGH)");
  } else {
    Serial.print("ON (LOW)");
  }
  
  Serial.print(" → ");
  
  if (newState == HIGH) {
    Serial.println("OFF (HIGH)");
  } else {
    Serial.println("ON (LOW)");
  }
  
  Serial.println();
}

// Read input pins and detect status changes
void readInputsWithDebounce() {
  unsigned long currentTime = millis();
  
  for (int i = 0; i < NUM_INPUTS; i++) {
    int reading = digitalRead(INPUT_PINS[i]);
    
    // Detect pin state change
    if (reading != lastPinState[i]) {
      lastDebounceTime[i] = currentTime;
      lastPinState[i] = reading;
    }
    
    // Check if state is stable
    if ((currentTime - lastDebounceTime[i]) > DEBOUNCE_DELAY) {
      bool newStatus = (reading == LOW); // LOW = ON, HIGH = OFF
      
      // Detect status change
      if (newStatus != currentStatus[i]) {
        currentStatus[i] = newStatus;
        
        Serial.print("⚡ ");
        Serial.print(INPUT_NAMES[i]);
        Serial.print(" changed to: ");
        if (newStatus) {
          Serial.println("🟢 ON (LOW/GND)");
        } else {
          Serial.println("🔴 OFF (HIGH)");
        }
      }
    }
  }
}

// Publish input status to MQTT
void publishAllStatus(bool forcePublish) {
  unsigned long currentTime = millis();
  
  if (forcePublish || (currentTime - lastPublishTime >= PUBLISH_INTERVAL)) {
    const char* topics[] = {topic_input1, topic_input2, topic_input3, topic_input4};
    bool anyPublished = false;
    
    for (int i = 0; i < NUM_INPUTS; i++) {
      // Publish if forced or status changed
      if (forcePublish || currentStatus[i] != lastPublishedStatus[i]) {
        String payload = currentStatus[i] ? "ON" : "OFF";
        
        if (client.publish(topics[i], payload.c_str(), true)) {
          if (!forcePublish) {
            Serial.print("📤 Published: ");
            Serial.print(topics[i]);
            Serial.print(" = ");
            Serial.println(payload);
            anyPublished = true;
          }
          
          lastPublishedStatus[i] = currentStatus[i];
        } else {
          Serial.print("❌ Publish failed: ");
          Serial.println(INPUT_NAMES[i]);
        }
      }
    }
    
    if (anyPublished) {
      Serial.println();
    }
    
    lastPublishTime = currentTime;
  }
}

void printDebugInfo() {
  unsigned long currentTime = millis();
  
  if (currentTime - lastDebugTime >= DEBUG_INTERVAL) {
    Serial.println("========================================");
    Serial.println("📊 ROOM 2 SYSTEM STATUS");
    Serial.println("========================================");
    
    // WiFi Status
    Serial.print("WiFi: ");
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("✅ Connected | IP: ");
      Serial.print(WiFi.localIP());
      Serial.print(" | RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");
    } else {
      Serial.println("❌ Disconnected");
    }
    
    // MQTT Status
    Serial.print("MQTT: ");
    if (client.connected()) {
      Serial.println("✅ Connected (SSL)");
    } else {
      Serial.print("❌ Disconnected (Error: ");
      Serial.print(client.state());
      Serial.println(")");
    }
    
    Serial.println();
    Serial.println("INPUTS (GPIO Monitoring):");
    Serial.println("Pin        Status   PinState  Published");
    Serial.println("---------  -------  --------  ---------");
    
    for (int i = 0; i < NUM_INPUTS; i++) {
      Serial.print(INPUT_NAMES[i]);
      if (i == 0 || i == 2) Serial.print(" ");
      Serial.print("  ");
      
      Serial.print(currentStatus[i] ? "🟢 ON   " : "🔴 OFF  ");
      Serial.print(digitalRead(INPUT_PINS[i]) == LOW ? "LOW      " : "HIGH     ");
      Serial.println(lastPublishedStatus[i] ? "ON" : "OFF");
    }
    
    Serial.println();
    Serial.println("RELAYS (Web Controlled):");
    Serial.println("Relay                Status");
    Serial.println("-------------------  ------");
    
    for (int i = 0; i < NUM_INPUTS; i++) {
      Serial.print(RELAY_NAMES[i]);
      if (i < 2) Serial.print("  ");
      Serial.print("  ");
      Serial.println(digitalRead(RELAY_PINS[i]) == LOW ? "🔵 ON " : "⚪ OFF");
    }
    
    Serial.print("\nFree Heap: ");
    Serial.print(ESP.getFreeHeap());
    Serial.println(" bytes");
    
    Serial.print("Uptime: ");
    unsigned long uptime = millis() / 1000;
    Serial.print(uptime / 3600);
    Serial.print("h ");
    Serial.print((uptime % 3600) / 60);
    Serial.print("m ");
    Serial.print(uptime % 60);
    Serial.println("s");
    
    Serial.println("========================================");
    Serial.println();
    
    lastDebugTime = currentTime;
  }
}

void checkWiFiConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    unsigned long currentTime = millis();
    
    if (currentTime - wifiReconnectTime > 10000) {
      wifiReconnectTime = currentTime;
      Serial.println("⚠️  WiFi connection lost!");
      Serial.println("   Attempting to reconnect...");
      WiFi.disconnect();
      delay(100);
      WiFi.begin(ssid, password);
    }
  }
}

void loop() {
  // Check WiFi connection
  checkWiFiConnection();
  
  // Check and maintain MQTT connection
  if (!client.connected()) {
    reconnect();
  } else {
    client.loop();
  }
  
  // Read input pins (GPIO 13,12,14,27)
  readInputsWithDebounce();
  
  // Publish input status to web
  if (client.connected()) {
    publishAllStatus(false);
  }
  
  // Print periodic debug information
  printDebugInfo();
  
  delay(10);
}