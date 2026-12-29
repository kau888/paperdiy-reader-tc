#pragma once

#include <array>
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

struct HourSlot {
  const char* branch = "";     // e.g. "子"
  const char* timeRange = "";  // e.g. "11p-1a"
  const char* deity = "";      // e.g. "青龍"
  bool isLucky = false;        // true = 吉 (黃道), false = 凶 (黑道)
};

struct TungShingInfo {
  bool valid = false;
  std::string yearPillar;    // e.g. "丙午年"
  std::string monthPillar;   // e.g. "庚子月"
  std::string dayPillar;     // e.g. "壬申日"
  int monthBranch = 0;       // 0..11 (子..亥)
  int dayBranch = 0;         // 0..11 (子..亥)
  const char* officer = "";  // 建除十二神, e.g. "開"
  const char* nayin = "";    // 納音五行, e.g. "劍鋒金"
  const char* solarTerm = nullptr;  // 24 solar term if on this date, else nullptr
  std::string clashSimple;   // e.g. "沖虎 煞南"
  std::string clashFull;     // e.g. "沖虎(丙寅) 煞南"
  const char* yi = "";       // 宜
  const char* ji = "";       // 忌
  std::string luckyHours;    // 吉時, e.g. "子 丑 卯 午 申 酉"
  std::array<HourSlot, 12> hours{};  // All 12 double-hour slots (子..亥)
};

// Convert Gregorian date (1900-01-31 through 2100-12-31) to Chinese Lunar date.
LunarDate solarToLunar(int year, int month, int day);

// Compute Traditional Chinese 通勝 (Tung Shing / 農民曆) details for a Gregorian date.
TungShingInfo getTungShing(int year, int month, int day);

// Return the 24 Solar Term name on the given Gregorian date, or nullptr if none.
const char* solarTermTC(int year, int month, int day);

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
