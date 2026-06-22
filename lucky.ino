#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <esp_rom_sys.h>
#include <Preferences.h>

// ================= WIFI =================
const char* ssid = "ssid";
const char* password = "Kigali@231";

// ================= TELEGRAM =================
String botToken = "8760362357:AAHO04Mm87tFBC3kYvPHWk5Gww5AsYudsEo";
String chatID  = "8751831045";

long lastUpdateId = 0;
bool telegramInitialized = false;
unsigned long lastTelegramCheck = 0;
const unsigned long telegramInterval = 2000;

// Allowed Telegram user id (change to your Telegram user id)
// Set to 0 to disable authorization and accept commands from any user in the chat.
const long allowedTelegramUser = 8751831045;

// JSON document moved to global to avoid large stack usage
StaticJsonDocument<4096> jsonDoc;
Preferences prefs;

// Persisted desired position: -1 means no persistent goal
int desiredServoPosition = -1;
unsigned long lastPositionAttempt = 0;
const unsigned long positionRetryInterval = 5000; // retry every 5s

// ================= SERVER =================
WebServer server(80);

// ================= SERVO =================
Servo myServo;
const int servoPin = 14;
int servoPosition = 45;

// ================= BUZZER =================
const int buzzerPin = 13;
bool buzzerActive = false;

// ================= HTML =================
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32 Control</title>
</head>
<body style="text-align:center; font-family:Arial; margin-top:50px;">
<h1>ESP32 Door System</h1>

<button onclick="fetch('/open')">OPEN</button>
<button onclick="fetch('/close')">CLOSE</button>
<button onclick="fetch('/buzzer_on')">BUZZER ON</button>
<button onclick="fetch('/buzzer_off')">BUZZER OFF</button>

</body>
</html>
)rawliteral";

// ================= FUNCTIONS =================
void moveServo(int target){
    int current = myServo.read();

    if(current < target){
        for(int i=current;i<=target;i+=2){
            myServo.write(i);
            delay(10);
        }
    } else {
        for(int i=current;i>=target;i-=2){
            myServo.write(i);
            delay(10);
        }
    }
  // record last commanded position
  servoPosition = target;
}

bool reachedPosition(int target) {
  int pos = myServo.read();
  return abs(pos - target) <= 3;
}

// ================= TELEGRAM SEND =================
void sendTelegram(String message) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  // URL encode the message to handle special characters
  String encodedMsg = "";
  encodedMsg.reserve(message.length() * 4);
  for (int i = 0; i < message.length(); i++) {
    char c = message[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      encodedMsg += c;
    } else if (c == ' ') {
      encodedMsg += "%20";
    } else if (c == '\n') {
      encodedMsg += "%0A";
    } else {
      encodedMsg += "%";
      if (c < 16) encodedMsg += "0";
      encodedMsg += String(c, HEX);
    }
  }

  String url = "https://api.telegram.org/bot" + botToken +
               "/sendMessage?chat_id=" + chatID +
               "&text=" + encodedMsg;

  http.begin(client, url);
  int httpCode = http.GET();
  
  if (httpCode == 200) {
    String response = http.getString();
    Serial.println("✅ Telegram sent: " + message);
  } else {
    String err = http.errorToString(httpCode);
    Serial.println("❌ Telegram failed (HTTP " + String(httpCode) + "): " + err + " - " + message);
  }
  
  http.end();
}

// ================= TELEGRAM RECEIVE =================
void checkTelegramCommand() {

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  String url = "https://api.telegram.org/bot" + botToken +
               "/getUpdates?offset=" + String(lastUpdateId + 1);

  http.begin(client, url);
  int code = http.GET();

  if (!telegramInitialized) {
    // Ignore any old commands that were queued before this device started
    if (code == 200) {
      String payload = http.getString();
      jsonDoc.clear();
      deserializeJson(jsonDoc, payload);
      JsonArray result = jsonDoc["result"];
      for (JsonObject update : result) {
        long updateId = update["update_id"];
        if (updateId > lastUpdateId) {
          lastUpdateId = updateId;
        }
      }
    }
    telegramInitialized = true;
    http.end();
    return;
  }

  if (code == 200) {
    String payload = http.getString();

    jsonDoc.clear();
    deserializeJson(jsonDoc, payload);

    JsonArray result = jsonDoc["result"];

    for (JsonObject update : result) {

      long updateId = update["update_id"];

      if (updateId > lastUpdateId) {
        lastUpdateId = updateId;

        JsonVariant fromIdVar = update["message"]["from"]["id"];
        long fromId = 0;
        if (!fromIdVar.isNull()) {
          fromId = fromIdVar.as<long>();
        }
        if (fromId == 0) {
          JsonVariant chatIdVar = update["message"]["chat"]["id"];
          if (!chatIdVar.isNull()) {
            fromId = chatIdVar.as<long>();
            Serial.println("Fallback: using message.chat.id=" + String(fromId));
          }
        }
        String text = update["message"]["text"].as<String>();

        Serial.println("Received update " + String(updateId) + " from " + String(fromId) + ": " + text);

        if (allowedTelegramUser != 0 && fromId != 0 && fromId != allowedTelegramUser) {
          Serial.println("Ignoring command from unauthorized user: " + String(fromId));
          continue;
        }

        text.toLowerCase();  // 👈 makes commands case-insensitive

        if (text == "open") {
          Serial.println("Action: open - requested");
          desiredServoPosition = 90;
          prefs.putInt("desiredPos", desiredServoPosition);
          sendTelegram("🔁 Received 'open' — opening gate now. Will retry until open.");
          moveServo(desiredServoPosition);
          delay(500);
          if (reachedPosition(desiredServoPosition)) {
            sendTelegram("🚪 Gate OPENED");
            desiredServoPosition = -1;
            prefs.putInt("desiredPos", -1);
          } else {
            sendTelegram("⚠️ Gate not fully open yet, retrying.");
          }
        }
        else if (text == "close") {
          Serial.println("Action: close - requested");
          desiredServoPosition = 45;
          prefs.putInt("desiredPos", desiredServoPosition);
          sendTelegram("🔁 Received 'close' — closing gate now. Will retry until closed.");
          moveServo(desiredServoPosition);
          delay(500);
          if (reachedPosition(desiredServoPosition)) {
            sendTelegram("🚪 Gate CLOSED");
            desiredServoPosition = -1;
            prefs.putInt("desiredPos", -1);
          } else {
            sendTelegram("⚠️ Gate not fully closed yet, retrying.");
          }
        }
        else if (text == "buzzer on") {
          buzzerActive = true;
          digitalWrite(buzzerPin, HIGH);
          sendTelegram("🔊 Buzzer ON");
        }
        else if (text == "buzzer off") {
          buzzerActive = false;
          digitalWrite(buzzerPin, LOW);
          sendTelegram("🔇 Buzzer OFF");
        }
        else if (text == "/start") {
          sendTelegram("🤖 Commands:\nopen\nclose\nbuzzer on\nbuzzer off");
        }
        else {
          if (text.length() > 0) {
            sendTelegram("❗ Invalid command. Available: open, close, buzzer on, buzzer off");
          }
        }
      }
    }
  }

  http.end();
}

// ================= ROUTES =================
void handleRoot(){ server.send(200,"text/html",index_html); }

void handleOpen(){
  // Persist desired position so device will keep trying until reached
  desiredServoPosition = 90;
  prefs.putInt("desiredPos", desiredServoPosition);
  // attempt immediately
  moveServo(desiredServoPosition);
  if (reachedPosition(desiredServoPosition)) {
    desiredServoPosition = -1;
    prefs.putInt("desiredPos", -1);
    sendTelegram("🚪 Gate OPENED");
    server.send(200,"text/plain","OPEN");
  } else {
    sendTelegram("⚠️ Received open command, gate is moving and will retry until open.");
    server.send(202,"text/plain","OPEN - attempting (will retry)");
  }
}

void handleClose(){
  desiredServoPosition = 45;
  prefs.putInt("desiredPos", desiredServoPosition);
  moveServo(desiredServoPosition);
  if (reachedPosition(desiredServoPosition)) {
    desiredServoPosition = -1;
    prefs.putInt("desiredPos", -1);
    sendTelegram("🚪 Gate CLOSED");
    server.send(200,"text/plain","CLOSE");
  } else {
    sendTelegram("⚠️ Received close command, gate is moving and will retry until closed.");
    server.send(202,"text/plain","CLOSE - attempting (will retry)");
  }
}

void handleBuzzerOn(){
    buzzerActive = true;
    digitalWrite(buzzerPin, HIGH);
    server.send(200,"text/plain","BUZZER ON");
}

void handleBuzzerOff(){
    buzzerActive = false;
    digitalWrite(buzzerPin, LOW);
    server.send(200,"text/plain","BUZZER OFF");
}

// ================= SETUP =================
void setup(){
    Serial.begin(115200);

  // Print reset reason for diagnostics
  Serial.print("Reset reason: ");
  Serial.println(esp_rom_get_reset_reason(0));

    myServo.setPeriodHertz(50);
    myServo.attach(servoPin, 500, 2400);
    myServo.write(45);

    pinMode(buzzerPin, OUTPUT);
    digitalWrite(buzzerPin, LOW);

    WiFi.begin(ssid,password);

    while(WiFi.status()!=WL_CONNECTED){
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWiFi Connected");
    Serial.println(WiFi.localIP());

    server.on("/",handleRoot);
    server.on("/open",handleOpen);
    server.on("/close",handleClose);
    server.on("/buzzer_on",handleBuzzerOn);
    server.on("/buzzer_off",handleBuzzerOff);

    server.begin();

    // initialize preferences and resume any desired position from before reboot
    prefs.begin("gate", false);
    desiredServoPosition = prefs.getInt("desiredPos", -1);
    if (desiredServoPosition != -1) {
      Serial.println("Resuming desired position: " + String(desiredServoPosition));
      moveServo(desiredServoPosition);
      delay(500);
      if (reachedPosition(desiredServoPosition)) {
        if (desiredServoPosition >= 80) {
          sendTelegram("🚪 Gate OPENED after reboot");
        } else if (desiredServoPosition <= 50) {
          sendTelegram("🚪 Gate CLOSED after reboot");
        }
        desiredServoPosition = -1;
        prefs.putInt("desiredPos", -1);
      } else {
        if (desiredServoPosition >= 80) {
          sendTelegram("⚠️ Resuming open command after reboot. Gate is moving and will retry until open.");
        } else if (desiredServoPosition <= 50) {
          sendTelegram("⚠️ Resuming close command after reboot. Gate is moving and will retry until closed.");
        }
      }
    }

    sendTelegram("🚀 Gate system is ONLINE");
}

// ================= LOOP =================
void loop(){
  server.handleClient();

  // If a desired position is set (persisted), retry moving there periodically
  if (desiredServoPosition != -1 && !reachedPosition(desiredServoPosition)) {
    if (millis() - lastPositionAttempt > positionRetryInterval) {
      Serial.println("Retrying desired position: " + String(desiredServoPosition));
      moveServo(desiredServoPosition);
      lastPositionAttempt = millis();
      delay(200);
      if (reachedPosition(desiredServoPosition)) {
        // report success and clear persistent goal
        if (desiredServoPosition >= 80) sendTelegram("🚪 Gate OPENED");
        else if (desiredServoPosition <= 50) sendTelegram("🚪 Gate CLOSED");
        desiredServoPosition = -1;
        prefs.putInt("desiredPos", -1);
      }
    }
  }

    if (millis() - lastTelegramCheck > telegramInterval) {
        checkTelegramCommand();
        lastTelegramCheck = millis();
    }
}