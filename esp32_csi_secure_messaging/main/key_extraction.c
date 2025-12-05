#include "key_extraction.h"
#include "esp_log.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>

static const char *TAG = "KEY_EXTRACTION";

// Comparator for qsort
static int compare_int8(const void *a, const void *b) {
    return (*(int8_t*)a - *(int8_t*)b);
}

void calculate_quantization_levels(const csi_collection_t *collection,
                                   int subcarrier_idx,
                                   float *levels,
                                   int num_levels) {
    // Collect all amplitude values for this subcarrier
    int8_t *values = malloc(collection->sample_count * sizeof(int8_t));
    
    for (int i = 0; i < collection->sample_count; i++) {
        values[i] = collection->samples[i].subcarrier_data[subcarrier_idx][0];
    }
    
    // Sort values
    qsort(values, collection->sample_count, sizeof(int8_t), compare_int8);
    
    // Calculate percentile-based quantization levels
    for (int i = 1; i < num_levels; i++) {
        int percentile_idx = (i * collection->sample_count) / num_levels;
        if (percentile_idx >= collection->sample_count) {
            percentile_idx = collection->sample_count - 1;
        }
        levels[i-1] = values[percentile_idx];
    }
    
    free(values);
}

static uint8_t quantize_value(int8_t value, const float *levels, int num_levels) {
    for (int i = 0; i < num_levels - 1; i++) {
        if (value < levels[i]) {
            return i;
        }
    }
    return num_levels - 1;
}

// Gray code encoding for q=2 bits: 00->00, 01->01, 10->11, 11->10
static uint8_t gray_encode(uint8_t value) {
    const uint8_t gray_map[4] = {0b00, 0b01, 0b11, 0b10};
    return gray_map[value & 0x03];
}

uint8_t apply_majority_rule(const csi_collection_t *collection,
                            int packet_idx,
                            int main_subcarrier_idx,
                            const float *quant_levels) {
    int num_bins = 1 << QUANTIZATION_BITS;  // 2^q bins
    int counts[4] = {0};  // For q=2, we have 4 possible symbols
    
    // Collect votes from 2m+1 neighboring subcarriers
    for (int offset = -MAJORITY_WINDOW; offset <= MAJORITY_WINDOW; offset++) {
        int sc_idx = main_subcarrier_idx + offset;
        
        // Boundary check
        if (sc_idx < 0 || sc_idx >= MAX_SUBCARRIERS) {
            continue;
        }
        
        int8_t amplitude = collection->samples[packet_idx].subcarrier_data[sc_idx][0];
        uint8_t symbol = quantize_value(amplitude, quant_levels, num_bins);
        counts[symbol]++;
    }
    
    // Find majority
    uint8_t majority_symbol = 0;
    int max_count = counts[0];
    for (int i = 1; i < num_bins; i++) {
        if (counts[i] > max_count) {
            max_count = counts[i];
            majority_symbol = i;
        }
    }
    
    return gray_encode(majority_symbol);
}

esp_err_t extract_raw_bitstream(const csi_collection_t *collection, 
                                extracted_key_t *key) {
    if (!collection || !key) {
        return ESP_ERR_INVALID_ARG;
    }
    
    int total_bits = collection->sample_count * BITS_PER_PACKET;
    key->bitstream = calloc((total_bits + 7) / 8, 1);
    if (!key->bitstream) {
        return ESP_ERR_NO_MEM;
    }
    key->bit_count = total_bits;
    
    // Get selected subcarrier indices
    int main_subcarriers[SELECTED_SUBCARRIERS];
    get_selected_subcarriers(main_subcarriers, SELECTED_SUBCARRIERS);
    
    // Calculate quantization levels for each selected subcarrier
    float quant_levels[SELECTED_SUBCARRIERS][3];  // 2^2-1 = 3 levels
    for (int i = 0; i < SELECTED_SUBCARRIERS; i++) {
        calculate_quantization_levels(collection, main_subcarriers[i], 
                                     quant_levels[i], 1 << QUANTIZATION_BITS);
    }
    
    // Extract bits
    int bit_idx = 0;
    for (int pkt = 0; pkt < collection->sample_count; pkt++) {
        for (int sc = 0; sc < SELECTED_SUBCARRIERS; sc++) {
            uint8_t symbol = apply_majority_rule(collection, pkt, 
                                                main_subcarriers[sc],
                                                quant_levels[sc]);
            
            // Store q bits
            for (int b = 0; b < QUANTIZATION_BITS; b++) {
                if (symbol & (1 << b)) {
                    key->bitstream[bit_idx / 8] |= (1 << (bit_idx % 8));
                }
                bit_idx++;
            }
        }
    }
    
    // Calculate min-entropy
    key->min_entropy = calculate_min_entropy(key->bitstream, key->bit_count);
    
    ESP_LOGI(TAG, "Extracted %d bits with min-entropy: %.2f", 
             key->bit_count, key->min_entropy);
    
    return ESP_OK;
}

float calculate_min_entropy(const uint8_t *bitstream, int bit_count) {
    // Count k*q bit patterns (for k=4, q=2: 8-bit patterns)
    int pattern_size = BITS_PER_PACKET;
    int num_patterns = bit_count / pattern_size;
    int pattern_counts[256] = {0};  // For 8-bit patterns
    
    for (int i = 0; i < num_patterns; i++) {
        uint8_t pattern = 0;
        for (int b = 0; b < pattern_size; b++) {
            int bit_idx = i * pattern_size + b;
            if (bitstream[bit_idx / 8] & (1 << (bit_idx % 8))) {
                pattern |= (1 << b);
            }
        }
        pattern_counts[pattern]++;
    }
    
    // Find maximum probability
    int max_count = 0;
    for (int i = 0; i < (1 << pattern_size); i++) {
        if (pattern_counts[i] > max_count) {
            max_count = pattern_counts[i];
        }
    }
    
    float max_prob = (float)max_count / num_patterns;
    float min_entropy = -log2f(max_prob);
    
    return min_entropy;
}

void free_extracted_key(extracted_key_t *key) {
    if (key && key->bitstream) {
        free(key->bitstream);
        key->bitstream = NULL;
        key->bit_count = 0;
    }
}
