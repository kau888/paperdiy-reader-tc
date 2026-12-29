#pragma once

#include <cstdint>
#include <string>

namespace lunar {

struct LunarDate {
  int year = 0;          // Lunar year (e.g. 2026)
  int month = 0;         // 1..12
  int day = 0;           // 1..30
  bool isLeap = false;   // true if leap month
  bool valid = false;
};

// Convert Gregorian date (1900-01-31 through 2100-12-31) to Chinese Lunar date.
LunarDate solarToLunar(int year, int month, int day);

// Traditional Chinese month name (e.g. "正月", "閏六月", "臘月").
std::string formatMonthTC(int month, bool isLeap);

// Traditional Chinese day name (e.g. "初一", "十五", "廿九", "三十").
std::string formatDayTC(int day);

// Full Traditional Chinese lunar date (e.g. "農曆十一月二十日").
std::string formatFullTC(const LunarDate& lunar);

// Sexagenary cycle year + Zodiac in Traditional Chinese (e.g. "丙午馬年").
std::string formatYearGanzhiZodiacTC(int lunarYear);

// Traditional Chinese festival name for a lunar date, or nullptr if none.
// Checks New Year's Eve (除夕) properly using month length.
const char* festivalTC(const LunarDate& lunar);

// Days in a Gregorian month (handles leap years).
int daysInSolarMonth(int year, int month);

// Day of week: 0 = Sunday .. 6 = Saturday.
int dayOfWeek(int year, int month, int day);

}  // namespace lunar
