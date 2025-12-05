#include "secure_messaging.h"
#include "esp_system.h"  
#include "mbedtls/sha256.h"
#include "mbedtls/gcm.h"
#include "esp_log.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "SECURE_MSG";
static shared_key_t g_shared_key = {0};

esp_err_t generate_shared_key(const uint8_t *bitstream,
                              int bit_count,
                              shared_key_t *shared_key) {
    if (!bitstream || !shared_key) {
        return ESP_ERR_INVALID_ARG;
    }
    
    int byte_count = (bit_count + 7) / 8;
    
    // Hash the bitstream with SHA-256 to generate 256-bit key
    mbedtls_sha256(bitstream, byte_count, shared_key->key, 0);
    shared_key->is_valid = true;
    
    // Store globally
    memcpy(&g_shared_key, shared_key, sizeof(shared_key_t));
    
    ESP_LOGI(TAG, "Generated shared key (SHA-256):");
    ESP_LOG_BUFFER_HEX(TAG, shared_key->key, SHARED_KEY_SIZE);
    
    return ESP_OK;
}

esp_err_t encrypt_message(const shared_key_t *key,
                         const uint8_t *plaintext,
                         int plaintext_len,
                         uint8_t *ciphertext,
                         uint8_t *tag) {
    if (!key || !key->is_valid) {
        return ESP_ERR_INVALID_STATE;
    }
    
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    
    // Setup AES-256-GCM
    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, 
                                 key->key, 256);
    if (ret != 0) {
        mbedtls_gcm_free(&gcm);
        return ESP_FAIL;
    }
    
    // IV (nonce) - in production, use random or counter-based
    uint8_t iv[12] = {0};
    
    // Encrypt
    ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT,
                                    plaintext_len, iv, sizeof(iv),
                                    NULL, 0,  // No additional data
                                    plaintext, ciphertext,
                                    16, tag);  // 128-bit tag
    
    mbedtls_gcm_free(&gcm);
    
    if (ret != 0) {
        ESP_LOGE(TAG, "Encryption failed: %d", ret);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Message encrypted successfully");
    return ESP_OK;
}

esp_err_t decrypt_message(const shared_key_t *key,
                         const uint8_t *ciphertext,
                         int ciphertext_len,
                         const uint8_t *tag,
                         uint8_t *plaintext) {
    if (!key || !key->is_valid) {
        return ESP_ERR_INVALID_STATE;
    }
    
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    
    // Setup AES-256-GCM
    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES,
                                 key->key, 256);
    if (ret != 0) {
        mbedtls_gcm_free(&gcm);
        return ESP_FAIL;
    }
    
    // IV (nonce) - must match encryption
    uint8_t iv[12] = {0};
    
    // Decrypt and verify tag
    ret = mbedtls_gcm_auth_decrypt(&gcm, ciphertext_len,
                                   iv, sizeof(iv),
                                   NULL, 0,  // No additional data
                                   tag, 16,
                                   ciphertext, plaintext);
    
    mbedtls_gcm_free(&gcm);
    
    if (ret != 0) {
        ESP_LOGE(TAG, "Decryption failed or tag mismatch: %d", ret);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Message decrypted successfully");
    return ESP_OK;
}

esp_err_t send_encrypted_message(const char *message) {
    if (!g_shared_key.is_valid) {
        ESP_LOGE(TAG, "Shared key not established");
        return ESP_ERR_INVALID_STATE;
    }
    
    int msg_len = strlen(message);
    uint8_t *ciphertext = malloc(msg_len);
    uint8_t tag[16];
    
    esp_err_t ret = encrypt_message(&g_shared_key, 
                                   (uint8_t*)message, msg_len,
                                   ciphertext, tag);
    
    if (ret == ESP_OK) {
        // Send ciphertext and tag over network
        // Implementation depends on your network protocol
        ESP_LOGI(TAG, "Sending encrypted message (%d bytes)", msg_len);
    }
    
    free(ciphertext);
    return ret;
}

esp_err_t receive_encrypted_message(char *message, int max_len) {
    if (!g_shared_key.is_valid) {
        ESP_LOGE(TAG, "Shared key not established");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Receive ciphertext and tag from network
    // Implementation depends on your network protocol
    
    return ESP_OK;
}
