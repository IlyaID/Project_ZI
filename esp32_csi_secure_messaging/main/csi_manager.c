#include "csi_manager.h"
#include "esp_log.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <string.h>
#include <math.h>
//#include "esp_csi.h"  // Add to includes


static const char *TAG = "CSI_MANAGER";
static csi_collection_t *g_collection = NULL;
static bool g_is_alice = false;
static bool g_collection_active = false;
static TaskHandle_t g_packet_task = NULL;

// Selected subcarriers with optimal spacing: [-25, -7, 11, 27] relative indices
static const int SUBCARRIER_INDICES[SELECTED_SUBCARRIERS] = {5, 17, 35, 51};

// Packet exchange configuration
#define PACKET_PORT 3333
#define PACKET_SIZE 100
#define PACKET_INTERVAL_MS 100  // Send packet every 100ms

void get_selected_subcarriers(int *indices, int count) {
    for (int i = 0; i < count && i < SELECTED_SUBCARRIERS; i++) {
        indices[i] = SUBCARRIER_INDICES[i];
    }
}

static void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *data) {
    if (!g_collection || !g_collection_active || 
        g_collection->sample_count >= CSI_PACKET_COUNT) {
        return;
    }

    csi_sample_t *sample = &g_collection->samples[g_collection->sample_count];
    
    // Extract CSI amplitude and phase for each subcarrier
    int8_t *csi_data = data->buf;
    int len = data->len;
    
    for (int i = 0; i < MAX_SUBCARRIERS && (i * 2 + 1) < len; i++) {
        // CSI format: [I0, Q0, I1, Q1, ...] - In-phase and Quadrature components
        int8_t I = csi_data[i * 2];
        int8_t Q = csi_data[i * 2 + 1];
        
        // Calculate amplitude: sqrt(I^2 + Q^2)
        sample->subcarrier_data[i][0] = (int8_t)sqrtf((float)(I * I + Q * Q));
        
        // Calculate phase: atan2(Q, I)
        sample->subcarrier_data[i][1] = (int8_t)(atan2f((float)Q, (float)I) * 127.0f / M_PI);
    }
    
    sample->rssi = data->rx_ctrl.rssi;
    sample->timestamp = xTaskGetTickCount() * portTICK_PERIOD_MS * 1000; // microseconds
    
    g_collection->sample_count++;
    
    if (g_collection->sample_count % 50 == 0) {
        ESP_LOGI(TAG, "Collected %d/%d CSI samples", 
                 g_collection->sample_count, CSI_PACKET_COUNT);
    }
}

static void wifi_csi_set_config(void) {
    // For ESP32-C5, try simplified configuration
    wifi_csi_config_t csi_config = {0};
    csi_config.enable = 1;
    
    esp_err_t ret = esp_wifi_set_csi_config(&csi_config);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to set CSI config with error: %s, trying alternative", 
                 esp_err_to_name(ret));
        
        // Try without specific acquire flags
        memset(&csi_config, 0, sizeof(wifi_csi_config_t));
        csi_config.enable = 1;
        ret = esp_wifi_set_csi_config(&csi_config);
    }
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "CSI config failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "CSI may not be fully supported on this hardware");
        // Don't abort - continue without CSI for now
    } else {
        ESP_LOGI(TAG, "CSI configuration set successfully");
    }
    
    ret = esp_wifi_set_csi_rx_cb(wifi_csi_rx_cb, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register CSI callback: %s", esp_err_to_name(ret));
    }
    
    ret = esp_wifi_set_csi(true);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable CSI: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "CSI enabled, callback registered");
    }
}


// Alice's task: Listen for packets from Bob and send responses
static void alice_packet_task(void *pvParameters) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Failed to create socket");
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PACKET_PORT);

    if (bind(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        ESP_LOGE(TAG, "Failed to bind socket");
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Alice listening on port %d", PACKET_PORT);

    uint8_t rx_buffer[PACKET_SIZE];
    uint8_t tx_buffer[PACKET_SIZE];
    memset(tx_buffer, 0xAA, PACKET_SIZE); // Alice's signature

    struct sockaddr_in source_addr;
    socklen_t socklen = sizeof(source_addr);

    while (g_collection_active) {
        // Receive packet from Bob
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer), MSG_DONTWAIT,
                          (struct sockaddr *)&source_addr, &socklen);
        
        if (len > 0) {
            // Immediately send response to Bob
            sendto(sock, tx_buffer, PACKET_SIZE, 0,
                  (struct sockaddr *)&source_addr, sizeof(source_addr));
        }
        
        vTaskDelay(pdMS_TO_TICKS(10)); // Small delay to prevent busy-waiting
    }

    close(sock);
    ESP_LOGI(TAG, "Alice packet task stopped");
    vTaskDelete(NULL);
}

// Bob's task: Send packets to Alice and receive responses
static void bob_packet_task(void *pvParameters) {
    // Wait a bit for Alice to be ready
    vTaskDelay(pdMS_TO_TICKS(2000));

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Failed to create socket");
        vTaskDelete(NULL);
        return;
    }

    // Get Alice's IP address (gateway IP in STA mode)
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip_info;
    esp_netif_get_ip_info(netif, &ip_info);

    struct sockaddr_in dest_addr;
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_addr.s_addr = ip_info.gw.addr; // Alice's IP (gateway)
    dest_addr.sin_port = htons(PACKET_PORT);

    ESP_LOGI(TAG, "Bob sending to " IPSTR ":%d", IP2STR(&ip_info.gw), PACKET_PORT);

    uint8_t tx_buffer[PACKET_SIZE];
    uint8_t rx_buffer[PACKET_SIZE];
    memset(tx_buffer, 0xBB, PACKET_SIZE); // Bob's signature

    int packets_sent = 0;
    TickType_t last_shake_msg = 0;

    while (g_collection_active && packets_sent < CSI_PACKET_COUNT * 2) {
        // Send packet to Alice
        sendto(sock, tx_buffer, PACKET_SIZE, 0,
              (struct sockaddr *)&dest_addr, sizeof(dest_addr));
        packets_sent++;

        // Try to receive response
        struct sockaddr_in source_addr;
        socklen_t socklen = sizeof(source_addr);
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer), MSG_DONTWAIT,
                          (struct sockaddr *)&source_addr, &socklen);
        
        // Remind user to shake device every 5 seconds
        if (xTaskGetTickCount() - last_shake_msg > pdMS_TO_TICKS(5000)) {
            ESP_LOGI(TAG, "Keep shaking! Packets sent: %d, CSI samples: %d/%d",
                    packets_sent, g_collection->sample_count, CSI_PACKET_COUNT);
            last_shake_msg = xTaskGetTickCount();
        }

        vTaskDelay(pdMS_TO_TICKS(PACKET_INTERVAL_MS));
    }

    close(sock);
    ESP_LOGI(TAG, "Bob packet task stopped, sent %d packets", packets_sent);
    vTaskDelete(NULL);
}

esp_err_t csi_manager_init(bool is_alice) {
    g_is_alice = is_alice;
    
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // Initialize TCP/IP stack
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Initialize Wi-Fi
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    
    if (is_alice) {
        // Configure as AP (Alice)
        esp_netif_create_default_wifi_ap();
        
        wifi_config_t ap_config = {
            .ap = {
                .ssid = "ESP32_CSI_Alice",
                .ssid_len = strlen("ESP32_CSI_Alice"),
                .channel = 6,
                .password = "test1234",
                .max_connection = 1,
                .authmode = WIFI_AUTH_WPA2_PSK,
            },
        };
        
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    } else {
        // Configure as STA (Bob)
        esp_netif_create_default_wifi_sta();
        
        wifi_config_t sta_config = {
            .sta = {
                .ssid = "ESP32_CSI_Alice",
                .password = "test1234",
            },
        };
        
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));
    }
    
    ESP_ERROR_CHECK(esp_wifi_start());
    
    // Wait for connection (Bob only)
    if (!is_alice) {
        ESP_LOGI(TAG, "Waiting for connection to Alice...");
        vTaskDelay(pdMS_TO_TICKS(5000)); // Wait for connection
    }
    
    // Configure CSI
    wifi_csi_set_config();
    
    ESP_LOGI(TAG, "CSI Manager initialized as %s", is_alice ? "Alice (AP)" : "Bob (STA)");
    
    return ESP_OK;
}

esp_err_t csi_manager_start_collection(csi_collection_t *collection) {
    if (!collection) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (g_collection_active) {
        ESP_LOGW(TAG, "Collection already active");
        return ESP_ERR_INVALID_STATE;
    }
    
    memset(collection, 0, sizeof(csi_collection_t));
    collection->is_alice = g_is_alice;
    g_collection = collection;
    g_collection_active = true;
    
    if (g_is_alice) {
        ESP_LOGI(TAG, "Alice: Starting CSI collection, waiting for Bob's packets...");
        
        // Start Alice's packet task (receive and respond)
        xTaskCreate(alice_packet_task, "alice_packet_task", 4096, NULL, 5, &g_packet_task);
    } else {
        ESP_LOGI(TAG, "Bob: Starting CSI collection");
        ESP_LOGI(TAG, "*** PLEASE SHAKE THE DEVICE NOW! ***");
        
        // Start Bob's packet task (send and receive)
        xTaskCreate(bob_packet_task, "bob_packet_task", 4096, NULL, 5, &g_packet_task);
    }
    
    return ESP_OK;
}

esp_err_t csi_manager_stop_collection(void) {
    if (!g_collection_active) {
        return ESP_OK;
    }
    
    g_collection_active = false;
    
    // Wait for task to finish
    if (g_packet_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(500)); // Give task time to clean up
        g_packet_task = NULL;
    }
    
    g_collection = NULL;
    
    ESP_LOGI(TAG, "CSI collection stopped");
    return ESP_OK;
}
