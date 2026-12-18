/**
 *    Name:         map.h
 *    Description:  Stands in for Janus's scu/map.h when flash.h is built on the PC (flash_test): MEMORY_READ and
 *                  MEMORY_WRITE call the test's model of the Action Replay's two flash chips instead of reaching an
 *                  address, so the test sees every access flash.h makes.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FLASH_TEST_SCU_MAP_H
#define FLASH_TEST_SCU_MAP_H

#include <stdint.h>

// The access's width in bits is passed on, so a byte or a long access to the flash is seen and failed: flash.h
// reaches the two chips with 16-bit words only.
uint32_t flash_test_bus_read(int width, uint32_t addr);
void flash_test_bus_write(int width, uint32_t addr, uint32_t value);

#define MEMORY_READ(t, x) ((uint ## t ## _t)flash_test_bus_read((t), (uint32_t)(x)))
#define MEMORY_WRITE(t, x, y) flash_test_bus_write((t), (uint32_t)(x), (uint32_t)(y))

#endif
