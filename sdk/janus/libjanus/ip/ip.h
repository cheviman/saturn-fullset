/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_IP_H_
#define _JANUS_IP_H_

/// @file
/// @brief IP header structures and string constants for the Sega Saturn information program header.

#include <sys/cdefs.h>

#include <stdint.h>

/* Hardware IDs */
/// @brief The 16-character hardware ID string "SEGASATURN DATA ".
#define IP_HEADER_DATA_SIGNATURE "SEGASATURN DATA "
/// @brief The 16-character hardware ID string "SEGA SEGASATURN ".
#define IP_HEADER_BOOT_SIGNATURE "SEGA SEGASATURN "

/* Device info */
/// @brief The string "R" indicating ROM as the device info type.
#define IP_HEADER_DEVICE_INFO_ROM       "R"
/// @brief The string "S" indicating SRAM as the device info type.
#define IP_HEADER_DEVICE_INFO_SRAM      "S"
/// @brief The string "D" indicating DRAM as the device info type.
#define IP_HEADER_DEVICE_INFO_DRAM      "D"
/// @brief The string "F" indicating FRAM as the device info type.
#define IP_HEADER_DEVICE_INFO_FRAM      "F"

/* Area codes */
/// @brief The string "J" for the Japan area code.
#define IP_HEADER_AREA_CODE_JAPAN               "J"
/* Taiwan, Philippines, Korea */
/// @brief The string "T" for the Asia NTSC area code (Taiwan, Philippines, Korea).
#define IP_HEADER_AREA_CODE_ASIA_NTSC           "T"
/* USA, Canada, Central and South American NTSC (Brasil) */
/// @brief The string "U" for the America NTSC area code (USA, Canada, Central/South America).
#define IP_HEADER_AREA_CODE_AMERICA_NTSC        "U"
/* European PAL, Southeast Asian PAL, Central and South American PAL */
/// @brief The string "E" for the Europe PAL area code.
#define IP_HEADER_AREA_CODE_EUROPE_PAL          "E"

/* Back-up RAM info */
/// @brief The string "O" indicating back-up RAM uses odd bytes.
#define IP_HEADER_BUP_INFO_BRAM_ODD_BYTES       "O"
/// @brief The string "E" indicating back-up RAM uses even bytes.
#define IP_HEADER_BUP_INFO_BRAM_EVEN_BYTES      "E"
/// @brief The string "W" indicating back-up RAM uses words.
#define IP_HEADER_BUP_INFO_BRAM_WORDS           "W"

/// @brief A system ID layout with the IP size, both CPUs' stacks and the boot code's address and size;
/// packed.
typedef struct ip_header_data {
        /// @brief Hardware ID string, 16 bytes.
        uint8_t hardware_id[16];
        /// @brief Manufacturer ID string, 16 bytes.
        uint8_t manufacture_id[16];
        /// @brief Product ID string, 10 bytes.
        uint8_t product_id[10];
        /// @brief Version string, 6 bytes.
        uint8_t version[6];
        /// @brief Release date string, 8 bytes.
        uint8_t release_date[8];
        /// @brief Device info string, 8 bytes.
        uint8_t device_info[8];
        /// @brief Area symbols string, 10 bytes.
        uint8_t area_symbols[10];
        /// @brief Back-up RAM info string, 6 bytes.
        uint8_t bup_info[6];
        /// @brief Peripheral info string, 16 bytes.
        uint8_t peripheral_info[16];
        /// @brief Title string, 112 bytes.
        uint8_t title[112];

        /* Reserved area #2 */
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;

        /// @brief Length of the IP header data in bytes.
        uint32_t ip_length;
        /// @brief Master stack pointer address.
        uint32_t master_stack;

        /* Reserved area #3 */
        unsigned int :32;

        /// @brief Slave stack pointer address.
        uint32_t slave_stack;
        /// @brief Boot code load address.
        uint32_t boot_address;
        /// @brief Boot code size in bytes.
        uint32_t boot_size;

        /* Reserved area #3 */
        unsigned int :32;
        unsigned int :32;
} __packed ip_header_data_t;

/// @brief A system ID layout with a 4-byte checksum and no load fields; packed.
typedef struct ip_header_boot {
        /// @brief 16-byte hardware identification string.
        uint8_t hardware_id[16];
        /// @brief 16-byte manufacturer identification string.
        uint8_t manufacture_id[16];
        /// @brief 10-byte product identification string.
        uint8_t product_id[10];
        /// @brief 6-byte version string.
        uint8_t version[6];
        /// @brief 8-byte release date string.
        uint8_t release_date[8];
        /// @brief 8-byte device information string.
        uint8_t device_info[8];
        /// @brief 10-byte area code symbols string.
        uint8_t area_symbols[10];
        /// @brief 6-byte backup RAM information string.
        uint8_t bup_info[6];

        /* Reserved area #1 */
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;

        /// @brief 112-byte game title string.
        uint8_t title[112];

        /* Reserved area #2 */
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;

        /* Reserved area #3 */
        unsigned int :32;

        /// @brief 4-byte checksum.
        uint8_t checksum[4];

        /* Reserved area #4 */
        unsigned int :32;
        unsigned int :32;

        /* Reserved area #5 */
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;
        unsigned int :32;
} __packed ip_header_boot_t;

#endif /* !_JANUS_IP_H_ */
