#include <Arduino.h>
#include <config.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "roller_blind.h"

RollerBlind blind(18, 17, 16, 255, 45000, 40000, 2000, 1000);

WiFiClient espClient;
PubSubClient client(espClient);

void publishHADiscovery()
{
  String discoveryTopic = String(HA_DISCOVERY_PREFIX) + "/cover/" + String(DEVICE_ID) + "/config";

  Serial.print("Discovery topic: ");
  Serial.println(discoveryTopic);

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

  Serial.println("Publishing HA Discovery config:");
  Serial.println(output);
  Serial.print("JSON size: ");
  Serial.println(output.length());

  bool result = client.publish(discoveryTopic.c_str(), output.c_str(), true);

  if (result)
  {
    Serial.println("HA Discovery config published successfully!");
  }
  else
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

  if (msg.equalsIgnoreCase("OPEN"))
    blind.moveToTop();
  else if (msg.equalsIgnoreCase("CLOSE"))
    blind.moveToZero();
  else if (msg.equalsIgnoreCase("STOP"))
    blind.stop();
  else
  {
    // Пробуем распарсить как число (процент)
    int percent = msg.toInt();
    if (percent >= 0 && percent <= 100)
    {
      blind.moveToPercent(percent);
    }
  }
}

void reconnectMQTT()
{
  Serial.println("TRY TO RECONNECT TO MQTT");
  while (!client.connected())
  {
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

      // Публикуем конфигурацию для Home Assistant Discovery
      Serial.println("Publishing HA Discovery...");
      publishHADiscovery();
    }
    else
    {
      Serial.print("MQTT connection failed, rc=");
      Serial.println(client.state());
      Serial.println("Retrying in 5 seconds...");
      delay(5000);
    }
  }
}

void setup()
{
  Serial.begin(9600);
  delay(1000);

  Serial.println("\n\n=== ESP32 Roller Blind Controller ===");
  Serial.print("Device: ");
  Serial.println(HOSTNAME);

  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  WiFi.setHostname(HOSTNAME);
  while (WiFi.status() != WL_CONNECTED)
  {
    Serial.print(".");
    delay(1000);
  }
  Serial.println("\nWiFi connected!");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  blind.begin();

  client.setServer(MQTT_HOST, MQTT_PORT);
  client.setCallback(mqttCallback);
  client.setBufferSize(1024);

  Serial.println("Setup complete!");
}

void loop()
{
  if (!client.connected())
    reconnectMQTT();
  client.loop();

  blind.update();

  // Проверка таймаута и отправка уведомления
  if (blind.hasTimeoutOccurred())
  {
    String alertMsg = "‼️ CRITICAL\n\nROLLER BLIND TIMEOUT\n\ncheck device: " + String(HOSTNAME);
    client.publish(MQTT_TOPIC_ALERT, alertMsg.c_str(), true);
    blind.clearTimeoutFlag();
  }

  static unsigned long lastStatus = 0;
  if (millis() - lastStatus > 1000)
  {
    lastStatus = millis();

    String state;

    if (blind.isMoving())
    {
      state = "moving";
    }
    else
    {
      long step = blind.getCurrentStep();
      if (step >= blind.getStepsToTop())
        state = "open";
      else if (step <= 0)
        state = "closed";
      else
        state = "stopped";
    }

    client.publish(MQTT_TOPIC_STATE, state.c_str(), true);

    // Отправляем текущую позицию в процентах
    int position = blind.getPositionPercent();
    String positionStr = String(position);
    client.publish(MQTT_TOPIC_POSITION, positionStr.c_str(), true);
  }
}