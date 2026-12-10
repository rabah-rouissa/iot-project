#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "secrets.h"

#define SOIL_PIN  34
#define VALVE_PIN 26

#define MQTT_TOPIC    "smartgarden/moisture"
#define COMMAND_TOPIC "smartgarden/valve/command"

// TEST SWITCH: 0 = publish only, 1 = publish + subscribe
#define ENABLE_SUBSCRIBE 1

WiFiClientSecure net;
PubSubClient client(net);

unsigned long lastPublish = 0;
const unsigned long PUBLISH_INTERVAL = 5000;

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message received on: ");
  Serial.println(topic);

  StaticJsonDocument<128> doc;
  if (deserializeJson(doc, payload, length)) {
    Serial.println("Invalid JSON command!");
    return;
  }

  const char* valve = doc["valve"];
  if (!valve) { Serial.println("Valve command missing!"); return; }

  if (strcmp(valve, "open") == 0) {
    digitalWrite(VALVE_PIN, HIGH);
    Serial.println("VALVE OPEN");
  } else if (strcmp(valve, "close") == 0) {
    digitalWrite(VALVE_PIN, LOW);
    Serial.println("VALVE CLOSED");
  } else {
    Serial.println("Unknown valve command!");
  }
}

void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected!");
}

void setupAWS() {
  net.setCACert(AWS_CERT_CA);
  net.setCertificate(AWS_CERT_CRT);
  net.setPrivateKey(AWS_CERT_PRIVATE);

  client.setServer(AWS_IOT_ENDPOINT, 8883);
  client.setKeepAlive(60);
  client.setBufferSize(512);
  client.setCallback(mqttCallback);
}

void connectAWS() {
  Serial.println("Connecting to AWS IoT Core...");
  while (!client.connected()) {
    if (client.connect(THINGNAME)) {
      Serial.println("Connected to AWS IoT Core!");
#if ENABLE_SUBSCRIBE
      bool ok = client.subscribe(COMMAND_TOPIC, 0);  // QoS 0 only (AWS IoT limit)
      Serial.println(ok ? "Subscribe sent" : "Subscribe failed");
#endif
    } else {
      Serial.print("Connect failed, state = ");
      Serial.println(client.state());
      delay(3000);
    }
  }
}

void publishMoisture() {
  int raw = analogRead(SOIL_PIN);
  int moisture = constrain(map(raw, 0, 4095, 0, 100), 0, 100);

  StaticJsonDocument<128> doc;
  doc["deviceId"] = THINGNAME;
  doc["moisture"] = moisture;

  char payload[128];
  serializeJson(doc, payload);

  bool ok = client.publish(MQTT_TOPIC, payload);
  Serial.printf("publish=%d payload=%s\n", ok, payload);
}

void setup() {
  Serial.begin(115200);
  pinMode(VALVE_PIN, OUTPUT);
  digitalWrite(VALVE_PIN, LOW);

  connectWiFi();
  setupAWS();
  connectAWS();
}

void loop() {
  if (!client.connected()) {
    Serial.print("MQTT disconnected! state = ");
    Serial.println(client.state());
    connectAWS();
  }

  client.loop();  // runs every pass, no more 5 s blocking delay

  if (millis() - lastPublish >= PUBLISH_INTERVAL) {
    lastPublish = millis();
    publishMoisture();
  }
}