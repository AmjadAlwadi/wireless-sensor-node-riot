#include "packet_compression.h"


/* Clamp utility macro */
#define CLAMP(val, min, max) ((val) < (min) ? (min) : ((val) > (max) ? (max) : (val)))


uint16_t compress_temp(int16_t temp) {
    /* Clamp to operational range */
    temp = CLAMP(temp, -4000, 8500);
    uint16_t compressed_temp = (uint16_t)(temp + 4000);
    compressed_temp /= MULTIPLIER;
    return compressed_temp;
}


uint32_t compress_pressure(uint32_t press) {
    /* Clamp to operational range */
    press = CLAMP(press, 30000, 110000);
    uint32_t compressed_press = press - 30000;
    compressed_press /= MULTIPLIER;
    return compressed_press;
}


int16_t decompress_temp(uint16_t temp) {
    int16_t decompressed_temp = (int16_t)(temp * MULTIPLIER);
    decompressed_temp -= 4000;
    printf("temp before decompression: %u, after: %d\n", temp, decompressed_temp);
    return decompressed_temp;
}


uint32_t decompress_pressure(uint32_t press) {
    uint32_t decompressed_press = press * MULTIPLIER;
    decompressed_press += 30000;
    printf("pressure before decompression: %lu, after: %lu\n", press, decompressed_press);
    return decompressed_press;
}
