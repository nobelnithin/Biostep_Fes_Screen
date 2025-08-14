#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_system.h>
#include <esp_log.h>
#include <driver/gpio.h>
#include "driver/ledc.h"
#include <icm42670.h>
#include <math.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "cJSON.h"
#include "esp_timer.h"



QueueHandle_t xQueue1;
QueueHandle_t xQueue2;


static const char *TAGS = "icm42670";

#define MIN(a, b) ((a) < (b) ? (a) : (b)) 
static const char *TAG = "ESP32_AP";

float pitch;
float angle_roll ;
bool fire_started = false;

static TimerHandle_t no_device_timer;  // Timer handle
static TimerHandle_t disconnect_timer;

#define NO_DEVICE_TIMEOUT 60000  // 2 minutes in milliseconds


#define IN1 GPIO_NUM_38
#define IN2 GPIO_NUM_40
#define EN1 GPIO_NUM_39
#define EN2 GPIO_NUM_41
// #define nRESET GPIO_NUM_46
#define nSLEEP GPIO_NUM_45
#define GPIO_OUTPUT_PIN_SEL  ( (1ULL<<IN1) | (1ULL<<IN2) | (1ULL<<EN1) | (1ULL<<EN2) |  (1ULL<<nSLEEP)  )

#define LEDC_TIMER              LEDC_TIMER_0
#define LEDC_MODE               LEDC_LOW_SPEED_MODE
#define LEDC_OUTPUT_IO          (8) // Define the output GPIO
#define LEDC_CHANNEL            LEDC_CHANNEL_0
#define LEDC_DUTY_RES           LEDC_TIMER_13_BIT // Set duty resolution to 13 bits
#define LEDC_DUTY               (0) // 8192 for 100%. To be decided.
#define LEDC_FREQUENCY          (5000) // Frequency in Hertz. Set frequency at 5 kHz


#define PORT 0
#if defined(CONFIG_EXAMPLE_I2C_ADDRESS_GND)
#define I2C_ADDR ICM42670_I2C_ADDR_GND
#endif
#if defined(CONFIG_EXAMPLE_I2C_ADDRESS_VCC)
#define I2C_ADDR ICM42670_I2C_ADDR_VCC
#endif

#ifndef APP_CPU_NUM
#define APP_CPU_NUM PRO_CPU_NUM
#endif


 int16_t raw_reading1;
  int16_t raw_reading2;
   int16_t raw_reading3;
    int16_t raw_reading4;
     int16_t raw_reading5;
      int16_t raw_reading6;


#define MIN(a, b) ((a) < (b) ? (a) : (b)) 


int pulsewidth = 30;

int setup_cursor = 0;

int stimtime = 1;

int n = 20;

int STIMStrength[] = {0, 819, 1638, 2457, 3276, 4095, 4914, 5733, 6552, 7371, 8190};


int strength_current;


static void example_ledc_init(void)
{
    // Prepare and then apply the LEDC PWM timer configuration
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_MODE,
        .timer_num        = LEDC_TIMER,
        .duty_resolution  = LEDC_DUTY_RES,
        .freq_hz          = LEDC_FREQUENCY,  // Set output frequency at 5 kHz
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    // Prepare and then apply the LEDC PWM channel configuration
    ledc_channel_config_t ledc_channel = {
        .speed_mode     = LEDC_MODE,
        .channel        = LEDC_CHANNEL,
        .timer_sel      = LEDC_TIMER,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = LEDC_OUTPUT_IO,
        .duty           = LEDC_DUTY, // Set duty to 0%
        .hpoint         = 0
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));
}


void disconnect_timer_callback(TimerHandle_t xTimer)
{

    ESP_LOGI(TAG, "Stopping Wi-Fi as no device connected within timeout");
    esp_wifi_stop();
        // wifi_started = false;
    
}


void no_device_timer_callback(TimerHandle_t xTimer)
{
   
    ESP_LOGI(TAG, "Stopping Wi-Fi as no device connected within timeout");
    esp_wifi_stop();
        // wifi_started = false;
}


static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "Station connected");
        xTimerStop(no_device_timer, 0);  // Stop the timer if a device connects
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        ESP_LOGI(TAG, "Station disconnected");
        disconnect_timer = xTimerCreate("DisconnectDeviceTimer", pdMS_TO_TICKS(20000), pdFALSE, NULL, disconnect_timer_callback);
        xTimerStart(disconnect_timer, 0); // Station Disconnected, thus timer start again
    }
}






// Simulated data
char model_number[] = "BIOSTEP-2025";
char serial_number[] = "SN1234567890";
int battery_level = 65; // start at 75%
int trigger_angle = 30; // start at 30 degrees
// int pulsewidth = 50; // start at 50%
int stimulation_duration = 30; // start at 30 seconds




/* Find gpio definitions in sdkconfig */
void Fes_Action_task(void *pvParameters)
{
    gpio_config_t io_conf = {};
    //disable interrupt
    io_conf.intr_type = GPIO_INTR_DISABLE;
    //set as output mode  
    io_conf.mode = GPIO_MODE_OUTPUT;
    //bit mask of the pins that you want to set,e.g.GPIO18/19
    io_conf.pin_bit_mask = GPIO_OUTPUT_PIN_SEL;
    //disable pull-down mode
    io_conf.pull_down_en = 0;
    //disable pull-up mode
    io_conf.pull_up_en = 0;
    //configure GPIO with the given settings
    gpio_config(&io_conf);
    
    printf("FesActionTask setup complete");
    
    while (1) {
        
        if(xQueueReceive(xQueue2, &BTN_NUMBER, portMAX_DELAY))
        {
            printf("FES action task received button number: %d\n", BTN_NUMBER);
            // xQueueReset(xQueue2);  
            vTaskDelay(pdMS_TO_TICKS(1000)); // Simulate work every second
        }
        vTaskDelay(pdMS_TO_TICKS(1000)); // Simulate work every second
    }
}


void Fes_task(void *pvParameters)
{
    int BTN_NUMBER = 0;
     gpio_config_t io_conf = {};
    //disable interrupt
    io_conf.intr_type = GPIO_INTR_DISABLE;
    //set as output mode  
    io_conf.mode = GPIO_MODE_OUTPUT;
    //bit mask of the pins that you want to set,e.g.GPIO18/19
    io_conf.pin_bit_mask = GPIO_OUTPUT_PIN_SEL;
    //disable pull-down mode
    io_conf.pull_down_en = 0;
    //disable pull-up mode
    io_conf.pull_up_en = 0;
    //configure GPIO with the given settings
    gpio_config(&io_conf);
    example_ledc_init();
    gpio_set_level(nSLEEP, 1);
    gpio_set_level(EN1, 1);
    gpio_set_level(EN2, 1);
    printf("STIMTask setup complete");

    
    //ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, strength_current));
    //ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
    // gpio_set_level(IN1, 1);
    // gpio_set_level(IN2, 0);

    while (1) {
        // Simulate FES task


        if(xQueueReceive(xQueue1, &setup_cursor, portMAX_DELAY))
        {
            printf("FES task received button number: %d\n", setup_cursor);
            /////////////////////////////////////////////////////////////////////////////////////
        strength_current =  STIMStrength[setup_cursor];
        n = (500*stimtime)/(pulsewidth+6);
        
        for(int i=0;i<5;i++){
        gpio_set_level(IN1, 1);
        gpio_set_level(IN2, 0);
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL,((STIMStrength[setup_cursor])/4)*i));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        //printf("cycle 1 strength: (strength_current/4)*i\n");
        vTaskDelay(pulsewidth / portTICK_PERIOD_MS);

        gpio_set_level(IN1,0);
        gpio_set_level(IN2, 1);
        //printf("cycle 2 strength: (strength_current/4)*i\n");
        vTaskDelay(pulsewidth / portTICK_PERIOD_MS);
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 0));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        gpio_set_level(IN1, 0);
        gpio_set_level(IN2, 0);
        vTaskDelay(12.5 / portTICK_PERIOD_MS);

        }
        for(int i=0;i<n;i++){
        gpio_set_level(IN1, 1);
        gpio_set_level(IN2, 0);
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL,STIMStrength[setup_cursor]));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        //printf("cycle 1 strength:strength_current\n");
        vTaskDelay(pulsewidth / portTICK_PERIOD_MS);

        gpio_set_level(IN1,0);
        gpio_set_level(IN2, 1);
        //printf("cycle 2 strength: strength_current\n");
        vTaskDelay(pulsewidth / portTICK_PERIOD_MS);
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 0));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        gpio_set_level(IN1, 0);
        gpio_set_level(IN2, 0);
        vTaskDelay(12.5 / portTICK_PERIOD_MS);

        }

            /////////////////////////////////////////////////////////////////////////////////////
            xQueueReset(xQueue1); // Reset the queue after processing
        }


        vTaskDelay(pdMS_TO_TICKS(1000)); // Simulate work every second
    }
}

void icm42670_test(void *pvParameters)
{
    // init device descriptor and device
    icm42670_t dev = { 0 };
    ESP_ERROR_CHECK(
    icm42670_init_desc(&dev, I2C_ADDR, PORT, CONFIG_EXAMPLE_I2C_MASTER_SDA, CONFIG_EXAMPLE_I2C_MASTER_SCL));
    ESP_ERROR_CHECK(icm42670_init(&dev));

    // enable accelerometer and gyro in low-noise (LN) mode
    ESP_ERROR_CHECK(icm42670_set_gyro_pwr_mode(&dev, ICM42670_GYRO_ENABLE_LN_MODE));
    ESP_ERROR_CHECK(icm42670_set_accel_pwr_mode(&dev, ICM42670_ACCEL_ENABLE_LN_MODE));

    /* OPTIONAL */
    // enable low-pass-filters on accelerometer and gyro
    ESP_ERROR_CHECK(icm42670_set_accel_lpf(&dev, ICM42670_ACCEL_LFP_53HZ));
    ESP_ERROR_CHECK(icm42670_set_gyro_lpf(&dev, ICM42670_GYRO_LFP_53HZ));
    // set output data rate (ODR)
    ESP_ERROR_CHECK(icm42670_set_accel_odr(&dev, ICM42670_ACCEL_ODR_200HZ));
    ESP_ERROR_CHECK(icm42670_set_gyro_odr(&dev, ICM42670_GYRO_ODR_200HZ));
    // set full scale range (FSR)
    ESP_ERROR_CHECK(icm42670_set_accel_fsr(&dev, ICM42670_ACCEL_RANGE_16G));
    ESP_ERROR_CHECK(icm42670_set_gyro_fsr(&dev, ICM42670_GYRO_RANGE_2000DPS));

    // read temperature sensor value once
    float temperature;
    ESP_ERROR_CHECK(icm42670_read_temperature(&dev, &temperature));
    ESP_LOGI(TAGS, "Temperature reading: %f", temperature);

    
    uint8_t data_register1;
      
    uint8_t data_register2;
       
    uint8_t data_register3;
        
    uint8_t data_register4;
        
    uint8_t data_register5;
        
    uint8_t data_register6;

    /* select which acceleration or gyro value should be read: */
    data_register1 = ICM42670_REG_ACCEL_DATA_X1;
    data_register2 = ICM42670_REG_ACCEL_DATA_Y1;
    data_register3 = ICM42670_REG_ACCEL_DATA_Z1;
    data_register4 = ICM42670_REG_GYRO_DATA_X1;
    data_register5 = ICM42670_REG_GYRO_DATA_Y1;
    data_register6 = ICM42670_REG_GYRO_DATA_Z1;

    // now poll selected accelerometer or gyro raw value directly from registers
    while (1)
    {
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register1, &raw_reading1));
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register2, &raw_reading2));
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register3, &raw_reading3));
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register4, &raw_reading4));
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register5, &raw_reading5));
        ESP_ERROR_CHECK(icm42670_read_raw_data(&dev, data_register6, &raw_reading6));

        // ESP_LOGI(TAG, "Raw accelerometer / gyro reading: %d", raw_reading);
        // printf("-5000 %d %d %d %d %d %d 5000\n",raw_reading1,raw_reading2,raw_reading3,raw_reading4,raw_reading5,raw_reading6);


        float ax = (float)raw_reading1 / 32768.0f * 16.0f;
        float ay = (float)raw_reading2 / 32768.0f * 16.0f;
        float az = (float)raw_reading3 / 32768.0f * 16.0f;
        // pitch = atan2f(-ay, sqrtf(ax * ax + az * az)) * 180.0f / M_PI;
        pitch = atan2f(-ay, sqrtf(ax * ax + az * az)) * 180.0f / M_PI + 90.0f;
        angle_roll = atan2(az, sqrt(ax * ax + ay * ay)) * 180.0 / M_PI;
        
        // printf("-120 %.2f  %.2f  120\n",pitch,angle_roll);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

esp_err_t strength_post_handler(httpd_req_t *req) {
    char content[256];  // Buffer for incoming JSON
    int total_len = req->content_len;
    int received = 0;
    int ret;

    // Receive the full POST content
    while (received < total_len) {
        ret = httpd_req_recv(req, content + received, sizeof(content) - received - 1);
        if (ret <= 0) {
            ESP_LOGE(TAG, "Failed to receive post data");
            return ESP_FAIL;
        }
        received += ret;
    }
    content[received] = '\0';  // Null terminate

    ESP_LOG_BUFFER_HEXDUMP(TAG, content, received, ESP_LOG_INFO);

    // Parse JSON
    cJSON *root = cJSON_Parse(content);
    if (!root) {
        ESP_LOGE(TAG, "JSON Parse Error");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid JSON");
        return ESP_FAIL;
    }

    // Extract "strength" (integer)
    cJSON *strength = cJSON_GetObjectItem(root, "strength");
    if (strength && cJSON_IsNumber(strength)) {
        int strength_value = strength->valueint;
        ESP_LOGI(TAG, "Received strength: %d", strength_value);
        xQueueSend(xQueue1, &strength_value, NULL);
    } else {
        ESP_LOGW(TAG, "No valid 'strength' found");
    }

    // Extract "enabled" (boolean)
    cJSON *enabled = cJSON_GetObjectItem(root, "enabled");
    if (enabled && cJSON_IsBool(enabled)) {
        bool calib_value = cJSON_IsTrue(enabled);  // true if JSON value is `true`
        ESP_LOGI(TAG, "Received enabled: %s", calib_value ? "true" : "false");
    } else {
        ESP_LOGW(TAG, "No valid 'enabled' boolean found");
    }

    cJSON_Delete(root);

    httpd_resp_send(req, "Data received", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}


esp_err_t FesAction_post_handler(httpd_req_t *req) {
    char content[256];  // Small buffer since we only expect a boolean
    int total_len = req->content_len;
    int received = 0;
    int ret;
    int strength = 0;
    int threshold = 0;
    int stimul_duration = 0;
    bool DoT = false;

    // Receive the full POST content
    while (received < total_len) {
        ret = httpd_req_recv(req, content + received, sizeof(content) - received - 1);
        if (ret <= 0) {
            ESP_LOGE(TAG, "Failed to receive post data");
            return ESP_FAIL;
        }
        received += ret;
    }
    content[received] = '\0';  // Null terminate

    ESP_LOGI(TAG, "Received raw content: %s", content);

    // Parse JSON
    cJSON *root = cJSON_Parse(content);
    if (!root) {
        ESP_LOGE(TAG, "JSON Parse Error");
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    // Extract "enabled" field (true/false or 1/0)
    cJSON *enabled = cJSON_GetObjectItem(root, "FesStatus");
    bool Fes_Status = false;
    if (enabled) {
        if (cJSON_IsBool(enabled)) {
            Fes_Status = cJSON_IsTrue(enabled);  // `true` if JSON value is true
            ESP_LOGI(TAG, "Received Fes Action (bool): %s", Fes_Status ? "true" : "false");

            if( Fes_Status ) {

                cJSON *json_strength = cJSON_GetObjectItem(root, "strength");
                if (json_strength && cJSON_IsNumber(json_strength)) {
                    strength = json_strength->valueint;
                } else {
                    ESP_LOGW(TAG, "Missing or invalid 'strength'");
                }
            
                // Extract "threshold"
                cJSON *json_threshold = cJSON_GetObjectItem(root, "threshold");
                if (json_threshold && cJSON_IsNumber(json_threshold)) {
                    threshold = json_threshold->valueint;
                } else {
                    ESP_LOGW(TAG, "Missing or invalid 'threshold'");
                }

                // Extract "stimul_duration"
                cJSON *json_stimul_duration = cJSON_GetObjectItem(root, "stimul_duration");
                if (json_stimul_duration && cJSON_IsNumber(json_stimul_duration)) {
                    stimul_duration = json_stimul_duration->valueint;
                } else {
                    ESP_LOGW(TAG, "Missing or invalid 'stimul_duration'");
                }
            
                // Extract "DoT" (can be true/false or 1/0) Direction of Trigger
                cJSON *json_DoT = cJSON_GetObjectItem(root, "DoT");
                if (json_DoT) {
                    if (cJSON_IsBool(json_DoT)) {
                        DoT = cJSON_IsTrue(json_DoT);
                    } else if (cJSON_IsNumber(json_DoT)) {
                        DoT = json_DoT->valueint != 0;
                    } else {
                        ESP_LOGW(TAG, "'DoT' is present but not a boolean or number");
                    }
                } else {
                    ESP_LOGW(TAG, "Missing 'DoT'");
                }
            
                // Log all parsed values
                ESP_LOGI(TAG, "Parsed settings:");
                ESP_LOGI(TAG, "  strength:        %d", strength);
                ESP_LOGI(TAG, "  threshold:       %d", threshold);
                ESP_LOGI(TAG, "  stimul_duration: %d", stimul_duration);
                ESP_LOGI(TAG, "  DoT:             %s", DoT ? "true" : "false");

                xQueueSend(xQueue2, &Fes_Status, portMAX_DELAY);
                
            }
            else{
                xQueueReset(xQueue2); 
                // Reset the queue if Fes_Status is false
            }

        } else if (cJSON_IsNumber(enabled)) {
            Fes_Status = enabled->valueint != 0;
            ESP_LOGI(TAG, "Received Fes Action (number): %d", Fes_Status);
        } else {
            ESP_LOGW(TAG, "'Fes Action' is present but not boolean or number");
        }
    } else {
        ESP_LOGW(TAG, "No 'Fes Status' field found");
    }




    cJSON_Delete(root);

    // Respond back to client
    httpd_resp_send(req, "Status received", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}


// esp_err_t settings_post_handler(httpd_req_t *req) {
//     char content[256];
//     int total_len = req->content_len;
//     int received = 0;
//     int ret;

//     // Receive entire POST body
//     while (received < total_len) {
//         ret = httpd_req_recv(req, content + received, sizeof(content) - received - 1);
//         if (ret <= 0) {
//             ESP_LOGE(TAG, "Failed to receive post data");
//             return ESP_FAIL;
//         }
//         received += ret;
//     }
//     content[received] = '\0';  // Null-terminate the string

//     ESP_LOGI(TAG, "Received JSON: %s", content);

//     // Parse JSON
//     cJSON *root = cJSON_Parse(content);
//     if (!root) {
//         ESP_LOGE(TAG, "JSON parsing error");
//         httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
//         return ESP_FAIL;
//     }

//     // Variables to store the parsed values
//     int strength = 0;
//     int threshold = 0;
//     int stimul_duration = 0;
//     bool DoT = false;

//     // Extract "strength"
//     cJSON *json_strength = cJSON_GetObjectItem(root, "strength");
//     if (json_strength && cJSON_IsNumber(json_strength)) {
//         strength = json_strength->valueint;
//     } else {
//         ESP_LOGW(TAG, "Missing or invalid 'strength'");
//     }

//     // Extract "threshold"
//     cJSON *json_threshold = cJSON_GetObjectItem(root, "threshold");
//     if (json_threshold && cJSON_IsNumber(json_threshold)) {
//         threshold = json_threshold->valueint;
//     } else {
//         ESP_LOGW(TAG, "Missing or invalid 'threshold'");
//     }

//     // Extract "stimul_duration"
//     cJSON *json_stimul_duration = cJSON_GetObjectItem(root, "stimul_duration");
//     if (json_stimul_duration && cJSON_IsNumber(json_stimul_duration)) {
//         stimul_duration = json_stimul_duration->valueint;
//     } else {
//         ESP_LOGW(TAG, "Missing or invalid 'stimul_duration'");
//     }

//     // Extract "DoT" (can be true/false or 1/0) Direction of Trigger
//     cJSON *json_DoT = cJSON_GetObjectItem(root, "DoT");
//     if (json_DoT) {
//         if (cJSON_IsBool(json_DoT)) {
//             DoT = cJSON_IsTrue(json_DoT);
//         } else if (cJSON_IsNumber(json_DoT)) {
//             DoT = json_DoT->valueint != 0;
//         } else {
//             ESP_LOGW(TAG, "'DoT' is present but not a boolean or number");
//         }
//     } else {
//         ESP_LOGW(TAG, "Missing 'DoT'");
//     }

//     // Log all parsed values
//     ESP_LOGI(TAG, "Parsed settings:");
//     ESP_LOGI(TAG, "  strength:        %d", strength);
//     ESP_LOGI(TAG, "  threshold:       %d", threshold);
//     ESP_LOGI(TAG, "  stimul_duration: %d", stimul_duration);
//     ESP_LOGI(TAG, "  DoT:             %s", DoT ? "true" : "false");

//     cJSON_Delete(root);

//     // Respond to client
//     httpd_resp_send(req, "Settings received", HTTPD_RESP_USE_STRLEN);
//     return ESP_OK;
// }





// esp_err_t imu_get_handler(httpd_req_t *req) {
//     char response[512];
//       snprintf(response, sizeof(response),
//     "{\"accel_x\":%d,\"accel_y\":%d,\"accel_z\":%d,"
//     "\"gyro_x\":%d,\"gyro_y\":%d,\"gyro_z\":%d,"
//     "\"roll\":%.2f,\"pitch\":%.2f,\"fired\":%d}",
//     raw_reading1, raw_reading2, raw_reading3,
//     raw_reading4, raw_reading5, raw_reading6,
//     angle_roll, pitch, fire_started);
//     httpd_resp_set_type(req, "application/json");
//     httpd_resp_send(req, response, strlen(response));
//     return ESP_OK;
// }



esp_err_t imu_get_handler(httpd_req_t *req) {
    char response[16];
      snprintf(response, sizeof(response),
    "{\"roll\":%.2f}",
    angle_roll);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, strlen(response));
    return ESP_OK;
}



esp_err_t info_get_handler(httpd_req_t *req) {
    char response[128];
    snprintf(response, sizeof(response),
             "{\"model\":\"%s\",\"serial\":\"%s\"}",
             model_number, serial_number);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, strlen(response));
    return ESP_OK;
}

esp_err_t battery_get_handler(httpd_req_t *req) {
    battery_level = (battery_level + 1) % 100;  // Simulate battery
    char response[32];
    snprintf(response, sizeof(response), "{\"battery\":%d}", battery_level);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, strlen(response));
    return ESP_OK;
}


httpd_handle_t start_webserver(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) == ESP_OK) {


        httpd_uri_t info_uri = {
            .uri = "/info",
            .method = HTTP_GET,
            .handler = info_get_handler
        };
        httpd_uri_t battery_uri = {
            .uri = "/battery",
            .method = HTTP_GET,
            .handler = battery_get_handler
        };


        httpd_uri_t imu_uri = {
            .uri = "/deviceData",
            .method = HTTP_GET,
            .handler = imu_get_handler
        };

        httpd_uri_t strength_uri = {
        .uri = "/strength",
        .method = HTTP_POST,
        .handler = strength_post_handler,
        .user_ctx  = NULL
        };

        httpd_uri_t FesAction_uri = {
        .uri      = "/FesAction",
        .method   = HTTP_POST,
        .handler  = FesAction_post_handler,
        .user_ctx = NULL
      };


    // httpd_uri_t settings_uri = {
    // .uri      = "/settings",
    // .method   = HTTP_POST,
    // .handler  = settings_post_handler,
    // .user_ctx = NULL
    // };



        httpd_register_uri_handler(server, &imu_uri);
        httpd_register_uri_handler(server, &strength_uri);
        httpd_register_uri_handler(server, &info_uri);
        httpd_register_uri_handler(server, &battery_uri);
        httpd_register_uri_handler(server, &FesAction_uri);
        // httpd_register_uri_handler(server, &settings_uri);
    }
    return server;
}

void wifi_init_softap(void) {
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "Biostep+",
            .ssid_len = strlen("Biostep+"),
            .password = "biostim@123",
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    esp_wifi_start();

    ESP_LOGI(TAG, "Wi-Fi AP started. SSID: Biostep+");

    no_device_timer = xTimerCreate("NoDeviceTimer", pdMS_TO_TICKS(NO_DEVICE_TIMEOUT), pdFALSE, NULL, no_device_timer_callback);
    xTimerStart(no_device_timer, 0);
}

void app_main()
{
    ESP_ERROR_CHECK(i2cdev_init());



    xQueue1 = xQueueCreate( 10, sizeof( uint32_t ) );
    xQueue2 = xQueueCreate( 10, sizeof( uint32_t ) );




    nvs_flash_init();
    wifi_init_softap();
    start_webserver();

    xTaskCreatePinnedToCore(icm42670_test, "icm42670_test", configMINIMAL_STACK_SIZE * 8, NULL, 5, NULL, APP_CPU_NUM);
    xTaskCreatePinnedToCore(Fes_task, "Fes_task", configMINIMAL_STACK_SIZE * 8, NULL, 5, NULL, APP_CPU_NUM);
}
