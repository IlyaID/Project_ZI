#include "cascade.h"
#include "esp_log.h"
#include "mbedtls/sha256.h"
#include <string.h>
#include <stdlib.h>
#include <math.h> 

static const char *TAG = "CASCADE";

uint8_t calculate_parity(const uint8_t *bits, int start, int length) {
    uint8_t parity = 0;
    for (int i = start; i < start + length; i++) {
        if (bits[i / 8] & (1 << (i % 8))) {
            parity ^= 1;
        }
    }
    return parity;
}

static void flip_bit(uint8_t *bits, int idx) {
    bits[idx / 8] ^= (1 << (idx % 8));
}

static bool compare_hash(const uint8_t *bits1, const uint8_t *bits2, int bit_count) {
    uint8_t hash1[32], hash2[32];
    int byte_count = (bit_count + 7) / 8;
    
    mbedtls_sha256(bits1, byte_count, hash1, 0);
    mbedtls_sha256(bits2, byte_count, hash2, 0);
    
    return memcmp(hash1, hash2, 32) == 0;
}

static int binary_search_error(const uint8_t *alice_bits,
                               uint8_t *bob_bits,
                               int start,
                               int length) {
    if (length <= 1) {
        return start;
    }
    
    int mid = start + length / 2;
    
    uint8_t alice_parity = calculate_parity(alice_bits, start, length / 2);
    uint8_t bob_parity = calculate_parity(bob_bits, start, length / 2);
    
    if (alice_parity != bob_parity) {
        return binary_search_error(alice_bits, bob_bits, start, length / 2);
    } else {
        return binary_search_error(alice_bits, bob_bits, mid, length - length / 2);
    }
}

esp_err_t cascade_reconcile(const uint8_t *alice_bits,
                            const uint8_t *bob_bits,
                            int bit_count,
                            cascade_result_t *result) {
    if (!alice_bits || !bob_bits || !result) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // Initialize result
    int byte_count = (bit_count + 7) / 8;
    result->bitstream = malloc(byte_count);
    if (!result->bitstream) {
        return ESP_ERR_NO_MEM;
    }
    memcpy(result->bitstream, bob_bits, byte_count);
    result->bit_count = bit_count;
    result->leaked_bits = 0;
    result->success = false;
    
    // Check initial hash
    if (compare_hash(alice_bits, result->bitstream, bit_count)) {
        result->success = true;
        ESP_LOGI(TAG, "Bitstreams already match!");
        return ESP_OK;
    }
    
    // Cascade rounds
    int block_size = 16;  // Initial block size
    
    for (int round = 0; round < CASCADE_MAX_ROUNDS; round++) {
        ESP_LOGI(TAG, "Cascade round %d, block_size=%d", round, block_size);
        
        int num_blocks = (bit_count + block_size - 1) / block_size;
        int corrections = 0;
        
        for (int block = 0; block < num_blocks; block++) {
            int start = block * block_size;
            int length = (start + block_size > bit_count) ? 
                        (bit_count - start) : block_size;
            
            uint8_t alice_parity = calculate_parity(alice_bits, start, length);
            uint8_t bob_parity = calculate_parity(result->bitstream, start, length);
            
            result->leaked_bits++;  // Parity bit leaked
            
            if (alice_parity != bob_parity) {
                // Binary search for error
                int error_idx = binary_search_error(alice_bits, 
                                                   result->bitstream,
                                                   start, length);
                flip_bit(result->bitstream, error_idx);
                corrections++;
                
                result->leaked_bits += (int)log2(length);  // Binary search leakage
            }
        }
        
        ESP_LOGI(TAG, "Round %d: %d corrections, %d bits leaked",
                 round, corrections, result->leaked_bits);
        
        // Check if reconciliation is complete
        if (compare_hash(alice_bits, result->bitstream, bit_count)) {
            result->success = true;
            ESP_LOGI(TAG, "Cascade reconciliation successful!");
            ESP_LOGI(TAG, "Total leaked bits: %d", result->leaked_bits);
            return ESP_OK;
        }
        
        // Increase block size for next round
        if (round < 4) {
            block_size *= 2;
        } else {
            block_size = bit_count / 2;
        }
    }
    
    ESP_LOGW(TAG, "Cascade reconciliation failed after %d rounds", CASCADE_MAX_ROUNDS);
    return ESP_FAIL;
}

void free_cascade_result(cascade_result_t *result) {
    if (result && result->bitstream) {
        free(result->bitstream);
        result->bitstream = NULL;
    }
}
