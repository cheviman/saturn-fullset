/**
 *    Name:         arp-internal.h
 *    Description:  Stands in for Janus's arp-internal.h when arp.c is built on the PC (arp_test): what
 *                  arp.c uses of the real one's scu/map.h and arp/map.h is MEMORY_READ, MEMORY_WRITE
 *                  and ARP(x). The two accesses go to functions arp_test.c defines: its model of the
 *                  Comms Link's card, which records every access with its address (#205).
 *    Version:      0.2.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ARP_TEST_ARP_INTERNAL_H
#define ARP_TEST_ARP_INTERNAL_H

#include <stdint.h>

#define ARP(x) (0x22000000UL + (x))

#define OUTPUT  0x00080001UL
#define STATUS  0x00100001UL
#define INPUT   0x00180001UL
#define VERSION 0x00004AF0UL

// The bus as arp.c reaches it. The address is narrowed to the Saturn's 32 bits, so the test compares the
// address the access goes to on the console, whatever the PC's pointer size.
extern uint8_t arp_test_bus_read(int width, uint32_t addr);
extern void arp_test_bus_write(int width, uint32_t addr, uint32_t value);

#define MEMORY_READ(width, addr) arp_test_bus_read((width), (uint32_t)(addr))
#define MEMORY_WRITE(width, addr, value) arp_test_bus_write((width), (uint32_t)(addr), (uint32_t)(value))

#endif
