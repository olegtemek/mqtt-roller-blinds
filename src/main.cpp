#include <Arduino.h>
#include <config.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "roller_blind.h"

const int BLIND_COUNT = 2;
RollerBlind blinds[BLIND_COUNT] = {
    RollerBlind(16, 17, 4, 45000, 4800, 220, 120),   // a4988: 2000 steps / 100 speed = 20 sec
    RollerBlind(18, 19, 5, 45000, 38000, 1800, 800), // tmc2209: 40000 steps / 2000 speed = 20 sec
};

WiFiClient espClient;
PubSubClient client(espClient);
Preferences sharedPrefs;

unsigned long subscribeTime = 0;
const unsigned long IGNORE_RETAINED_MS = 100;

void publishHADiscovery()
{
  String discoveryTopic = String(HA_DISCOVERY_PREFIX) + "/cover/" + String(DEVICE_ID) + "/config";

  JsonDocument doc;

  doc["name"] = DEVICE_NAME;
  doc["unique_id"] = DEVICE_ID;
  doc["device_class"] = "blind";

  // Команды
  doc["command_topic"] = MQTT_TOPIC_SET;
  doc["position_topic"] = MQTT_TOPIC_POSITION;
  doc["set_position_topic"] = MQTT_TOPIC_SET;
  doc["state_topic"] = MQTT_TOPIC_STATE;

  // Шаблоны для преобразования состояния
  doc["payload_open"] = "OPEN";
  doc["payload_close"] = "CLOSE";
  doc["payload_stop"] = "STOP";
  doc["state_open"] = "open";
  doc["state_closed"] = "closed";

  // Позиция
  doc["position_open"] = 100;
  doc["position_closed"] = 0;

  JsonObject device = doc["device"].to<JsonObject>();
  JsonArray identifiers = device["identifiers"].to<JsonArray>();
  identifiers.add(DEVICE_ID);
  device["name"] = DEVICE_NAME;
  device["model"] = "ESP32 Roller Blind";
  device["manufacturer"] = "DIY";

  String output;
  serializeJson(doc, output);

  bool result = client.publish(discoveryTopic.c_str(), output.c_str(), true);

  if (!result)
  {
    Serial.println("ERROR: Failed to publish HA Discovery config!");
  }
}

void mqttCallback(char *topic, byte *payload, unsigned int length)
{
  String msg;
  for (unsigned int i = 0; i < length; i++)
    msg += (char)payload[i];
  msg.trim();
  Serial.println(msg);

  if (subscribeTime > 0 && millis() - subscribeTime < IGNORE_RETAINED_MS)
  {
    Serial.println("Ignoring retained message");
    return;
  }

  if (msg.equalsIgnoreCase("OPEN"))
  {
    for (int i = 0; i < BLIND_COUNT; i++)
      blinds[i].moveToTop();
  }
  else if (msg.equalsIgnoreCase("CLOSE"))
  {
    for (int i = 0; i < BLIND_COUNT; i++)
      blinds[i].moveToZero();
  }
  else if (msg.equalsIgnoreCase("STOP"))
  {
    for (int i = 0; i < BLIND_COUNT; i++)
      blinds[i].stop();
  }
  else
  {
    int percent = msg.toInt();
    if (percent >= 0 && percent <= 100)
    {
      for (int i = 0; i < BLIND_COUNT; i++)
        blinds[i].moveToPercent(percent);
    }
  }
}

void reconnectWiFi()
{
  Serial.println("WiFi disconnected, reconnecting...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20)
  {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println("\nWiFi reconnected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
  }
  else
  {
    Serial.println("\nWiFi reconnect failed, will retry...");
  }
}

void reconnectMQTT()
{
  // Сначала проверяем WiFi
  if (WiFi.status() != WL_CONNECTED)
  {
    reconnectWiFi();
    if (WiFi.status() != WL_CONNECTED)
      return; // WiFi не подключен, выходим и пробуем в следующем loop()
  }

  Serial.print("Connecting to MQTT broker ");
  Serial.print(MQTT_HOST);
  Serial.print(":");
  Serial.println(MQTT_PORT);

  if (client.connect(HOSTNAME, MQTT_USER, MQTT_PASS))
  {
    Serial.println("MQTT connected!");
    Serial.print("Subscribing to: ");
    Serial.println(MQTT_TOPIC_SET);
    client.subscribe(MQTT_TOPIC_SET);
    subscribeTime = millis();

    // Публикуем конфигурацию для Home Assistant Discovery
    Serial.println("Publishing HA Discovery...");
    publishHADiscovery();
  }
  else
  {
    Serial.print("MQTT connection failed, rc=");
    Serial.println(client.state());
  }
}

void setup()
{
  Serial.begin(9600);
  delay(1000);

  Serial.println("\n\n=== ESP32 Roller Blind Controller ===");
  Serial.print("Device: ");
  Serial.println(HOSTNAME);

  sharedPrefs.begin("blinds-shared", false);
  int sharedPercent = sharedPrefs.getInt("percent", 0);
  Serial.printf("Shared position restored: %d%%\n", sharedPercent);

  for (int i = 0; i < BLIND_COUNT; i++)
    blinds[i].begin(i, sharedPercent);

  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED)
  {
    Serial.printf("status: %d\n", WiFi.status());
    Serial.print(".");
    delay(1000);
  }
  Serial.println("\nWiFi connected!");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  client.setServer(MQTT_HOST, MQTT_PORT);
  client.setCallback(mqttCallback);
  client.setBufferSize(1024);

  Serial.println("Setup complete!");
}

void loop()
{
  static unsigned long lastReconnectAttempt = 0;

  if (!client.connected())
  {
    unsigned long now = millis();
    if (now - lastReconnectAttempt > 5000)
    {
      lastReconnectAttempt = now;
      reconnectMQTT();
    }
  }
  client.loop();

  for (int i = 0; i < BLIND_COUNT; i++)
    blinds[i].update();

  // Сохраняем общую позицию когда любой мотор остановился
  for (int i = 0; i < BLIND_COUNT; i++)
  {
    if (blinds[i].hasJustStopped())
    {
      int percent = blinds[0].getPositionPercent();
      sharedPrefs.putInt("percent", percent);
      Serial.printf("Shared position saved: %d%%\n", percent);
      break;
    }
  }

  // Проверка таймаута и отправка уведомления
  for (int i = 0; i < BLIND_COUNT; i++)
  {
    if (blinds[i].hasTimeoutOccurred())
    {
      String alertMsg = "‼️ CRITICAL\n\nROLLER BLIND " + String(i) + " TIMEOUT\n\ncheck device: " + String(HOSTNAME);
      client.publish(MQTT_TOPIC_ALERT, alertMsg.c_str(), true);
      blinds[i].clearTimeoutFlag();
    }
  }

  static unsigned long lastStatus = 0;
  if (millis() - lastStatus > 1000)
  {
    lastStatus = millis();

    // Определяем состояние на основе первого мотора (все управляются синхронно)
    String state;
    bool anyMoving = false;
    for (int i = 0; i < BLIND_COUNT; i++)
    {
      if (blinds[i].isMoving())
      {
        anyMoving = true;
        break;
      }
    }

    if (anyMoving)
    {
      state = "moving";
    }
    else
    {
      long step = blinds[0].getCurrentStep();
      if (step >= blinds[0].getStepsToTop())
        state = "open";
      else if (step <= 0)
        state = "closed";
      else
        state = "stopped";
    }

    client.publish(MQTT_TOPIC_STATE, state.c_str(), true);

    // Отправляем текущую позицию в процентах (первого мотора)
    int position = blinds[0].getPositionPercent();
    String positionStr = String(position);
    client.publish(MQTT_TOPIC_POSITION, positionStr.c_str(), true);
  }
}