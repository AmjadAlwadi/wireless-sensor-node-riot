#ifndef _PACKET_COMPRESSION_H_
#define _PACKET_COMPRESSION_H_

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "udp.h"

/*
 * Takes temperature in centi degree celsius in range -32000 - 32000 and returns
 * a compressed temp in the operational range -4000 - 8500, scaled down
 * according to the resolution selected at compilation time.
 */
uint16_t compress_temp(int16_t temp);


/*
 * Takes pressure in pascal in range 0 - 4294967295 and returns
 * a compressed pressure in the operational range 30000 - 110000, scaled down
 * according to the resolution selected at compilation time.
 */
uint32_t compress_pressure(uint32_t pressure);


/*
 * Temperature decompression: input is compressed uint16_t.
 * Output is original int16_t in centi-degrees Celsius.
 */
int16_t decompress_temp(uint16_t temp);


/*
 * Pressure decompression: input is compressed uint32_t.
 * Output is original uint32_t in Pascals.
 */
uint32_t decompress_pressure(uint32_t press);


#endif /* _PACKET_COMPRESSION_H_ */
