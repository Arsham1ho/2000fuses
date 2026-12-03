#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <FS.h>
#include "secrets.h"

const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

ESP8266WebServer server(80);

void setup() {
  Serial.begin(9600);

  if (!SPIFFS.begin()) {
    Serial.println("SPIFFS failed");
    return;
  }

  WiFi.begin(ssid, password);
  Serial.print("\nConnecting to " + String(ssid));
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nIP address: " + WiFi.localIP().toString());

  server.serveStatic("/", SPIFFS, "/index.html");
  server.serveStatic("/style.css", SPIFFS, "/style.css");
  server.serveStatic("/script.js", SPIFFS, "/script.js");
  server.serveStatic("/favicon.ico", SPIFFS, "/favicon.png");

  server.on("/forwards10", []() { handleMove(10); });
  server.on("/forwards50", []() { handleMove(50); });
  server.on("/backwards10", []() { handleMove(-10); });
  server.on("/backwards50", []() { handleMove(-50); });
  server.on("/compass", handleCompass);
  server.on("/find", handleFind);
  server.on("/speed", handleSpeed);
  server.on("/ping", handlePing);
  server.onNotFound(handleNotFound);

  server.begin();
}

void loop() {
  server.handleClient();
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Not Found");
}

void handleMove(int distance) {
  Serial.println("Move:" + String(distance));
  server.send(200);
}

void handleCompass() {
  if (server.hasArg("value")) {
    Serial.println("Turn:" + server.arg("value"));
  }
  server.send(200);
}

void handleFind() {
  String dir = server.arg("dir");
  if (dir == "North" || dir == "East" || dir == "South" || dir == "West") {
    Serial.println("find:" + dir);
    server.send(200);
  } else {
    server.send(400, "text/plain", "bad direction");
  }
}

void handleSpeed() {
  int speed = server.arg("value").toInt();
  if (speed >= 20 && speed <= 100) {
    Serial.println("Speed:" + String(speed));
    server.send(200);
  } else {
    server.send(400, "text/plain", "speed must be 20-100");
  }
}

void handlePing() {
  Serial.println("Ping"); // ERROR handling
  server.send(200);
}
