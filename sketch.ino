#include <WiFi.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"
#include <ESP32Servo.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- WiFi & Adafruit IO Credentials ---
#define WLAN_SSID       "Wokwi-GUEST"
#define WLAN_PASS       ""
#define AIO_SERVER      "io.adafruit.com"
#define AIO_SERVERPORT  1883
#define IO_USERNAME  "basopiyadip05"
#define IO_KEY       "aio_TQEY09VFKM1bpcDGkP2mCAO9UVyn"

// --- CORRECTED PIN DEFINITIONS ---
#define SERVO_PIN       18
#define POT_PIN         34
#define GREEN_LED       25
#define YELLOW_LED      26
#define RED_LED         27
#define BUZZER_PIN      14

// --- OLED Setup ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// --- Global Variables ---
Servo bedServo;
int currentAngle = 0;
int targetAngle = 0;
bool isAutoMode = false;
unsigned long lastUpdate = 0;

// --- MQTT Setup ---
WiFiClient client;
Adafruit_MQTT_Client mqtt(&client, AIO_SERVER, AIO_SERVERPORT, IO_USERNAME, IO_KEY);

Adafruit_MQTT_Subscribe subBedAngle = Adafruit_MQTT_Subscribe(&mqtt, IO_USERNAME "/feeds/bed-angle");
Adafruit_MQTT_Subscribe subAutoMode = Adafruit_MQTT_Subscribe(&mqtt, IO_USERNAME "/feeds/auto-mode");
Adafruit_MQTT_Publish pubBedMode = Adafruit_MQTT_Publish(&mqtt, IO_USERNAME "/feeds/bed-mode");
Adafruit_MQTT_Publish pubCondition = Adafruit_MQTT_Publish(&mqtt, IO_USERNAME "/feeds/patient-condition");

void setup() {
  Serial.begin(115200);

  // 1. Setup Pins
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  
  // 2. Setup Servo
  bedServo.attach(SERVO_PIN);
  bedServo.write(currentAngle);
  updateIndicators(currentAngle);

  // 3. Setup OLED
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C); // Default SDA=21, SCL=22
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(0,20);
  display.println("Connecting WiFi...");
  display.display();

  // 4. Connect WiFi
  WiFi.begin(WLAN_SSID, WLAN_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  
  // 5. Setup MQTT
  mqtt.subscribe(&subBedAngle);
  mqtt.subscribe(&subAutoMode);
  
  display.clearDisplay();
  display.setCursor(0,20);
  display.println("System Ready!");
  display.display();
}

void loop() {
  // Keep MQTT Connected
  if (!mqtt.connected()) {
    mqtt.connect();
  }

  // --- Read MQTT Data ---
  Adafruit_MQTT_Subscribe *subscription;
  while ((subscription = mqtt.readSubscription(50))) {
    
    // --- UPDATED AUTO MODE CHECK ---
    if (subscription == &subAutoMode) {
      String modeStr = (char *)subAutoMode.lastread;
      modeStr.trim();          // Remove any hidden spaces or newlines
      modeStr.toUpperCase();   // Convert to uppercase (handles "on", "On", "ON")
      
      // Safely check if the dashboard sent a "1" or the word "ON"
      if (modeStr == "1" || modeStr == "ON") {
        isAutoMode = true;
      } else {
        isAutoMode = false;
      }
      
      Serial.print("Auto Mode changed to: ");
      Serial.println(isAutoMode ? "ON" : "OFF");
      updateOLED(); // Update screen immediately when toggled
    }
    
    if (subscription == &subBedAngle && !isAutoMode) {
      targetAngle = atoi((char *)subBedAngle.lastread);
      Serial.print("Manual Angle target: ");
      Serial.println(targetAngle);
    }
  }

  // --- Auto-Mode Logic (Potentiometer) ---
  if (isAutoMode) {
    int potValue = analogRead(POT_PIN);
    
    if (potValue < 1365) {
      targetAngle = 10;
    } else if (potValue < 2730) {
      targetAngle = 45;
    } else {
      targetAngle = 90;
    }
  }

  // --- Move Servo Smoothly ---
  if (currentAngle != targetAngle) {
    targetAngle = constrain(targetAngle, 0, 90);
    
    if (currentAngle < targetAngle) {
      for (int pos = currentAngle; pos <= targetAngle; pos++) {
        bedServo.write(pos);
        delay(15); 
      }
    } else {
      for (int pos = currentAngle; pos >= targetAngle; pos--) {
        bedServo.write(pos);
        delay(15); 
      }
    }
    currentAngle = targetAngle;
    
    // Update Hardware
    updateIndicators(currentAngle);
    updateOLED();
    
    // Send data to Dashboard (Avoid spamming by limiting updates)
    if (millis() - lastUpdate > 2000) {
      if (currentAngle <= 30) {
        pubBedMode.publish("Sleeping");
        pubCondition.publish("Stable");
      } else if (currentAngle <= 75) {
        pubBedMode.publish("Breathing");
        pubCondition.publish("Dyspnea");
      } else {
        pubBedMode.publish("Emergency");
        pubCondition.publish("Critical");
      }
      lastUpdate = millis();
    }
  }
}

// --- Functions ---

void updateIndicators(int angle) {
  // Reset all
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);
  digitalWrite(RED_LED, LOW);
  noTone(BUZZER_PIN); 

  if (angle <= 30) {
    digitalWrite(GREEN_LED, HIGH); 
  } 
  else if (angle <= 75) {
    digitalWrite(YELLOW_LED, HIGH); 
  } 
  else {
    digitalWrite(RED_LED, HIGH);    
    tone(BUZZER_PIN, 1000); // 1kHz tone for buzzer
  }
}

void updateOLED() {
  display.clearDisplay();
  
  display.setCursor(0, 0);
  display.println("Smart Bed System");
  display.drawLine(0, 10, 128, 10, WHITE);
  
  display.setCursor(0, 20);
  display.print("Angle: ");
  display.print(currentAngle);
  display.println(" deg");
  
  display.setCursor(0, 35);
  display.print("Mode: ");
  display.println(isAutoMode ? "AUTO" : "MANUAL");

  display.setCursor(0, 50);
  display.print("Status: ");
  if (currentAngle <= 30) display.println("Sleeping");
  else if (currentAngle <= 75) display.println("Breathing");
  else display.println("Emergency");

  display.display();
}