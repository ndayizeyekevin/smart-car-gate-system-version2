"""
License Plate Detection + WhatsApp + Telegram + ESP32 Buzzer (FIXED VERSION)
"""

import cv2
from ultralytics import YOLO
import requests
import time
from datetime import datetime
import os
import threading
from queue import Queue, Empty


class WhatsAppCloudDetector:
    def __init__(self):
        print("🚀 Loading license plate detection model...")

        model_path = "license-plate-finetune-v1s.pt"

        if not os.path.exists(model_path):
            raise FileNotFoundError(f"Model not found: {model_path}")

        self.model = YOLO(model_path)

        try:
            import torch
            self.device = 'cuda' if torch.cuda.is_available() else 'cpu'
        except ImportError:
            self.device = 'cpu'

        self.model.to(self.device)

        # ==============================
        # DETECTION SETTINGS
        # ==============================
        self.confidence_threshold = 0.5
        self.model_imgsz = 320
        self.processing_width = 640
        self.processing_height = 480
        self.inference_interval = 0.25
        self.last_inference_time = 0

        # ==============================
        # ALERT / BACKGROUND WORKER
        # ==============================
        self.alert_queue = Queue()
        self.stop_event = threading.Event()
        self.alert_thread = threading.Thread(target=self.alert_worker, daemon=True)
        self.alert_thread.start()

        # ==============================
        # 📱 WHATSAPP CONFIG
        # ==============================
        self.PHONE_NUMBER_ID = "1194071027118397"
        self.ACCESS_TOKEN = "EAAVycMOuNLYBRZB2yvlPAYfjOKmZBrdX50YFxqTKKfEf1SCLlfJvatheLN3TEIRpb8XgTBGtxzsuws8XJX7mFeUD9qVM8uuckDByLTBFSzfTUyOI8OGI6noTFD8cZCLVxDZCfscjiOr4qMJBff4tqCUqtNuMZCoS1XzlISXbW1WYYNfSWm8waPkZC2L1AhY5GEphLeNvyyRrjZCkE4pIUDGwLJusiJ97OAZB2fyT21Q6qYquO6nf4eDsThsIHoeaW37STCmvZC9ROhUyIbSZCZANRqKfzt6LAZDZD"
        self.RECIPIENT_NUMBER = "250791192642"

        self.WHATSAPP_API_URL = f"https://graph.facebook.com/v18.0/{self.PHONE_NUMBER_ID}/messages"

        # ==============================
        # 🤖 TELEGRAM CONFIG
        # ==============================
        self.TELEGRAM_BOT_TOKEN = os.getenv("TELEGRAM_BOT_TOKEN", "8760362357:AAHO04Mm87tFBC3kYvPHWk5Gww5AsYudsEo")
        self.TELEGRAM_CHAT_ID = os.getenv("TELEGRAM_CHAT_ID", "8751831045")

        self.TELEGRAM_API_URL = f"https://api.telegram.org/bot{self.TELEGRAM_BOT_TOKEN}/sendMessage"

        # ==============================
        # 🔊 ESP32 CONFIG (FIXED) IP Address
        # ==============================
        self.ESP32_IP = "192.168.0.3"

        self.BUZZ_ON_URL = f"http://{self.ESP32_IP}/buzzer_on"
        self.BUZZ_OFF_URL = f"http://{self.ESP32_IP}/buzzer_off"

        # ==============================
        # CONTROL
        # ==============================
        self.last_detection_time = 0
        self.detection_cooldown = 30

        self.cap = None
        self.detection_count = 0

        print("✅ System initialized")

    # ==============================
    # ESP32 FUNCTION (SAFE)
    # ==============================
    def send_to_esp32(self, url):
        try:
            r = requests.get(url, timeout=3)
            if r.status_code == 200:
                print(f"🔊 ESP OK → {url}")
                return True
            else:
                print(f"⚠️ ESP error: {r.status_code}")
                return False
        except Exception as e:
            print(f"❌ ESP failed: {e}")
            return False

    # ==============================
    # WHATSAPP
    # ==============================
    def send_whatsapp_message(self, plate_id, confidence):
        current_time = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        confidence_percent = int(confidence * 100)

        message = (
            f"🚗 *PLATE DETECTED!*\n\n"
            f"Plate ID: `{plate_id}`\n"
            f"Confidence: {confidence_percent}%\n"
            f"Time: {current_time}"
        )

        headers = {
            "Authorization": f"Bearer {self.ACCESS_TOKEN}",
            "Content-Type": "application/json"
        }

        data = {
            "messaging_product": "whatsapp",
            "to": self.RECIPIENT_NUMBER,
            "type": "text",
            "text": {"body": message}
        }

        try:
            requests.post(self.WHATSAPP_API_URL, headers=headers, json=data, timeout=10)
            print("📱 WhatsApp sent")
        except Exception as e:
            print("❌ WhatsApp error:", e)

    # ==============================
    # TELEGRAM
    # ==============================
    def send_telegram_message(self, plate_id, confidence):
        current_time = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        confidence_percent = int(confidence * 100)

        message = (
            f"🚗 PLATE DETECTED!\n\n"
            f"Plate ID: {plate_id}\n"
            f"Confidence: {confidence_percent}%\n"
            f"Time: {current_time}"
        )

        data = {
            "chat_id": self.TELEGRAM_CHAT_ID,
            "text": message
        }

        try:
            resp = requests.post(self.TELEGRAM_API_URL, data=data, timeout=10)
            result = resp.json()
            if result.get("ok"):
                print("🤖 Telegram sent")
            else:
                print("❌ Telegram API error:", result)
        except Exception as e:
            print("❌ Telegram error:", e)

    # ==============================
    # ALERT WORKER
    # ==============================
    def alert_worker(self):
        while not self.stop_event.is_set():
            try:
                task = self.alert_queue.get(timeout=0.5)
            except Empty:
                continue

            if task.get("buzz"):
                self.send_to_esp32(self.BUZZ_ON_URL)
                time.sleep(0.4)
                self.send_to_esp32(self.BUZZ_OFF_URL)

            if task.get("alert"):
                plate_id = task["plate_id"]
                confidence = task["confidence"]
                self.send_whatsapp_message(plate_id, confidence)
                self.send_telegram_message(plate_id, confidence)

            self.alert_queue.task_done()

    # ==============================
    # CAMERA
    # ==============================
    def init_camera(self):
        self.cap = cv2.VideoCapture(0)
        self.cap.set(cv2.CAP_PROP_FRAME_WIDTH, self.processing_width)
        self.cap.set(cv2.CAP_PROP_FRAME_HEIGHT, self.processing_height)

        if not self.cap.isOpened():
            print("❌ Camera error")
            return False

        print("📷 Camera ready")
        return True

    # ==============================
    # DETECTION
    # ==============================
    def detect_plates(self, frame):
        results = self.model(frame, conf=self.confidence_threshold, imgsz=self.model_imgsz, verbose=False)

        plates = []
        for r in results:
            if r.boxes:
                for box in r.boxes:
                    x1, y1, x2, y2 = map(int, box.xyxy[0])
                    conf = float(box.conf[0])

                    plates.append({
                        "bbox": (x1, y1, x2, y2),
                        "confidence": conf
                    })
        return plates

    # ==============================
    # MAIN LOOP
    # ==============================
    def run(self):
        if not self.init_camera():
            return


        while True:
            ret, frame = self.cap.read()
            if not ret:
                continue

            now = time.time()
            plates = []
            if now - self.last_inference_time >= self.inference_interval:
                plates = self.detect_plates(frame)
                self.last_inference_time = now

            # ==============================
            # 🔊 BUZZER (NON-BLOCKING)
            # ==============================
            if plates:
                self.alert_queue.put({"buzz": True})

            # ==============================
            # ALERT SYSTEM
            # ==============================
            if plates and (now - self.last_detection_time > self.detection_cooldown):
                best = max(plates, key=lambda x: x["confidence"])
                conf = best["confidence"]

                self.detection_count += 1
                plate_id = f"PLATE_{self.detection_count:04d}"

                print("\n🚨 PLATE DETECTED")
                self.alert_queue.put({"alert": True, "plate_id": plate_id, "confidence": conf})
                self.last_detection_time = now

            # ==============================
            # DISPLAY
            # ==============================
            for p in plates:
                x1, y1, x2, y2 = p["bbox"]
                cv2.rectangle(frame, (x1, y1), (x2, y2), (0, 255, 0), 2)

            cv2.imshow("Detection", frame)

            if cv2.waitKey(1) & 0xFF == ord('q'):
                break

        self.cleanup()

    def cleanup(self):
        self.stop_event.set()
        self.alert_thread.join(timeout=1)


# ==============================
# START
# ==============================
if __name__ == "__main__":
    app = WhatsAppCloudDetector()
    app.run()