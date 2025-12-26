#include <Arduino.h>

#define HALL_SENSOR_PIN 4
#define LAP_BUTTON_PIN  5
#define TSA_LED_PIN     2
#define MODE_RELAY_1    12
#define MODE_RELAY_2    13

const float WHEEL_CIRCUMFERENCE = 1.2; 
const uint32_t DEBOUNCE_TIME_US = 15000; 

volatile float currentSpeed = 0.0;
volatile int lapCount = 0;
volatile uint32_t lastPulseTime = 0;
volatile uint32_t pulseInterval = 0;

SemaphoreHandle_t lapSemaphore;
SemaphoreHandle_t speedMutex;

void IRAM_ATTR onSpeedPulse() {
    uint32_t now = micros();
    uint32_t diff = now - lastPulseTime;
    
    if (diff > DEBOUNCE_TIME_US) { 
        pulseInterval = diff;
        lastPulseTime = now;
    }
}

void IRAM_ATTR onLapButton() {
    static uint32_t last_interrupt_time = 0;
    uint32_t interrupt_time = millis();
    if (interrupt_time - last_interrupt_time > 200) { 
        xSemaphoreGiveFromISR(lapSemaphore, NULL);
    }
    last_interrupt_time = interrupt_time;
}

void TaskCritical(void *pvParameters) {
    pinMode(MODE_RELAY_1, OUTPUT);
    pinMode(MODE_RELAY_2, OUTPUT);

    while(1) {
        if (micros() - lastPulseTime > 1000000) { 
            xSemaphoreTake(speedMutex, portMAX_DELAY);
            currentSpeed = 0;
            xSemaphoreGive(speedMutex);
        } else {
            xSemaphoreTake(speedMutex, portMAX_DELAY);
            currentSpeed = (WHEEL_CIRCUMFERENCE / (pulseInterval / 1000000.0)) * 3.6;
            xSemaphoreGive(speedMutex);
        }

        if (currentSpeed < 10.0) {
            digitalWrite(MODE_RELAY_1, LOW);
            digitalWrite(MODE_RELAY_2, LOW);
        } else if (currentSpeed >= 10.0 && currentSpeed < 20.0) {
            digitalWrite(MODE_RELAY_1, HIGH);
            digitalWrite(MODE_RELAY_2, LOW);
        } else {
            digitalWrite(MODE_RELAY_1, LOW);
            digitalWrite(MODE_RELAY_2, HIGH);
        }

        vTaskDelay(pdMS_TO_TICKS(20)); 
    }
}

void TaskSystem(void *pvParameters) {
    pinMode(TSA_LED_PIN, OUTPUT);
    uint32_t blinkTimer = millis();

    while(1) {
        if (millis() - blinkTimer >= 500) {
            digitalWrite(TSA_LED_PIN, !digitalRead(TSA_LED_PIN));
            blinkTimer = millis();
        }

        if (xSemaphoreTake(lapSemaphore, 0) == pdTRUE) {
            lapCount++;
        }

        xSemaphoreTake(speedMutex, portMAX_DELAY);
        float localSpeed = currentSpeed;
        xSemaphoreGive(speedMutex);

        Serial.printf("S: %.1f | L: %d | RAM: %d\n", 
                      localSpeed, lapCount, uxTaskGetStackHighWaterMark(NULL));

        vTaskDelay(pdMS_TO_TICKS(100)); 
    }
}

void setup() {
    Serial.begin(115200);

    lapSemaphore = xSemaphoreCreateBinary();
    speedMutex = xSemaphoreCreateMutex();

    pinMode(HALL_SENSOR_PIN, INPUT_PULLUP);
    pinMode(LAP_BUTTON_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(HALL_SENSOR_PIN), onSpeedPulse, RISING);
    attachInterrupt(digitalPinToInterrupt(LAP_BUTTON_PIN), onLapButton, FALLING);

    xTaskCreatePinnedToCore(TaskCritical, "Crit", 4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(TaskSystem, "Sys", 4096, NULL, 1, NULL, 0);
}

void loop() {}