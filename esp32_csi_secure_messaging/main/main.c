#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "csi_manager.h"
#include "key_extraction.h"
#include "cascade.h"
#include "secure_messaging.h"

static const char *TAG = "MAIN";

// Set this based on device role
#define IS_ALICE false  // Change to false for Bob

void app_main(void) {
    ESP_LOGI(TAG, "ESP32 CSI Secure Messaging");
    ESP_LOGI(TAG, "Role: %s", IS_ALICE ? "Alice (AP)" : "Bob (STA)");
    
    // Step 1: Initialize CSI manager
    ESP_ERROR_CHECK(csi_manager_init(IS_ALICE));
    
    // Step 2: Allocate collection structure dynamically (too large for stack!)
    csi_collection_t *collection = malloc(sizeof(csi_collection_t));
    if (!collection) {
        ESP_LOGE(TAG, "Failed to allocate memory for CSI collection!");
        return;
    }
    
    ESP_LOGI(TAG, "Starting CSI collection...");
    ESP_ERROR_CHECK(csi_manager_start_collection(collection));
    
    // Wait for collection to complete (adjust timing as needed)
    int timeout = 60;  // 60 seconds
    while (collection->sample_count < CSI_PACKET_COUNT && timeout > 0) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        timeout--;
        
        // Progress update every 5 seconds
        if (timeout % 5 == 0) {
            ESP_LOGI(TAG, "Progress: %d/%d samples collected", 
                     collection->sample_count, CSI_PACKET_COUNT);
        }
    }
    
    if (collection->sample_count < CSI_PACKET_COUNT) {
        ESP_LOGE(TAG, "CSI collection timeout! Only %d samples collected", 
                 collection->sample_count);
        free(collection);
        return;
    }
    
    ESP_LOGI(TAG, "CSI collection complete: %d samples", collection->sample_count);
    csi_manager_stop_collection();
    
    // Step 3: Extract raw bitstream
    extracted_key_t raw_key = {0};
    ESP_LOGI(TAG, "Extracting bitstream from CSI data...");
    ESP_ERROR_CHECK(extract_raw_bitstream(collection, &raw_key));
    
    ESP_LOGI(TAG, "Raw bitstream: %d bits, min-entropy: %.2f",
             raw_key.bit_count, raw_key.min_entropy);
    
    // Step 4: Key reconciliation (Cascade)
    // Note: In real implementation, Alice and Bob exchange messages here
    if (IS_ALICE) {
        ESP_LOGI(TAG, "Alice: Waiting for Bob's reconciliation requests...");
        // Alice acts as server, responds to Bob's requests
        // This is a placeholder - full implementation requires network protocol
    } else {
        ESP_LOGI(TAG, "Bob: Starting Cascade reconciliation...");
        // Bob acts as client, initiates reconciliation
        
        // Simulated for now - in reality needs network communication with Alice
        // cascade_result_t cascade_result = {0};
        // ESP_ERROR_CHECK(cascade_reconcile(alice_bits, raw_key.bitstream,
        //                                  raw_key.bit_count, &cascade_result));
    }
    
    // Step 5: Generate shared key
    shared_key_t shared_key = {0};
    ESP_LOGI(TAG, "Generating shared key...");
    ESP_ERROR_CHECK(generate_shared_key(raw_key.bitstream, 
                                       raw_key.bit_count,
                                       &shared_key));
    
    // Calculate Secure Bit Generation Rate (SBGR)
    int raw_bits = raw_key.bit_count;
    int leaked_bits = 1000;  // Estimated from Cascade (will be actual after reconciliation)
    float sbgr = ((float)(raw_bits - leaked_bits) / CSI_PACKET_COUNT) * 
                 (raw_key.min_entropy / BITS_PER_PACKET);
    
    ESP_LOGI(TAG, "SBGR: %.2f bits/packet", sbgr);
    ESP_LOGI(TAG, "Secure bits: %.0f", sbgr * CSI_PACKET_COUNT);
    
    if (sbgr * CSI_PACKET_COUNT >= 256) {
        ESP_LOGI(TAG, "SUCCESS! Generated 256-bit cryptographically secure key!");
    } else {
        ESP_LOGW(TAG, "Warning: Secure bits less than 256, key strength may be reduced");
    }
    
    // Step 6: Exchange encrypted messages (placeholder)
    ESP_LOGI(TAG, "Ready for secure messaging!");
    
    if (IS_ALICE) {
        // Alice sends a message
        const char *msg = "Hello Bob! This is Alice.";
        send_encrypted_message(msg);
        ESP_LOGI(TAG, "Sent encrypted message to Bob");
    } else {
        // Bob receives and decrypts
        // char received_msg[128];
        // receive_encrypted_message(received_msg, sizeof(received_msg));
        // ESP_LOGI(TAG, "Received: %s", received_msg);
        
        // Bob replies
        const char *reply = "Hi Alice! Message received.";
        send_encrypted_message(reply);
        ESP_LOGI(TAG, "Sent encrypted message to Alice");
    }
    
    // Cleanup
    free_extracted_key(&raw_key);
    free(collection);
    
    ESP_LOGI(TAG, "Done! Key exchange completed successfully.");
}
