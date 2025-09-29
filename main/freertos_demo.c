#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "dht.h"

#define LED_GPIO 2       // LED xanh báo trạng thái hệ thống
#define LEDRED_GPIO 3    // LED đỏ cảnh báo nguy hiểm
#define DHT_GPIO 10      // DATA pin của DHT22

// Queue handle
QueueHandle_t tempQueue;
QueueHandle_t statusQueue;

// Temperature status enum
typedef enum {
    TEMP_COLD,
    TEMP_NORMAL,
    TEMP_DANGER
} temp_status_t;

volatile temp_status_t current_status = TEMP_NORMAL; // lưu trạng thái toàn cục
volatile float last_temp = 0.0;
volatile float last_hum = 0.0;

// ==================== TASK 1: System Status LED ====================
void task_system_led(void *pvParameters) {
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);

    while (1) {
        if (current_status == TEMP_DANGER) {
            // Nguy hiểm -> LED xanh tắt hẳn
            gpio_set_level(LED_GPIO, 0);
            vTaskDelay(pdMS_TO_TICKS(500));
        } else {
            // Bình thường hoặc lạnh -> LED xanh nhấp nháy 1s
            gpio_set_level(LED_GPIO, 1);
            vTaskDelay(pdMS_TO_TICKS(1000));
            gpio_set_level(LED_GPIO, 0);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}

// ==================== TASK 2: Sensor (DHT22) ====================
void task_sensor(void *pvParameters) {
    int16_t temperature = 0, humidity = 0;

    while (1) {
        if (dht_read_data(DHT_TYPE_AM2301, DHT_GPIO, &humidity, &temperature) == ESP_OK) {
            last_temp = temperature / 10.0;
            last_hum = humidity / 10.0;

            int temp_int = (int)last_temp;
            xQueueSend(tempQueue, &temp_int, portMAX_DELAY);
        } else {
            printf("⚠️  DHT22 read error!\n");
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // đọc mỗi 2s
    }
}

// ==================== TASK 3: Processor (classify temp) ====================
void task_processor(void *pvParameters) {
    int temp;
    temp_status_t status;

    while (1) {
        if (xQueueReceive(tempQueue, &temp, portMAX_DELAY)) {
            if (temp < 20) {
                status = TEMP_COLD;
            } else if (temp > 40) {
                status = TEMP_DANGER;
            } else {
                status = TEMP_NORMAL;
            }

            current_status = status; // cập nhật trạng thái toàn cục
            xQueueSend(statusQueue, &status, portMAX_DELAY);
        }
    }
}

// ==================== TASK 4: Warning system ====================
void task_warning(void *pvParameters) {
    temp_status_t status;
    while (1) {
        if (xQueueReceive(statusQueue, &status, portMAX_DELAY)) {
            switch (status) {
                case TEMP_COLD:
                    printf("[Temp: %.1f °C | Hum: %.1f %%] ❄️  WARNING: Lạnh quá!\n", last_temp, last_hum);
                    break;
                case TEMP_NORMAL:
                    printf("[Temp: %.1f °C | Hum: %.1f %%] ✅ Bình thường.\n", last_temp, last_hum);
                    break;
                case TEMP_DANGER:
                    printf("[Temp: %.1f °C | Hum: %.1f %%] 🔥 DANGER: Nhiệt độ cao!\n", last_temp, last_hum);
                    break;
            }
        }
    }
}

// ==================== TASK mới: LED đỏ cảnh báo ====================
void task_led_red(void *pvParameters) {
    gpio_reset_pin(LEDRED_GPIO);
    gpio_set_direction(LEDRED_GPIO, GPIO_MODE_OUTPUT);

    while (1) {
        if (current_status == TEMP_DANGER) {
            // Nguy hiểm -> nháy nhanh
            gpio_set_level(LEDRED_GPIO, 1);
            vTaskDelay(pdMS_TO_TICKS(200));
            gpio_set_level(LEDRED_GPIO, 0);
            vTaskDelay(pdMS_TO_TICKS(200));
        } else {
            // Không nguy hiểm -> tắt
            gpio_set_level(LEDRED_GPIO, 0);
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

// ==================== TASK 5: System monitor ====================
void task_monitor(void *pvParameters) {
    while (1) {
        printf("[Monitor] System running...\n");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

// ==================== TASK 6: Uptime counter (non-blocking) ====================
void task_uptime(void *pvParameters) {
    int seconds = 0;
    while (1) {
        seconds++;
        printf("⏱ Uptime: %d seconds\n", seconds);
        vTaskDelay(pdMS_TO_TICKS(1000)); // non-blocking
    }
}

// ==================== MAIN ====================
void app_main(void) {
    // Create queues
    tempQueue = xQueueCreate(5, sizeof(int));
    statusQueue = xQueueCreate(5, sizeof(temp_status_t));

    if (tempQueue == NULL || statusQueue == NULL) {
        printf("❌ Error creating queues!\n");
        return;
    }

    // Create tasks with different priorities
    xTaskCreate(task_system_led, "SystemLED", 2048, NULL, 1, NULL);
    xTaskCreate(task_sensor, "Sensor", 2048, NULL, 2, NULL);
    xTaskCreate(task_processor, "Processor", 2048, NULL, 3, NULL);
    xTaskCreate(task_warning, "Warning", 2048, NULL, 3, NULL);
    xTaskCreate(task_led_red, "LEDRed", 2048, NULL, 3, NULL);
    xTaskCreate(task_monitor, "Monitor", 2048, NULL, 2, NULL);
    xTaskCreate(task_uptime, "Uptime", 2048, NULL, 1, NULL);

    printf("🚀 Temperature Alert System with DHT22 started!\n");
}
