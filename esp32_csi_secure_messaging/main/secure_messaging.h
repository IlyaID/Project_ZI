#ifndef SECURE_MESSAGING_H
#define SECURE_MESSAGING_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_system.h"  // Change this line - use esp_system.h instead

#define SHARED_KEY_SIZE 32  // 256 bits

typedef struct {
    uint8_t key[SHARED_KEY_SIZE];
    bool is_valid;
} shared_key_t;

// Generate shared key from reconciled bitstream
esp_err_t generate_shared_key(const uint8_t *bitstream,
                              int bit_count,
                              shared_key_t *shared_key);

// Encrypt message using AES-256-GCM
esp_err_t encrypt_message(const shared_key_t *key,
                         const uint8_t *plaintext,
                         int plaintext_len,
                         uint8_t *ciphertext,
                         uint8_t *tag);

// Decrypt message using AES-256-GCM
esp_err_t decrypt_message(const shared_key_t *key,
                         const uint8_t *ciphertext,
                         int ciphertext_len,
                         const uint8_t *tag,
                         uint8_t *plaintext);

// Send encrypted message over WiFi
esp_err_t send_encrypted_message(const char *message);

// Receive and decrypt message
esp_err_t receive_encrypted_message(char *message, int max_len);

#endif
