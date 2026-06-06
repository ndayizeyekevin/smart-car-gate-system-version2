#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

// ================= WIFI =================
const char* ssid = "ssid";
const char* password = "Kigali@231";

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
        <meta charset="UTF-8">
        <meta name="viewport" content="width=device-width, initial-scale=1">
        <title>Automated Car Gate System</title>
        <style>
            :root {
                --bg: #eef2f7;
                --surface: #ffffff;
                --surface-strong: #f7fafc;
                --text: #1f2937;
                --muted: #6b7280;
                --primary: #2563eb;
                --success: #16a34a;
                --danger: #dc2626;
                --shadow: 0 18px 45px rgba(15, 23, 42, 0.08);
            }

            * {
                box-sizing: border-box;
            }

            body {
                margin: 0;
                min-height: 100vh;
                font-family: Inter, system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
                color: var(--text);
                background: radial-gradient(circle at top left, rgba(37, 99, 235, 0.12), transparent 30%),
                            radial-gradient(circle at bottom right, rgba(245, 158, 11, 0.14), transparent 20%),
                            var(--bg);
            }

            .page {
                width: min(1100px, calc(100% - 32px));
                margin: 40px auto;
                padding: 24px;
            }

            .panel {
                background: var(--surface);
                border-radius: 28px;
                padding: 32px;
                box-shadow: var(--shadow);
                border: 1px solid rgba(148, 163, 184, 0.18);
            }

            .header {
                display: flex;
                flex-wrap: wrap;
                align-items: center;
                justify-content: space-between;
                gap: 16px;
                margin-bottom: 24px;
            }

            .title-group {
                max-width: 640px;
                text-align: left;
            }

            h1 {
                margin: 0 0 10px;
                font-size: clamp(2.1rem, 2.6vw, 3rem);
                letter-spacing: -0.04em;
            }

            p {
                margin: 0;
                color: var(--muted);
                line-height: 1.75;
                font-size: 1rem;
            }

            .status-card {
                display: inline-flex;
                align-items: center;
                justify-content: center;
                gap: 12px;
                padding: 16px 22px;
                border-radius: 18px;
                background: var(--surface-strong);
                color: var(--text);
                min-width: 180px;
                text-align: left;
                box-shadow: inset 0 0 0 1px rgba(148, 163, 184, 0.12);
            }

            .status-card span {
                font-weight: 600;
            }

            .status-chip {
                display: inline-flex;
                min-width: 90px;
                padding: 10px 14px;
                border-radius: 999px;
                font-weight: 700;
                color: white;
                letter-spacing: 0.02em;
                text-transform: uppercase;
                font-size: 0.85rem;
            }

            .status-ready { background: #64748b; }
            .status-open { background: var(--success); }
            .status-closed { background: var(--danger); }
            .status-buzzer { background: var(--primary); }

            .controls {
                display: grid;
                gap: 18px;
                grid-template-columns: repeat(2, minmax(0, 1fr));
                margin-bottom: 20px;
            }

            .control-button {
                display: inline-flex;
                align-items: center;
                justify-content: center;
                gap: 10px;
                width: 100%;
                min-height: 64px;
                padding: 0 18px;
                border: none;
                border-radius: 16px;
                font-size: 1rem;
                font-weight: 700;
                cursor: pointer;
                transition: transform 160ms ease, box-shadow 160ms ease, background-color 160ms ease;
                color: white;
                box-shadow: 0 12px 24px rgba(15, 23, 42, 0.08);
            }

            .control-button:hover {
                transform: translateY(-1px);
                box-shadow: 0 18px 28px rgba(15, 23, 42, 0.13);
            }

            .open { background: var(--success); }
            .close { background: var(--danger); }
            .buzzer-on { background: var(--primary); }
            .buzzer-off { background: #6b7280; }

            @media (max-width: 600px) {
                .controls { grid-template-columns: 1fr; }
                .header { flex-direction: column; text-align: left; }
                .status-card { width: 100%; justify-content: space-between; }
            }
        </style>
    </head>

<body>
        <main class="page">
            <section class="panel">
                <div class="header">
                    <div class="title-group">
                        <h1>Automated Car Gate System</h1>
                        <p>Use the buttons below to open or close the gate, and control the buzzer. The panel is responsive on mobile devices and provides a clear status indicator for the current system state.</p>
                    </div>
                    <div class="status-card">
                        <div>
                            Status
                        </div>
                        <span id="state-label" class="status-chip status-ready">Ready</span>
                    </div>
                </div>

                <div class="controls">
                    <button class="control-button open" onclick="sendCommand('open')">OPEN</button>
                    <button class="control-button close" onclick="sendCommand('close')">CLOSE</button>
                    <button class="control-button buzzer-on" onclick="sendCommand('buzzer_on')">BUZZER ON</button>
                    <button class="control-button buzzer-off" onclick="sendCommand('buzzer_off')">BUZZER OFF</button>
                </div>
            </section>
        </main>

        <script>
            function updateStatus(value) {
                const label = document.getElementById('state-label');
                label.textContent = value;
                label.className = 'status-chip';
                const normalized = value.toLowerCase();

                if (normalized.includes('open')) {
                    label.classList.add('status-open');
                } else if (normalized.includes('close')) {
                    label.classList.add('status-closed');
                } else if (normalized.includes('buzzer')) {
                    label.classList.add('status-buzzer');
                } else {
                    label.classList.add('status-ready');
                }
            }

            function sendCommand(cmd) {
                fetch('/' + cmd)
                    .then(res => res.text())
                    .then(data => updateStatus(data))
                    .catch(() => updateStatus('Error'));
            }
        </script>

    </body>
</html>
)rawliteral";

// ================= SERVO =================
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

// ================= ROUTES =================
void handleRoot(){
    server.send(200,"text/html",index_html);
}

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

// 🔊 BUZZER ON (Python + Web)
void handleBuzzerOn(){
    buzzerActive = true;
    digitalWrite(buzzerPin, HIGH);
    server.send(200,"text/plain","BUZZER ON");
}

// 🔇 BUZZER OFF (Python + Web)
void handleBuzzerOff(){
    buzzerActive = false;
    digitalWrite(buzzerPin, LOW);
    server.send(200,"text/plain","BUZZER OFF");
}

void handleStatus(){
    if(servoPosition == 90)
        server.send(200,"text/plain","OPEN");
    else
        server.send(200,"text/plain","CLOSED");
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
    }

    server.on("/",handleRoot);
    server.on("/open",handleOpen);
    server.on("/close",handleClose);
    server.on("/buzzer_on",handleBuzzerOn);
    server.on("/buzzer_off",handleBuzzerOff);
    server.on("/status",handleStatus);

    server.begin();
}

// ================= LOOP =================
void loop(){
    server.handleClient();

    if(buzzerActive){
        digitalWrite(buzzerPin, HIGH);
    }
}