#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <RTClib.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <FastLED.h>  //https://github.com/FastLED/FastLED
#include "secrets.h"

// Number of LEDs
#define NUM_LEDS 28

// Data pin connected to LED strip
#define DATA_PIN D3

// --- WiFi Credentials ---
const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;

// --- Global Objects ---
ESP8266WebServer server(80);
bool isLunching = false;
bool ledIsOn = true;

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600, 60000);

// --- Global State Variable ---
JsonDocument alarms;
JsonDocument scheduledNotifications;
const int stripPin = 5;
bool gReverseDirection = false;
CRGB leds[NUM_LEDS];

// --- Function Prototypes ---
void checkForProcedure();

void scheduleNotification();
void deleteScheduleNotification();
void listScheduleNotification();
void handleDeviceStatus();
void handlePOSTalarms();
void handleGETalarms();
void handleNotFound();
void toggleLedState();
void removeAlarm();

void setup() {
  Serial.begin(9600);
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  //--- begin led setup ---
  FastLED.addLeds<WS2812, DATA_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(50);
  Serial.println("Starting up...");

  // --- Connect to WiFi ---
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.println("Connecting...");
    wifiLoading();
  }
  fill_solid(leds, NUM_LEDS, CRGB::Orange2);
  FastLED.show();
  Serial.println("\nWiFi connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // --- Define Server Routes ---
  server.on("/status", HTTP_GET, handleDeviceStatus);  // <-- NEW: Handle GET requests at /led
  server.on("/alarms", HTTP_POST, handlePOSTalarms);
  server.on("/alarms", HTTP_GET, handleGETalarms);  // Handles POST requests at /led
  server.on("/setSchedule", HTTP_POST, scheduleNotification);
  server.on("/remSchedule", HTTP_POST, deleteScheduleNotification);
  server.on("/listSchedule", HTTP_GET, listScheduleNotification);
  server.on("/toggleLed", HTTP_POST, toggleLedState);
  server.on("/removeAlarm", HTTP_POST, removeAlarm);
  server.onNotFound(handleNotFound);

  // --- Start the Server ---
  timeClient.begin();
  server.begin();
  Serial.println("HTTP server started");
  delay(1000);
  FastLED.clear();
  FastLED.show();
  ledIsOn = false;
}

void loop() {
  server.handleClient();
  timeClient.update();
  if (!isLunching) {
    checkForProcedure();
  }
  delay(500);
}

// --- Handler Functions ---

/**
 * @brief check if an alarm exists in the current saved alarms 
 * before saving a new one
 */
void checkIfAlarmExists(JsonDocument& doc) {
  // assume doc is an array of alarms
  for (JsonObject obj : doc.as<JsonArray>()) {
    const char* newId = obj["id"];

    bool exists = false;
    for (JsonObject elem : alarms.as<JsonArray>()) {
      const char* existingId = elem["id"];
      if (strcmp(newId, existingId) == 0) {
        Serial.print("Already exists: ");
        Serial.println(newId);
        exists = true;
        break;
      }
    }

    if (!exists) {
      Serial.print("Adding new alarm: ");
      Serial.println(newId);
      alarms.add(obj);
    }
  }
}

/**
 * @brief make a loading animation when connecting to wifi 
 * 
 */
void wifiLoading(void) {
  /* function wifiLoading */
  ////LEDS Strip scenario
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CRGB::Orange2;
    FastLED.show();
    delay(50);
  }

  delay(500);

  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CRGB::Black;
    FastLED.show();
    delay(50);
  }

  delay(500);
}


/**
* @brief check if an alarm is ready for a light up sequence
*
*/

void checkForProcedure() {
  JsonArray arr = scheduledNotifications.as<JsonArray>();
  bool exists = false;
  //Serial.println(timeClient.getFormattedTime());
  for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
    const char* alarmTime = (*it)["startTime"];
    const String currentTime = timeClient.getFormattedTime();
    if (strcmp(alarmTime, currentTime.substring(0, 5).c_str()) == 0) {
      Serial.print("Alarm was lunched: ");
      Serial.println(String(alarmTime) + " == " + currentTime.substring(0, 5));
      exists = true;
      isLunching = true;
      JsonDocument temp = *it;
      lightProcedure(temp);
      break;
    }
  }
}

/**
* @brief makes light procedure starts
*
*/
void lightProcedure(JsonDocument& doc) {
  Serial.println("Starting blink...");
  JsonArray alarm = doc.as<JsonArray>();
  // Prepare lamp
  //sendToLamp(ip, 0, color, 4);

  FastLED.setBrightness(0);
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CRGB::Black;
    FastLED.show();
    delay(0);
  }
  delay(1000);

  float steps = (float)alarm["brightness"] / alarm["sunriseTime"];
  float currentStep = steps;
  int multiplier = 1;
  int bright = 0;

  if (isLunching) {
    while (multiplier - 1 < alarm["sunriseTime"]) {
      server.handleClient(); 
      if (isLunching) {
        bright = floor(currentStep * multiplier);
        //sendToLamp(ip, bright);
        FastLED.setBrightness(bright);
        for (int i = 0; i < NUM_LEDS; i++) {
          leds[i] = CRGB::Orange2;
          FastLED.show();
          delay(0);
        }
        Serial.println(bright);
        multiplier++;
        for (int k=0; k < 60; k++) {
           server.handleClient();
           if(!isLunching) break; 
           delay(1000);
        }
      } else {
        //sendToLamp(ip, alarm.brightness);
        FastLED.setBrightness(bright);
        fill_solid(leds, NUM_LEDS, CRGB::Orange);
        FastLED.show();
        Serial.println(bright);
        break;
      }
    }
  } else {
    Serial.println("Alarm stopped before execution");
  }

  Serial.println("Finished successfully");
  isLunching = false;  // reset
}

// ------ Network request management ------

/**
 * @brief schedule alarm lightUp
 * 
 */
void toggleLedState() {

  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Body not found");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received body:");
  Serial.println(body);

  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, body);

  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  if (ledIsOn) {
    for (int i = 0; i < NUM_LEDS; i++) {
      leds[i] = CRGB::Black;
      FastLED.show();
      delay(0);
    }
    ledIsOn = false;
  } else {
    for (int i = 0; i < NUM_LEDS; i++) {
      leds[i] = CRGB::Orange2;
      FastLED.show();
      delay(0);
    }
    ledIsOn = true;
  }
  server.send(200, "application/json", "{\"status\":\"success\"}");
}


/**
 * @brief schedule alarm lightUp
 * 
 */
void scheduleNotification() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Body not found");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received body:");
  Serial.println(body);

  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, body);

  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  scheduledNotifications.add(doc);
  Serial.println("New scheduled notification");
  serializeJsonPretty(scheduledNotifications, Serial);
  server.send(200, "application/json", "{\"status\":\"success\"}");
}

/**
 * @brief removed scheduled alarm
 * 
 */
void deleteScheduleNotification() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Body not found");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received body:");
  Serial.println(body);

  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, body);
  const char* deleteID = doc["id"];

  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  bool exists = false;
  /*  for (JsonObject elem : scheduledNotifications.as<JsonArray>()) {
    const char* existingId = elem["id"];
    if (strcmp(deleteID, existingId) == 0) {
      Serial.print("Unscheduled the alarm: ");
      Serial.println(deleteID);
      //scheduledNotifications.remove(elem);
      exists = true;
      break;
    }
  } */
  JsonArray arr = scheduledNotifications.as<JsonArray>();

  for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
    const char* existingId = (*it)["id"];
    if (strcmp(existingId, deleteID) == 0) {
      arr.remove(it);
      Serial.print("Unscheduled the alarm: ");
      Serial.println(deleteID);
      exists = true;
      break;
    }
  }

  if (!exists) {
    Serial.print("Oops alarm not in db ");
    Serial.println(deleteID);
  }

  Serial.println("New list of scheduled notifications: ");
  serializeJsonPretty(scheduledNotifications, Serial);
  server.send(200, "application/json", "{\"status\":\"success\"}");
}

/**
 * @brief list scheduled alarms
 * 
 */
void listScheduleNotification() {
  Serial.println("GET request received for /listSchedule");

  if (scheduledNotifications.isNull()) {
    scheduledNotifications.to<JsonArray>();
  }

  String output;
  serializeJson(scheduledNotifications, output);
  
  if (output == "null") {
    output = "[]";
  }

  server.send(200, "application/json", output);
}

/**
 * @brief Handles the incoming GET request on the /status endpoint.
 *        Responds with the current devices infos
 */
void handleDeviceStatus() {
  Serial.println("GET request received for /status");

  // Create a JSON response
  JsonDocument doc;
  doc["ip_address"] = WiFi.localIP().toString();
  doc["stripState"] = ledIsOn;
  doc["signal"] = WiFi.RSSI();

  // Serialize the JSON document to a String
  String output;
  serializeJson(doc, output);

  // Send the response
  server.send(200, "application/json", output);
}


/**
 * @brief Handles the incoming POST request on the /alarms endpoint.
 *        Parses JSON to store new oncoming alarms
 */
void handlePOSTalarms() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Body not found");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received body:");
  Serial.println(body);

  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, body);

  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  checkIfAlarmExists(doc);
  Serial.println("New alarm value: ");
  serializeJsonPretty(alarms, Serial);

  // Serialize the JSON document to a String
  String output;
  serializeJson(alarms, output);

  server.send(200, "application/json", output);
}


/**
 * @brief Remove an alarm from the list
 */
void removeAlarm() {
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Body not found");
    return;
  }

  String body = server.arg("plain");
  Serial.println("Received body to delete:");
  Serial.println(body);

  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, body);

  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    server.send(400, "text/plain", "Invalid JSON");
    return;
  }

  // Get the main list of saved alarms
  JsonArray storedAlarms = alarms.as<JsonArray>();

  // Helper logic to delete an ID from the stored list
  auto deleteById = [&](const char* idToDelete) {
    for (JsonArray::iterator it = storedAlarms.begin(); it != storedAlarms.end(); ++it) {
      const char* existingId = (*it)["id"];
      if (strcmp(existingId, idToDelete) == 0) {
        Serial.print("Deleting ID: ");
        Serial.println(idToDelete);
        storedAlarms.remove(it);
        return; // Stop searching after deleting
      }
    }
    Serial.print("ID not found: ");
    Serial.println(idToDelete);
  };

  // --- FIX: Check if input is Object or Array ---
  if (doc.is<JsonObject>()) {
    // Case 1: Client sent a single object (Your logs show this case)
    deleteById(doc["id"]);
  } 
  else if (doc.is<JsonArray>()) {
    // Case 2: Client sent an array of objects
    for (JsonObject obj : doc.as<JsonArray>()) {
      deleteById(obj["id"]);
    }
  }
  // ---------------------------------------------

  Serial.println("Updated alarm list: ");
  serializeJsonPretty(alarms, Serial);
  server.send(200, "application/json", "{\"status\":\"success\"}");
}

/**
 * @brief Handles the incoming POST request on the /alarms endpoint.
 *         Responds with the current stored alarms
 */
void handleGETalarms() {
  Serial.println("GET request received for /alarms");

  // Serialize the JSON document to a String
  String output;
  serializeJson(alarms, output);

  // Send the response
  Serial.println("Value sent: ");
  Serial.print(output);
  server.send(200, "application/json", output);
}


/**
 * @brief Handles requests to unknown URLs.
 */
void handleNotFound() {
  String message = "File Not Found\n\n";
  message += "URI: ";
  message += server.uri();
  message += "\nMethod: ";
  message += (server.method() == HTTP_GET) ? "GET" : "POST";
  message += "\n";
  server.send(404, "text/plain", message);
}