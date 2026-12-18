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

/// @brief The twelve months, January (1) through December (12).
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

/// @brief The seven days of the week, Sunday (0) through Saturday (6).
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

/// @brief A calendar date and time as the SMPC keeps it, in BCD encoding.
/// @details The fields hold BCD-encoded values, but for the month and the day of the week;
/// smpc_rtc_time_bcd_from() gives them in decimal.
typedef struct smpc_time {
        /// @brief Year in BCD encoding, for example 0x1997 for 1997.
        uint16_t year;
        /// @brief Day of the week, SMPC_TIME_SUNDAY (0) through SMPC_TIME_SATURDAY (6).
        smpc_time_week_day_t week_day;
        /// @brief Month, 1 (January) to 12 (December), as a plain number.
        smpc_time_month_t month;
        /// @brief Day of the month in BCD encoding, 0x01 through 0x31.
        uint8_t day;
        /// @brief Hour in BCD encoding, 0x00 through 0x23.
        uint8_t hours;
        /// @brief Minute in BCD encoding, 0x00 through 0x59.
        uint8_t minutes;
        /// @brief Second in BCD encoding, 0x00 through 0x59.
        uint8_t seconds;
} smpc_time_t;

/// @brief A calendar date and time in decimal (binary) representation.
/// @details Convert from BCD with smpc_rtc_time_bcd_from() or to BCD with smpc_rtc_time_bcd_to().
typedef struct smpc_time_dec {
        /// @brief Year in decimal, for example 1997.
        uint16_t year;
        /// @brief Day of the week, SMPC_TIME_SUNDAY (0) through SMPC_TIME_SATURDAY (6).
        smpc_time_week_day_t week_day;
        /// @brief Month in decimal, 1 (January) through 12 (December).
        smpc_time_month_t month;
        /// @brief Day of the month in decimal, 1 through 31.
        uint8_t day;
        /// @brief Hour in decimal, 0 through 23.
        uint8_t hours;
        /// @brief Minute in decimal, 0 through 59.
        uint8_t minutes;
        /// @brief Second in decimal, 0 through 59.
        uint8_t seconds;
} smpc_time_dec_t;

/// @param time Pointer to the BCD-encoded time to set on the SMPC.
/// @return Result of smpc_smc_call(SMPC_RTC_SETTIME).
///
/// ### Example
/// @code{.c}
/// const smpc_time_t now = *smpc_rtc_time_get();
/// uint8_t result = smpc_rtc_settime_call(&now);
/// @endcode
extern uint8_t smpc_rtc_settime_call(const smpc_time_t *time);

/// @return Pointer to the current SMPC time in BCD format.
///
/// ### Example
/// @code{.c}
/// const smpc_time_t *now = smpc_rtc_time_get(); // BCD, as the SMPC gives it
/// smpc_time_dec_t decimal;
/// smpc_rtc_time_bcd_from(now, &decimal);
/// @endcode
extern const smpc_time_t *smpc_rtc_time_get(void);

/// @param time Pointer to the BCD-encoded time to convert.
/// @param time_dec Pointer to where the decimal time is written.
///
/// ### Example
/// @code{.c}
/// const smpc_time_t *bcd = smpc_rtc_time_get();
/// smpc_time_dec_t dec;
/// smpc_rtc_time_bcd_from(bcd, &dec);
/// @endcode
extern void smpc_rtc_time_bcd_from(const smpc_time_t *time,
    smpc_time_dec_t *time_dec);

/// @param time_dec Pointer to the decimal time to convert.
/// @param time Pointer to where the BCD-encoded time is written.
///
/// ### Example
/// @code{.c}
/// smpc_time_dec_t dec = {1997, SMPC_TIME_WEDNESDAY, SMPC_TIME_JANUARY,
/// 	1, 12, 30, 0};
/// smpc_time_t bcd;
/// smpc_rtc_time_bcd_to(&dec, &bcd);
/// @endcode
extern void smpc_rtc_time_bcd_to(const smpc_time_dec_t *time_dec,
    smpc_time_t *time);

/// @}

__END_DECLS

#endif /* !_JANUS_SMPC_RTC_H_ */
