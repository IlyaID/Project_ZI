#ifndef KEY_EXTRACTION_H
#define KEY_EXTRACTION_H

#include "csi_manager.h"
#include <stdint.h>
#include <stdbool.h>
#include "esp_system.h"  // Change this

#define QUANTIZATION_BITS 2  // q=2 bits per subcarrier
#define MAJORITY_WINDOW 4    // m=4 (use 2m+1=9 subcarriers)
#define BITS_PER_PACKET (SELECTED_SUBCARRIERS * QUANTIZATION_BITS)

typedef struct {
    uint8_t *bitstream;
    int bit_count;
    float min_entropy;
} extracted_key_t;

// Extract raw bitstream from CSI samples
esp_err_t extract_raw_bitstream(const csi_collection_t *collection, 
                                extracted_key_t *key);

// Calculate quantization levels using percentiles
void calculate_quantization_levels(const csi_collection_t *collection,
                                   int subcarrier_idx,
                                   float *levels,
                                   int num_levels);

// Apply majority rule
uint8_t apply_majority_rule(const csi_collection_t *collection,
                            int packet_idx,
                            int main_subcarrier_idx,
                            const float *quant_levels);

// Calculate min-entropy of bitstream
float calculate_min_entropy(const uint8_t *bitstream, int bit_count);

// Free extracted key
void free_extracted_key(extracted_key_t *key);

#endif
