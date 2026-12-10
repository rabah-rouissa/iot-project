#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "secrets.h"

#define PIR_PIN     27
#define DOOR_PIN    14
#define WINDOW_PIN  13
#define SIREN_PIN   26

#define TOPIC_EVENTS "home/security/events"
#define TOPIC_STATUS "home/security/status"
#define TOPIC_CMD    "home/security/cmd"

const unsigned long STATUS_EVERY_MS = 30000;
const unsigned long SIREN_MS        = 10000;
const unsigned long DEBOUNCE_MS     = 50;

WiFiClientSecure net;
PubSubClient client(net);

struct Input {
  int pin;
  const char* name;
  bool stable;
  bool raw;
  unsigned long changedAt;
};

Input inputs[3] = {
  {PIR_PIN,    "pir",    false, false, 0},
  {DOOR_PIN,   "door",   false, false, 0},
  {WINDOW_PIN, "window", false, false, 0},
};

bool sirenOn = false;
unsigned long sirenUntil = 0;
unsigned long lastStatus = 0;

void setSiren(bool on) {
  sirenOn = on;
  digitalWrite(SIREN_PIN, on ? HIGH : LOW);
  Serial.printf("Siren -> %s\n", on ? "ON" : "OFF");
}

void publishEvent(const char* sensor, bool intrusion) {
  StaticJsonDocument<192> doc;
  doc["thing"] = THINGNAME;
  doc["sensor"] = sensor;
  doc["intrusion"] = intrusion;
  doc["uptime_s"] = millis() / 1000;

  char buf[192];
  serializeJson(doc, buf);
  bool ok = client.publish(TOPIC_EVENTS, buf);
  Serial.printf("Event %s %s\n", buf, ok ? "OK" : "FAILED");
}

void publishStatus() {
  StaticJsonDocument<192> doc;
  doc["thing"] = THINGNAME;
  doc["motion"] = inputs[0].stable;
  doc["door"] = inputs[1].stable ? "open" : "closed";
  doc["window"] = inputs[2].stable ? "open" : "closed";
  doc["siren"] = sirenOn;

  char buf[192];
  serializeJson(doc, buf);
  bool ok = client.publish(TOPIC_STATUS, buf);
  Serial.printf("Status %s %s\n", buf, ok ? "OK" : "FAILED");
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message received on: ");
  Serial.println(topic);

  StaticJsonDocument<128> doc;
  if (deserializeJson(doc, payload, length)) {
    Serial.println("Invalid JSON command!");
    return;
  }

  const char* s = doc["siren"];
  if (!s) { Serial.println("Siren command missing!"); return; }

  setSiren(strcmp(s, "on") == 0);
  sirenUntil = 0;
  publishStatus();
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
      bool ok = client.subscribe(TOPIC_CMD, 0);
      Serial.println(ok ? "Subscribe sent" : "Subscribe failed");
      publishStatus();
    } else {
      Serial.print("Connect failed, state = ");
      Serial.println(client.state());
      delay(3000);
    }
  }
}

void pollInputs() {
  unsigned long now = millis();
  for (int i = 0; i < 3; i++) {
    Input& in = inputs[i];
    bool r = digitalRead(in.pin) == HIGH;

    if (r != in.raw) { in.raw = r; in.changedAt = now; }

    if (in.raw != in.stable && now - in.changedAt >= DEBOUNCE_MS) {
      in.stable = in.raw;
      if (in.stable) {
        publishEvent(in.name, true);
        setSiren(true);
        sirenUntil = millis() + SIREN_MS;
      } else {
        publishEvent(in.name, false);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(PIR_PIN, INPUT);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  pinMode(WINDOW_PIN, INPUT_PULLUP);
  pinMode(SIREN_PIN, OUTPUT);
  setSiren(false);

  for (int i = 0; i < 3; i++)
    inputs[i].raw = inputs[i].stable = (digitalRead(inputs[i].pin) == HIGH);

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
  client.loop();

  pollInputs();

  if (sirenOn && sirenUntil && (long)(millis() - sirenUntil) >= 0) {
    sirenUntil = 0;
    setSiren(false);
  }

  if (millis() - lastStatus >= STATUS_EVERY_MS) {
    lastStatus = millis();
    publishStatus();
  }
}