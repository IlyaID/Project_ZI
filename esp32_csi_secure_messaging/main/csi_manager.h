#ifndef CSI_MANAGER_H
#define CSI_MANAGER_H

#include "esp_wifi.h"
#include "esp_wifi_types.h"
#include "esp_system.h"

#define CSI_PACKET_COUNT 300
#define MAX_SUBCARRIERS 56  // For 2.4GHz 20MHz bandwidth
#define SELECTED_SUBCARRIERS 4

typedef struct {
    int8_t subcarrier_data[MAX_SUBCARRIERS][2];  // [amplitude, phase]
    uint32_t timestamp;
    int8_t rssi;
} csi_sample_t;

typedef struct {
    csi_sample_t samples[CSI_PACKET_COUNT];
    int sample_count;
    bool is_alice;  // true for Alice (AP), false for Bob (STA)
} csi_collection_t;

// Initialize CSI collection
esp_err_t csi_manager_init(bool is_alice);

// Start CSI collection (with shaking for Bob)
esp_err_t csi_manager_start_collection(csi_collection_t *collection);

// Stop CSI collection
esp_err_t csi_manager_stop_collection(void);

// Get selected subcarrier indices
void get_selected_subcarriers(int *indices, int count);

#endif
