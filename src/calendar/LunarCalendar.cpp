#include "LunarCalendar.h"

#include <cstdint>

namespace lunar {
namespace {

// Canonical Chinese Lunar Calendar table for years 1900..2100 (201 entries).
// Bit layout of each entry:
//   bits  0.. 3: leap month number (1..12), or 0 if no leap month
//   bits  4..15: month lengths (1 = 30 days, 0 = 29 days), bit 15 = month 1, bit 4 = month 12
//   bit      16: leap month length (1 = 30 days, 0 = 29 days)
constexpr uint32_t kLunarInfo[201] = {
    0x04bd8, 0x04ae0, 0x0a570, 0x054d5, 0x0d260, 0x0d950, 0x16554, 0x056a0, 0x09ad0, 0x055d2,  // 1900-1909
    0x04ae0, 0x0a5b6, 0x0a4d0, 0x0d250, 0x1d255, 0x0b540, 0x0d6a0, 0x0ada2, 0x095b0, 0x14977,  // 1910-1919
    0x04970, 0x0a4b0, 0x0b4b5, 0x06a50, 0x06d40, 0x1ab54, 0x02b60, 0x09570, 0x052f2, 0x04970,  // 1920-1929
    0x06566, 0x0d4a0, 0x0ea50, 0x06e95, 0x05ad0, 0x02b60, 0x186e3, 0x092e0, 0x1c8d7, 0x0c950,  // 1930-1939
    0x0d4a0, 0x1d8a6, 0x0b550, 0x056a0, 0x1a5b4, 0x025d0, 0x092d0, 0x0d2b2, 0x0a950, 0x0b557,  // 1940-1949
    0x06ca0, 0x0b550, 0x15355, 0x04da0, 0x0a5b0, 0x14573, 0x052b0, 0x0a9a8, 0x0e950, 0x06aa0,  // 1950-1959
    0x0aea6, 0x0ab50, 0x04b60, 0x0aae4, 0x0a570, 0x05260, 0x0f263, 0x0d950, 0x05b57, 0x056a0,  // 1960-1969
    0x096d0, 0x04dd5, 0x04ad0, 0x0a4d0, 0x0d4d4, 0x0d250, 0x0d558, 0x0b540, 0x0b6a0, 0x195a6,  // 1970-1979
    0x095b0, 0x049b0, 0x0a974, 0x0a4b0, 0x0b27a, 0x06a50, 0x06d40, 0x0af46, 0x0ab60, 0x09570,  // 1980-1989
    0x04af5, 0x04970, 0x064b0, 0x074a3, 0x0ea50, 0x06b58, 0x055c0, 0x0ab60, 0x096d5, 0x092e0,  // 1990-1999
    0x0c960, 0x0d954, 0x0d4a0, 0x0da50, 0x07552, 0x056a0, 0x0abb7, 0x025d0, 0x092d0, 0x0cab5,  // 2000-2009
    0x0a950, 0x0b4a0, 0x0baa4, 0x0ad50, 0x055d9, 0x04ba0, 0x0a5b0, 0x15176, 0x052b0, 0x0a930,  // 2010-2019
    0x07954, 0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4e0, 0x0d260, 0x0ea65, 0x0d530,  // 2020-2029
    0x05aa0, 0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x1d0b6, 0x0d250, 0x0d520, 0x0dd45,  // 2030-2039
    0x0b5a0, 0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x1b255, 0x06d20, 0x0ada0,  // 2040-2049
    0x14b63, 0x09370, 0x049f8, 0x04970, 0x064b0, 0x168a6, 0x0ea50, 0x06b20, 0x1a6c4, 0x0aae0,  // 2050-2059
    0x0a2e0, 0x0d2e3, 0x0c960, 0x0d557, 0x0d4a0, 0x0da50, 0x05d55, 0x056a0, 0x0a6d0, 0x055d4,  // 2060-2069
    0x052d0, 0x0a9b8, 0x0a950, 0x0b4a0, 0x0b6a6, 0x0ad50, 0x055a0, 0x0aba4, 0x0a5b0, 0x052b0,  // 2070-2079
    0x0b273, 0x06930, 0x07337, 0x06aa0, 0x0ad50, 0x14b55, 0x04b60, 0x0a570, 0x054e4, 0x0d160,  // 2080-2089
    0x0e968, 0x0d520, 0x0daa0, 0x16aa6, 0x056d0, 0x04ae0, 0x0a9d4, 0x0a2d0, 0x0d150, 0x0f252,  // 2090-2099
    0x0d520,                                                                                   // 2100
};

int leapMonth(int y) { return static_cast<int>(kLunarInfo[y - 1900] & 0x0F); }

int leapDays(int y) {
  if (leapMonth(y) == 0) return 0;
  return (kLunarInfo[y - 1900] & 0x10000) ? 30 : 29;
}

int monthDays(int y, int m) { return (kLunarInfo[y - 1900] & (0x10000 >> m)) ? 30 : 29; }

int lunarYearDays(int y) {
  int sum = 348;  // 12 * 29
  for (int i = 0x8000; i > 0x08; i >>= 1) {
    sum += (kLunarInfo[y - 1900] & i) ? 1 : 0;
  }
  return sum + leapDays(y);
}

bool isLeapSolarYear(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

// Days from civil date to epoch (Howard Hinnant's algorithm, exact for all Gregorian dates).
int64_t daysFromCivil(int y, int m, int d) {
  y -= (m <= 2) ? 1 : 0;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

// Reference: 1900-01-31 is Lunar 1900-01-01.
const int64_t kBaseDays = daysFromCivil(1900, 1, 31);

const char* const kMonthNamesTC[12] = {"正月", "二月", "三月", "四月", "五月", "六月",
                                       "七月", "八月", "九月", "十月", "十一月", "臘月"};
const char* const kTenTC[4] = {"初", "十", "廿", "三"};
const char* const kDigitTC[10] = {"十", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
const char* const kStemsTC[10] = {"甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸"};
const char* const kBranchesTC[12] = {"子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥"};
const char* const kZodiacTC[12] = {"鼠", "牛", "虎", "兔", "龍", "蛇", "馬", "羊", "猴", "雞", "狗", "豬"};

}  // namespace

int daysInSolarMonth(int year, int month) {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 30;
  if (month == 2 && isLeapSolarYear(year)) return 29;
  return kDays[month - 1];
}

int dayOfWeek(int year, int month, int day) {
  const int64_t d = daysFromCivil(year, month, day);
  // 1970-01-01 (d == 0) was Thursday (4).
  int w = static_cast<int>((d + 4) % 7);
  if (w < 0) w += 7;
  return w;
}

LunarDate solarToLunar(int year, int month, int day) {
  LunarDate out;
  if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1 || day > daysInSolarMonth(year, month)) {
    return out;
  }

  int offset = static_cast<int>(daysFromCivil(year, month, day) - kBaseDays);
  if (offset < 0) return out;

  int lYear = 1900;
  int daysInYear = 0;
  while (lYear <= 2100 && offset >= 0) {
    daysInYear = lunarYearDays(lYear);
    if (offset < daysInYear) break;
    offset -= daysInYear;
    ++lYear;
  }
  if (lYear > 2100) return out;

  const int leap = leapMonth(lYear);
  bool isLeap = false;
  bool leapDone = false;
  int lMonth = 1;
  int daysInMonth = 0;

  while (lMonth <= 12) {
    if (leap > 0 && !leapDone && lMonth == leap + 1 && !isLeap) {
      --lMonth;
      isLeap = true;
      daysInMonth = leapDays(lYear);
    } else {
      daysInMonth = monthDays(lYear, lMonth);
    }

    if (offset < daysInMonth) break;
    offset -= daysInMonth;

    if (isLeap && lMonth == leap) {
      isLeap = false;
      leapDone = true;
    }
    ++lMonth;
  }

  out.year = lYear;
  out.month = lMonth;
  out.day = offset + 1;
  out.isLeap = isLeap;
  out.valid = true;
  return out;
}

std::string formatMonthTC(int month, bool isLeap) {
  if (month < 1 || month > 12) return "";
  return std::string(isLeap ? "閏" : "") + kMonthNamesTC[month - 1];
}

std::string formatDayTC(int day) {
  if (day < 1 || day > 30) return "";
  if (day == 10) return "初十";
  if (day == 20) return "二十";
  if (day == 30) return "三十";
  return std::string(kTenTC[day / 10]) + kDigitTC[day % 10];
}

std::string formatFullTC(const LunarDate& lunar) {
  if (!lunar.valid) return "";
  return std::string("農曆") + formatMonthTC(lunar.month, lunar.isLeap) + formatDayTC(lunar.day);
}

std::string formatYearGanzhiZodiacTC(int lunarYear) {
  int idx = (lunarYear - 1900 + 36) % 60;  // 1900 = 庚子 (36)
  if (idx < 0) idx += 60;
  return std::string(kStemsTC[idx % 10]) + kBranchesTC[idx % 12] + kZodiacTC[idx % 12] + "年";
}

const char* festivalTC(const LunarDate& lunar) {
  if (!lunar.valid || lunar.isLeap) return nullptr;
  if (lunar.month == 1 && lunar.day == 1) return "春節";
  if (lunar.month == 1 && lunar.day == 15) return "元宵";
  if (lunar.month == 5 && lunar.day == 5) return "端午";
  if (lunar.month == 7 && lunar.day == 7) return "七夕";
  if (lunar.month == 7 && lunar.day == 15) return "中元";
  if (lunar.month == 8 && lunar.day == 15) return "中秋";
  if (lunar.month == 9 && lunar.day == 9) return "重陽";
  if (lunar.month == 12 && lunar.day == 8) return "臘八";
  if (lunar.month == 12 && lunar.year >= 1900 && lunar.year <= 2100 && lunar.day == monthDays(lunar.year, 12)) {
    return "除夕";
  }
  return nullptr;
}

}  // namespace lunar
