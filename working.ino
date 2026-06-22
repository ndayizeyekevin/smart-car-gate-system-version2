#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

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
        for(int i=current;i<=target;i+=3){
            myServo.write(i);
            delay(5);
        }
    } else {
        for(int i=current;i>=target;i-=3){
            myServo.write(i);
            delay(5);
        }
    }
}

// ================= TELEGRAM SEND =================
void sendTelegram(String message) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  // URL encode the message to handle special characters
  String encodedMsg = "";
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
    Serial.println("❌ Telegram failed (HTTP " + String(httpCode) + "): " + message);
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
      StaticJsonDocument<4096> doc;
      deserializeJson(doc, payload);
      JsonArray result = doc["result"];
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

    StaticJsonDocument<4096> doc;
    deserializeJson(doc, payload);

    JsonArray result = doc["result"];

    for (JsonObject update : result) {

      long updateId = update["update_id"];

      if (updateId > lastUpdateId) {
        lastUpdateId = updateId;

        String text = update["message"]["text"].as<String>();

        text.toLowerCase();  // 👈 makes commands case-insensitive

        if (text == "open") {
          moveServo(90);
          servoPosition = 90;
          sendTelegram("🚪 Gate OPENED");
        }
        else if (text == "close") {
          moveServo(45);
          servoPosition = 45;
          sendTelegram("🚪 Gate CLOSED");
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
    moveServo(90);
    servoPosition = 90;
    server.send(200,"text/plain","OPEN");
}

void handleClose(){
    moveServo(45);
    servoPosition = 45;
    server.send(200,"text/plain","CLOSE");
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

    sendTelegram("🚀 Gate system is ONLINE");
}

// ================= LOOP =================
void loop(){
    server.handleClient();

    if (millis() - lastTelegramCheck > telegramInterval) {
        checkTelegramCommand();
        lastTelegramCheck = millis();
    }
}