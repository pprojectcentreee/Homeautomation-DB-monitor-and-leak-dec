#include <WiFi.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>
#include <PZEM004Tv30.h>

// WiFi credentials
const char* ssid = "CMRIT IC";
const char* password = "";

// MQTT Broker settings
const char* mqtt_server = "q02b2b22.ala.us-east-1.emqxsl.com";
const int mqtt_port = 8883;
const char* mqtt_user = "santh123";
const char* mqtt_password = "santh123";
const char* mqtt_client_id = "sandy";

// Input status topics (publish to web)
const char* topic_input1 = "home/input1";
const char* topic_input2 = "home/input2";
const char* topic_input3 = "home/input3";
const char* topic_input4 = "home/input4";

// Control topics (receive from web)
const char* topic_control1 = "home/control1";
const char* topic_control2 = "home/control2";
const char* topic_control3 = "home/control3";
const char* topic_control4 = "home/control4";

// PZEM Data Topics
const char* topic_pzem_voltage = "home/pzem/voltage";
const char* topic_pzem_current = "home/pzem/current";
const char* topic_pzem_power = "home/pzem/power";
const char* topic_pzem_energy = "home/pzem/energy";
const char* topic_pzem_frequency = "home/pzem/frequency";
const char* topic_pzem_pf = "home/pzem/powerfactor";

// Input pins for monitoring (GPIO 13, 12, 14, 27)
const int INPUT_PINS[] = {13, 12, 14, 27};
const char* INPUT_NAMES[] = {"GPIO 13", "GPIO 12", "GPIO 14", "GPIO 27"};

// Relay output pins - ACTIVE LOW (GPIO 23, 18, 19, 2)
const int RELAY_PINS[] = {23, 18, 19, 2};
const char* RELAY_NAMES[] = {"Relay 1 (GPIO 23)", "Relay 2 (GPIO 18)", "Relay 3 (GPIO 19)", "Relay 4 (GPIO 2)"};

// PZEM pins
const int PZEM_RX = 16;
const int PZEM_TX = 17;

const int NUM_INPUTS = 4;

// Input monitoring variables
unsigned long lastDebounceTime[NUM_INPUTS] = {0, 0, 0, 0};
int lastPinState[NUM_INPUTS] = {HIGH, HIGH, HIGH, HIGH};
bool currentStatus[NUM_INPUTS] = {false, false, false, false};
bool lastPublishedStatus[NUM_INPUTS] = {false, false, false, false};

const unsigned long DEBOUNCE_DELAY = 50;

// PZEM Setup
HardwareSerial pzemSerial(2);
PZEM004Tv30 pzem(pzemSerial, PZEM_RX, PZEM_TX);

WiFiClientSecure espClient;
PubSubClient client(espClient);

unsigned long lastPublishTime = 0;
const unsigned long PUBLISH_INTERVAL = 100;
unsigned long lastPzemRead = 0;
const unsigned long PZEM_INTERVAL = 5000;
unsigned long lastDebugTime = 0;
const unsigned long DEBUG_INTERVAL = 10000;
unsigned long wifiReconnectTime = 0;
unsigned long mqttReconnectTime = 0;

void setup() {
  Serial.begin(9600);
  delay(1000);
  
  Serial.println();
  Serial.println("========================================");
  Serial.println("  ESP32 COMPLETE CONTROL SYSTEM");
  Serial.println("  Inputs: GPIO 13,12,14,27");
  Serial.println("  Relays: GPIO 23,18,19,2 (Active LOW)");
  Serial.println("  PZEM: GPIO 16(RX), 17(TX)");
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
  
  // Initialize PZEM
  Serial.println("🔌 Initializing PZEM-004T...");
  pzemSerial.begin(9600, SERIAL_8N1, PZEM_RX, PZEM_TX);
  Serial.print("  ✓ PZEM RX: GPIO ");
  Serial.println(PZEM_RX);
  Serial.print("  ✓ PZEM TX: GPIO ");
  Serial.println(PZEM_TX);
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
    
    if (client.connect(mqtt_client_id, mqtt_user, mqtt_password)) {
      Serial.println("  ✅ MQTT Connected Successfully!");
      Serial.print("  Client ID: ");
      Serial.println(mqtt_client_id);
      Serial.println();
      
      // Subscribe to control topics only
      Serial.println("📥 Subscribing to control topics...");
      client.subscribe(topic_control1);
      client.subscribe(topic_control2);
      client.subscribe(topic_control3);
      client.subscribe(topic_control4);
      
      Serial.println("  ✓ home/control1");
      Serial.println("  ✓ home/control2");
      Serial.println("  ✓ home/control3");
      Serial.println("  ✓ home/control4");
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

// Read and publish PZEM data
void readPZEM() {
  Serial.println("\n╔════════════════════════════════════════╗");
  Serial.println("║    ⚡ PZEM-004T ENERGY MONITORING      ║");
  Serial.println("╚════════════════════════════════════════╝");
  
  float voltage = pzem.voltage();
  if (!isnan(voltage)) {
    Serial.print("Voltage      : ");
    Serial.print(voltage, 2);
    Serial.println(" V");
    client.publish(topic_pzem_voltage, String(voltage, 2).c_str());
  } else {
    Serial.println("Voltage      : Error");
    client.publish(topic_pzem_voltage, "0");
  }

  float current = pzem.current();
  if (!isnan(current)) {
    Serial.print("Current      : ");
    Serial.print(current, 3);
    Serial.println(" A");
    client.publish(topic_pzem_current, String(current, 3).c_str());
  } else {
    Serial.println("Current      : Error");
    client.publish(topic_pzem_current, "0");
  }

  float power = pzem.power();
  if (!isnan(power)) {
    Serial.print("Power        : ");
    Serial.print(power, 2);
    Serial.println(" W");
    client.publish(topic_pzem_power, String(power, 2).c_str());
  } else {
    Serial.println("Power        : Error");
    client.publish(topic_pzem_power, "0");
  }

  float energy = pzem.energy();
  if (!isnan(energy)) {
    Serial.print("Energy       : ");
    Serial.print(energy, 3);
    Serial.println(" kWh");
    client.publish(topic_pzem_energy, String(energy, 3).c_str());
  } else {
    Serial.println("Energy       : Error");
    client.publish(topic_pzem_energy, "0");
  }

  float frequency = pzem.frequency();
  if (!isnan(frequency)) {
    Serial.print("Frequency    : ");
    Serial.print(frequency, 1);
    Serial.println(" Hz");
    client.publish(topic_pzem_frequency, String(frequency, 1).c_str());
  } else {
    Serial.println("Frequency    : Error");
    client.publish(topic_pzem_frequency, "0");
  }

  float pf = pzem.pf();
  if (!isnan(pf)) {
    Serial.print("Power Factor : ");
    Serial.println(pf, 2);
    client.publish(topic_pzem_pf, String(pf, 2).c_str());
  } else {
    Serial.println("Power Factor : Error");
    client.publish(topic_pzem_pf, "0");
  }
  
  Serial.println("----------------------------------------");
  Serial.println("✅ PZEM data published to MQTT");
  Serial.println("========================================\n");
}

void printDebugInfo() {
  unsigned long currentTime = millis();
  
  if (currentTime - lastDebugTime >= DEBUG_INTERVAL) {
    Serial.println("========================================");
    Serial.println("📊 SYSTEM STATUS");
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
  
  // Read PZEM data periodically
  unsigned long currentMillis = millis();
  if (currentMillis - lastPzemRead >= PZEM_INTERVAL) {
    lastPzemRead = currentMillis;
    if (client.connected()) {
      readPZEM();
    }
  }
  
  // Print periodic debug information
  printDebugInfo();
  
  delay(10);
}