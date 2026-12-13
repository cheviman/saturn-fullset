/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_SMPC_RTC_H_
#define _JANUS_SMPC_RTC_H_

/// @file
/// @brief Declares the SMPC real-time clock types and functions for setting, getting, and converting
/// time.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @defgroup SMPC_RTC SMPC RTC
/// The SMPC's real-time clock: its time as the SMPC keeps it, setting and reading it.

/// @addtogroup SMPC_RTC
/// @{

typedef enum smpc_time_month {
        /// @brief The first month, value 1.
        SMPC_TIME_JANUARY = 1,
        /// @brief The second month, value 2.
        SMPC_TIME_FEBRUARY,
        /// @brief The third month, value 3.
        SMPC_TIME_MARCH,
        /// @brief The fourth month, value 4.
        SMPC_TIME_APRIL,
        /// @brief The fifth month, value 5.
        SMPC_TIME_MAY,
        /// @brief The sixth month, value 6.
        SMPC_TIME_JUNE,
        /// @brief The seventh month, value 7.
        SMPC_TIME_JULY,
        /// @brief The eighth month, value 8.
        SMPC_TIME_AUGUST,
        /// @brief The ninth month, value 9.
        SMPC_TIME_SEPTEMBER,
        /// @brief The tenth month, value 10.
        SMPC_TIME_OCTOBER,
        /// @brief The eleventh month, value 11.
        SMPC_TIME_NOVEMBER,
        /// @brief The twelfth month, value 12.
        SMPC_TIME_DECEMBER
} smpc_time_month_t;

typedef enum smpc_time_week_day {
        /// @brief Sunday, value 0.
        SMPC_TIME_SUNDAY,
        /// @brief Monday, value 1.
        SMPC_TIME_MONDAY,
        /// @brief Tuesday, value 2.
        SMPC_TIME_TUESDAY,
        /// @brief Wednesday, value 3.
        SMPC_TIME_WEDNESDAY,
        /// @brief Thursday, value 4.
        SMPC_TIME_THURSDAY,
        /// @brief Friday, value 5.
        SMPC_TIME_FRIDAY,
        /// @brief Saturday, value 6.
        SMPC_TIME_SATURDAY
} smpc_time_week_day_t;

typedef struct smpc_time {
        uint16_t year;
        smpc_time_week_day_t week_day;
        smpc_time_month_t month;
        uint8_t day;
        uint8_t hours;
        uint8_t minutes;
        uint8_t seconds;
} smpc_time_t;

typedef struct smpc_time_dec {
        uint16_t year;
        smpc_time_week_day_t week_day;
        smpc_time_month_t month;
        uint8_t day;
        uint8_t hours;
        uint8_t minutes;
        uint8_t seconds;
} smpc_time_dec_t;

/// @param time Pointer to the BCD-encoded time to set on the SMPC.
/// @return Result of smpc_smc_call(SMPC_RTC_SETTIME).
extern uint8_t smpc_rtc_settime_call(const smpc_time_t *time);

/// @return Pointer to the current SMPC time in BCD format.
extern const smpc_time_t *smpc_rtc_time_get(void);

/// @param time Pointer to the BCD-encoded time to convert.
/// @param time_dec Pointer to where the decimal time is written.
extern void smpc_rtc_time_bcd_from(const smpc_time_t *time,
    smpc_time_dec_t *time_dec);

/// @param time_dec Pointer to the decimal time to convert.
/// @param time Pointer to where the BCD-encoded time is written.
extern void smpc_rtc_time_bcd_to(const smpc_time_dec_t *time_dec,
    smpc_time_t *time);

/// @}

__END_DECLS

#endif /* !_JANUS_SMPC_RTC_H_ */
