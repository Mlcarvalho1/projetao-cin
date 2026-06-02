#include <Arduino.h>

// HW-080 AO → GPIO28 (ADC2)
// HW-080 DO → GPIO20
// HW-080 GND → GND, VCC → 3.3V
constexpr uint8_t SOIL_AO_PIN = 28;
constexpr uint8_t SOIL_DO_PIN = 20;

void setup() {
    Serial.begin(115200);
    delay(3000);
    analogReadResolution(12);
    pinMode(SOIL_DO_PIN, INPUT);

    Serial.println("=== HW-080 calibration ===");
    Serial.println("Step 1: hold probes in open air  -> note raw and DO state");
    Serial.println("Step 2: submerge probes in water -> note raw and DO state");
    Serial.println("Reading every 500 ms...");
    Serial.println("----------------------------------");
}

void loop() {
    int  raw = analogRead(SOIL_AO_PIN);
    bool doHigh = (digitalRead(SOIL_DO_PIN) == HIGH);
    Serial.printf("raw = %4d  DO = %s\n", raw, doHigh ? "HIGH" : "LOW");
    delay(500);
}
