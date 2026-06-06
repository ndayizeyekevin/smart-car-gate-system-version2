"""
License Plate Detection with WhatsApp Cloud API
Sends instant messages to WhatsApp when plate detected
"""

import cv2
from ultralytics import YOLO
import requests
import time
from datetime import datetime
import os
import json

class WhatsAppCloudDetector:
    def __init__(self):
        print("🚀 Loading license plate detection model...")
        
        # Load your model
        model_path = "license-plate-finetune-v1s.pt"
        
        if not os.path.exists(model_path):
            print(f"❌ Model not found: {model_path}")
            raise FileNotFoundError(f"Model not found: {model_path}")
        
        self.model = YOLO(model_path)
        self.model.to('cpu')
        
        # Detection settings
        self.confidence_threshold = 0.5
        self.processing_width = 640
        self.processing_height = 480
        
        # WhatsApp Cloud API Configuration
        # YOU MUST UPDATE THESE VALUES:
        self.PHONE_NUMBER_ID = "1083520474843012"  # From Meta Dashboard
        self.ACCESS_TOKEN = "EAAh8Nmj5YoYBRFvcUoyMZB4bmAyQFZBIaehWH6NRCjvvKgsjYxDD3fVVXgZA1UlOudADFQbvFU9MnSSZB3pIonbRGCf6eaoc3irdOktxlZBuFVHnJLUGXrQUYyYPW2P6ZC7ZBSgz62jdr6RJbbblSQUgF2GoCz9ZCgVAAXcjWHqcMU0ZC61fq2POWeeT2CA93DqGoo6MskPKphyPLhT8tGSoOq9XlvZBZC3hBkHTHtvrZBNeZAQoUrWeTpsg13OZAPgPBbWfscdDBpTMJ12gccP0mk3quayHVr"        # From Meta Dashboard
        self.RECIPIENT_NUMBER = "250732828490"         # Your number (without +)
        
        # API endpoint
        self.WHATSAPP_API_URL = f"https://graph.facebook.com/v18.0/{self.PHONE_NUMBER_ID}/messages"
        
        # Tracking to avoid spam
        self.last_detection_time = 0
        self.detection_cooldown = 30  # Seconds between messages
        self.detection_count = 0
        self.detected_plates = []
        
        # Performance
        self.fps = 0
        self.fps_counter = 0
        self.fps_timer = time.time()
        
        # Camera
        self.cap = None
        
        print(f"✅ Model loaded!")
        print(f"📱 WhatsApp will send to: +{self.RECIPIENT_NUMBER}")
        print("="*50)
        
        # Test API connection
        self.test_api_connection()
    
    def test_api_connection(self):
        """Test WhatsApp Cloud API connection"""
        print("\n📱 Testing WhatsApp API connection...")
        
        if self.PHONE_NUMBER_ID == "YOUR_PHONE_NUMBER_ID":
            print("❌ Please update PHONE_NUMBER_ID in the code!")
            print("   Get it from: Meta Dashboard > WhatsApp > API Setup")
            return False
        
        if self.ACCESS_TOKEN == "YOUR_ACCESS_TOKEN":
            print("❌ Please update ACCESS_TOKEN in the code!")
            print("   Get it from: Meta Dashboard > WhatsApp > API Setup")
            return False
        
        # Test with a simple message
        test_sent = self.send_whatsapp_message(
            "TEST", 
            0.99, 
            is_test=True
        )
        
        if test_sent:
            print("✅ WhatsApp API connection successful!")
            print("   Check your phone for test message")
        else:
            print("⚠️ Couldn't send test message, but will retry on detection")
        
        return test_sent
    
    def send_whatsapp_message(self, plate_id, confidence, is_test=False):
        """Send message via WhatsApp Cloud API"""
        current_time = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        confidence_percent = int(confidence * 100)
        
        # Create message
        if is_test:
            message = f"🔧 *TEST MESSAGE*\n\nYour WhatsApp API is working correctly!\n\nTime: {current_time}"
        else:
            message = f"🚗 *PLATE DETECTED!*\n\nPlate ID: `{plate_id}`\nConfidence: {confidence_percent}%\nTime: {current_time}\n\n📍 Location: Camera 1"
        
        # Prepare headers
        headers = {
            "Authorization": f"Bearer {self.ACCESS_TOKEN}",
            "Content-Type": "application/json"
        }
        
        # Prepare data[citation:1]
        data = {
            "messaging_product": "whatsapp",
            "to": f"{self.RECIPIENT_NUMBER}",
            "type": "text",
            "text": {
                "body": message,
                "preview_url": False
            }
        }
        
        try:
            # Send request
            response = requests.post(
                self.WHATSAPP_API_URL,
                headers=headers,
                json=data,
                timeout=10
            )
            
            # Check response
            if response.status_code == 200:
                result = response.json()
                print(f"\n✅ WhatsApp message sent!")
                print(f"   Message ID: {result.get('messages', [{}])[0].get('id', 'N/A')}")
                return True
            else:
                print(f"\n❌ API Error: {response.status_code}")
                print(f"   Response: {response.text}")
                return False
                
        except requests.exceptions.RequestException as e:
            print(f"\n❌ Network error: {e}")
            return False
    
    def init_camera(self):
        """Initialize webcam"""
        self.cap = cv2.VideoCapture(0, cv2.CAP_DSHOW)
        if not self.cap.isOpened():
            self.cap = cv2.VideoCapture(0)
        if not self.cap.isOpened():
            print("❌ Cannot open camera")
            return False
        
        self.cap.set(cv2.CAP_PROP_FRAME_WIDTH, self.processing_width)
        self.cap.set(cv2.CAP_PROP_FRAME_HEIGHT, self.processing_height)
        print(f"✅ Camera ready: {self.processing_width}x{self.processing_height}")
        return True
    
    def detect_plates(self, frame):
        """Run YOLO detection"""
        results = self.model(frame, conf=self.confidence_threshold, verbose=False)
        
        plates = []
        for result in results:
            if result.boxes is not None:
                for box in result.boxes:
                    x1, y1, x2, y2 = map(int, box.xyxy[0].tolist())
                    confidence = float(box.conf[0])
                    plates.append({
                        'bbox': (x1, y1, x2, y2),
                        'confidence': confidence
                    })
        return plates
    
    def update_fps(self):
        """Calculate FPS"""
        self.fps_counter += 1
        if time.time() - self.fps_timer >= 1.0:
            self.fps = self.fps_counter
            self.fps_counter = 0
            self.fps_timer = time.time()
    
    def draw_results(self, frame, plates):
        """Draw detection results"""
        display = frame.copy()
        
        for plate in plates:
            x1, y1, x2, y2 = plate['bbox']
            confidence = plate['confidence']
            
            # Draw bounding box
            cv2.rectangle(display, (x1, y1), (x2, y2), (0, 255, 0), 2)
            
            # Draw label
            label = f"Plate: {confidence:.1%}"
            cv2.putText(display, label, (x1, y1 - 5), 
                       cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 0), 2)
        
        # Info overlay
        cv2.putText(display, f"FPS: {self.fps}", (10, 30),
                   cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 0), 2)
        cv2.putText(display, f"Detections: {self.detection_count}", (10, 60),
                   cv2.FONT_HERSHEY_SIMPLEX, 0.5, (255, 255, 0), 1)
        cv2.putText(display, f"WhatsApp: +{self.RECIPIENT_NUMBER[-8:]}", (10, 90),
                   cv2.FONT_HERSHEY_SIMPLEX, 0.4, (0, 255, 255), 1)
        
        # Cooldown timer
        if time.time() - self.last_detection_time < self.detection_cooldown:
            remaining = int(self.detection_cooldown - (time.time() - self.last_detection_time))
            cv2.putText(display, f"Cooldown: {remaining}s", (10, 120),
                       cv2.FONT_HERSHEY_SIMPLEX, 0.4, (0, 0, 255), 1)
        
        # Status
        cv2.putText(display, "WhatsApp API: ACTIVE", (display.shape[1] - 200, 30),
                   cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 255, 0), 2)
        
        # Instructions
        cv2.putText(display, "Press 'q' to quit | 't' to test WhatsApp", 
                   (10, display.shape[0] - 10), cv2.FONT_HERSHEY_SIMPLEX, 0.4, (200, 200, 200), 1)
        
        return display
    
    def test_whatsapp(self):
        """Test WhatsApp sending"""
        print("\n📱 Sending test WhatsApp message...")
        self.send_whatsapp_message("TEST", 0.99, is_test=True)
    
    def run(self):
        """Main detection loop"""
        print("\n" + "="*50)
        print("🤖 WHATSAPP CLOUD API DETECTION")
        print("="*50)
        print(f"Sending to: +{self.RECIPIENT_NUMBER}")
        print(f"Cooldown: {self.detection_cooldown} seconds")
        print("="*50 + "\n")
        
        print("⚠️ IMPORTANT:")
        print("1. First message to a number must be initiated by the user")
        print("2. Send 'Hi' to your bot number from your WhatsApp first!")
        print("3. After that, bot can reply anytime within 24-hour window")
        print("4. This is a WhatsApp Business API requirement\n")
        
        if not self.init_camera():
            return
        
        # Check if user wants to test
        response = input("Test WhatsApp now? (y/n): ")
        if response.lower() == 'y':
            self.test_whatsapp()
        
        print("\n🎯 System ready! Detecting plates...")
        print("💡 Remember: Send 'Hi' to your bot number on WhatsApp first!\n")
        
        while True:
            ret, frame = self.cap.read()
            if not ret:
                continue
            
            # Detect plates
            plates = self.detect_plates(frame)
            
            # Send WhatsApp on detection (with cooldown)
            current_time = time.time()
            if plates and (current_time - self.last_detection_time > self.detection_cooldown):
                # Get highest confidence plate
                best_plate = max(plates, key=lambda x: x['confidence'])
                confidence = best_plate['confidence']
                
                self.detection_count += 1
                plate_id = f"PLATE_{self.detection_count:04d}"
                
                print(f"\n🎯 PLATE DETECTED! Confidence: {confidence:.1%}")
                print(f"📱 Sending WhatsApp message...")
                
                # Send via WhatsApp Cloud API
                success = self.send_whatsapp_message(plate_id, confidence)
                
                if success:
                    self.last_detection_time = current_time
                    self.detected_plates.append({
                        'id': plate_id,
                        'confidence': confidence,
                        'time': datetime.now().strftime("%H:%M:%S")
                    })
                    print(f"✅ Alert sent!\n")
                else:
                    print(f"⚠️ Failed to send\n")
            
            # Update display
            self.update_fps()
            display = self.draw_results(frame.copy(), plates)
            cv2.imshow('WhatsApp Cloud Detection', display)
            
            # Handle keys
            key = cv2.waitKey(1) & 0xFF
            if key == ord('q'):
                break
            elif key == ord('t'):
                self.test_whatsapp()
        
        self.cleanup()
    
    def cleanup(self):
        """Cleanup resources"""
        if self.cap:
            self.cap.release()
        cv2.destroyAllWindows()
        
        print("\n" + "="*50)
        print("📊 DETECTION SUMMARY")
        print("="*50)
        print(f"Total detections: {self.detection_count}")
        print(f"WhatsApp alerts sent: {len(self.detected_plates)}")
        if self.detected_plates:
            print("\nRecent alerts:")
            for plate in self.detected_plates[-5:]:
                print(f"  • {plate['id']} - {plate['confidence']:.1%} at {plate['time']}")
        print("="*50)

if __name__ == "__main__":
    detector = WhatsAppCloudDetector()
    detector.run()