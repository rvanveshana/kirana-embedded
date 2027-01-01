/* Reusable CRC-8 (SMBus/Sensirion) and CRC-16 (Modbus RTU) helpers.
 * Compiled with -ffunction-sections so each function costs 0 bytes if unreferenced.
 */
#include <stdint.h>

uint8_t khal_crc8(uint8_t seed, uint8_t data) {
    uint8_t crc = (uint8_t)(seed ^ data);
    for (int i = 0; i < 8; i++) {
        crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
    }
    return crc;
}

uint16_t khal_crc16_modbus(uint16_t crc, uint8_t data) {
    crc ^= (uint16_t)data;
    for (int i = 0; i < 8; i++) {
        crc = (crc & 1u) ? (uint16_t)((crc >> 1) ^ 0xA001u) : (uint16_t)(crc >> 1);
    }
    return crc;
}
