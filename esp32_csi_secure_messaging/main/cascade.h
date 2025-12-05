#ifndef CASCADE_H
#define CASCADE_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_system.h" 

#define CASCADE_MAX_ROUNDS 10

typedef struct {
    uint8_t *bitstream;
    int bit_count;
    int leaked_bits;
    bool success;
} cascade_result_t;

// Bob reconciles his bitstream to match Alice's
esp_err_t cascade_reconcile(const uint8_t *alice_bits,
                            const uint8_t *bob_bits,
                            int bit_count,
                            cascade_result_t *result);

// Calculate parity of a bit block
uint8_t calculate_parity(const uint8_t *bits, int start, int length);

// Free cascade result
void free_cascade_result(cascade_result_t *result);

#endif

