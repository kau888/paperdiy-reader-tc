#include "LunarCalendar.h"

#include <cmath>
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

// Classic 24 Solar Term minute offsets from 小寒 of year 1900 (UTC+8 base).
constexpr int32_t kSolarTermMinutes[24] = {
    0,       21208,   42467,   63836,   85337,   107014,  128867,  150921,
    173149,  195551,  218072,  240693,  263343,  285989,  308563,  331033,
    353350,  375494,  397447,  419210,  440795,  462224,  483532,  504758,
};

const char* const kSolarTermsTC[24] = {
    "小寒", "大寒", "立春", "雨水", "驚蟄", "春分",
    "清明", "穀雨", "立夏", "小滿", "芒種", "夏至",
    "小暑", "大暑", "立秋", "處暑", "白露", "秋分",
    "寒露", "霜降", "立冬", "小雪", "大雪", "冬至",
};

const char* const kMonthNamesTC[12] = {"正月", "二月", "三月", "四月", "五月", "六月",
                                       "七月", "八月", "九月", "十月", "十一月", "臘月"};
const char* const kTenTC[4] = {"初", "十", "廿", "三"};
const char* const kDigitTC[10] = {"十", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
const char* const kStemsTC[10] = {"甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸"};
const char* const kBranchesTC[12] = {"子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥"};
const char* const kZodiacTC[12] = {"鼠", "牛", "虎", "兔", "龍", "蛇", "馬", "羊", "猴", "雞", "狗", "豬"};

// 建除十二神
const char* const kOfficersTC[12] = {"建", "除", "滿", "平", "定", "執", "破", "危", "成", "收", "開", "閉"};

// Standard 宜 / 忌 lists derived from 建除十二神 (Traditional Chinese)
const char* const kYiByOfficer[12] = {
    "出行、上任、會友、上書、入學",        // 建
    "祭祀、祈福、求嗣、解除、沐浴、掃舍",  // 除
    "祈福、求嗣、開市、交易、立券、納財",  // 滿
    "修飾垣牆、平治道塗、餘事勿取",        // 平
    "祭祀、祈福、求嗣、納采、訂盟、冠笄",  // 定
    "祭祀、祈福、捕捉、畋獵、造屋",        // 執
    "破屋、壞垣、治病、求醫",              // 破
    "祭祀、祈福、安床、拆卸、破土",        // 危
    "祭祀、祈福、開市、交易、立券、納財、入學",  // 成
    "納財、交易、立券、捕捉、結網",        // 收
    "祭祀、祈福、出行、開市、交易、納采、動土",  // 開
    "祭祀、祈福、築堤、修造、補垣",        // 閉
};

const char* const kJiByOfficer[12] = {
    "動土、開倉、嫁娶、安葬",        // 建
    "嫁娶、開市、出行、移徙",        // 除
    "嫁娶、安葬、造船、動土",        // 滿
    "嫁娶、開市、移徙、入宅、動土",  // 平
    "訴訟、出行、動土、安葬",        // 定
    "開市、交易、納財、移徙",        // 執
    "嫁娶、開市、出行、簽約、入宅",  // 破
    "登高、行船、出行、動土",        // 危
    "訴訟、安葬、詞訟",              // 成
    "嫁娶、安葬、開市、出行",        // 收
    "安葬、訴訟、伐木",              // 開
    "開市、交易、納財、嫁娶、出行",  // 閉
};

// 納音五行 (30 entries for 60 sexagenary pairs, indexed by ganzhi / 2)
const char* const kNayinTC[30] = {
    "海中金", "爐中火", "大林木", "路旁土", "劍鋒金",
    "山頭火", "澗下水", "城頭土", "白蠟金", "楊柳木",
    "泉中水", "屋上土", "霹靂火", "松柏木", "長流水",
    "沙中金", "山下火", "平地木", "壁上土", "金箔金",
    "覆燈火", "天河水", "大驛土", "釵釧金", "桑柘木",
    "大溪水", "沙中土", "天上火", "石榴木", "大海水",
};

// 煞方 by day branch (0=子..11=亥)
const char* const kShaDirTC[12] = {
    "南", "東", "北", "西", "南", "東", "北", "西", "南", "東", "北", "西",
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

// Days from civil date to Unix epoch (Howard Hinnant's algorithm, exact for all Gregorian dates).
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

// Day-of-month (in Gregorian calendar, UTC+8) of solar term index (0..23) in year `y`.
// Reference instant: 1900-01-06 02:05:00 UTC (10:05:00 UTC+8) is 小寒 (index 0).
int solarTermDay(int year, int termIdx) {
  // Exact day offset from Unix epoch (1970-01-01) for 1900-01-06 10:05:00 UTC+8
  static const double kBaseEpochDays =
      static_cast<double>(daysFromCivil(1900, 1, 6)) + (10.0 * 60.0 + 5.0) / 1440.0;
  const double termDays =
      kBaseEpochDays + 365.2422 * static_cast<double>(year - 1900) +
      static_cast<double>(kSolarTermMinutes[termIdx]) / 1440.0;
  const int64_t wholeDay = static_cast<int64_t>(std::floor(termDays));

  // Convert wholeDay back to (y, m, d) using Howard Hinnant's civil_from_days.
  const int64_t z = wholeDay + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t y = static_cast<int64_t>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const unsigned d = doy - (153 * mp + 2) / 5 + 1;
  (void)y;
  return static_cast<int>(d);
}

// Sexagenary index (0..59) for a Gregorian date's day pillar.
// Reference: 1970-01-01 (daysFromCivil == 0) is 辛巳 (index 17).
int dayGanzhiIndex(int year, int month, int day) {
  int64_t idx = (daysFromCivil(year, month, day) + 17) % 60;
  if (idx < 0) idx += 60;
  return static_cast<int>(idx);
}

std::string formatGanzhi(int idx) {
  idx %= 60;
  if (idx < 0) idx += 60;
  return std::string(kStemsTC[idx % 10]) + kBranchesTC[idx % 12];
}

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

const char* solarTermTC(int year, int month, int day) {
  if (year < 1900 || year > 2100 || month < 1 || month > 12) return nullptr;
  const int t1 = (month - 1) * 2;
  const int t2 = t1 + 1;
  if (day == solarTermDay(year, t1)) return kSolarTermsTC[t1];
  if (day == solarTermDay(year, t2)) return kSolarTermsTC[t2];
  return nullptr;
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

TungShingInfo getTungShing(int year, int month, int day) {
  TungShingInfo info;
  if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1 || day > daysInSolarMonth(year, month)) {
    return info;
  }

  // Year pillar switches at 立春 (solar term index 2, early Feb).
  const int lichunDay = solarTermDay(year, 2);
  int gzYear = year;
  if (month < 2 || (month == 2 && day < lichunDay)) {
    gzYear = year - 1;
  }
  int yearIdx = (gzYear - 1900 + 36) % 60;  // 1900 = 庚子 (36)
  if (yearIdx < 0) yearIdx += 60;

  // Month pillar switches at the 12 節 (even indices: 0=小寒, 2=立春, ..., 22=大雪).
  // Month offset from 寅月(0) = 立春..驚蟄-1.
  const int jieDay = solarTermDay(year, (month - 1) * 2);
  int monthOrderFromYin = (month + 10) % 12;  // Feb=0(寅), Mar=1(卯), ..., Jan=11(丑)
  if (day < jieDay) {
    monthOrderFromYin = (monthOrderFromYin + 11) % 12;
  }
  // Five Tigers rule (五虎遁): stem of 寅月 depends on year stem.
  const int yearStem = yearIdx % 10;
  const int yinMonthStem = ((yearStem % 5) * 2 + 2) % 10;
  const int monthStem = (yinMonthStem + monthOrderFromYin) % 10;
  const int monthBranch = (2 + monthOrderFromYin) % 12;  // 寅=2

  // Day pillar
  const int dayIdx = dayGanzhiIndex(year, month, day);
  const int dayStem = dayIdx % 10;
  const int dayBranch = dayIdx % 12;

  // 建除十二神
  const int officerIdx = (dayBranch - monthBranch + 12) % 12;

  // 沖煞 (exact opposite stem/branch in the sexagenary cycle)
  const int clashBranch = (dayBranch + 6) % 12;
  const int clashStem = (dayStem + 4) % 10;  // opposite branch with matching polarity: (s+4)%10 or (s-6)%10
  const std::string clashAnimal = kZodiacTC[clashBranch];
  const std::string clashGz = std::string(kStemsTC[clashStem]) + kBranchesTC[clashBranch];
  const char* shaDir = kShaDirTC[dayBranch];

  // 十二時辰 (黃道吉時 / 黑道凶時)
  // 十二神 starting at 青龍 = (dayBranch % 6) * 2
  static constexpr const char* kHourRanges[12] = {
      "11p-1a", "1a-3a",  "3a-5a",  "5a-7a",  "7a-9a",   "9a-11a",
      "11a-1p", "1p-3p",  "3p-5p",  "5p-7p",  "7p-9p",   "9p-11p",
  };
  static constexpr const char* kTwelveDeities[12] = {
      "青龍", "明堂", "天刑", "朱雀", "金匱", "天德",
      "白虎", "玉堂", "天牢", "玄武", "司命", "勾陳",
  };
  static constexpr bool kDeityLucky[12] = {
      true,  true,  false, false, true,  true,
      false, true,  false, false, true,  false,
  };
  const int qingLongStart = (dayBranch % 6) * 2;
  std::string lucky;
  for (int h = 0; h < 12; ++h) {
    const int deityIdx = (h - qingLongStart + 12) % 12;
    HourSlot slot;
    slot.branch = kBranchesTC[h];
    slot.timeRange = kHourRanges[h];
    slot.deity = kTwelveDeities[deityIdx];
    slot.isLucky = kDeityLucky[deityIdx];
    info.hours[h] = slot;
    if (slot.isLucky) {
      if (!lucky.empty()) lucky += " ";
      lucky += slot.branch;
    }
  }

  info.valid = true;
  info.yearPillar = formatGanzhi(yearIdx) + "年";
  info.monthPillar = std::string(kStemsTC[monthStem]) + kBranchesTC[monthBranch] + "月";
  info.dayPillar = formatGanzhi(dayIdx) + "日";
  info.monthBranch = monthBranch;
  info.dayBranch = dayBranch;
  info.officer = kOfficersTC[officerIdx];
  info.nayin = kNayinTC[dayIdx / 2];
  info.solarTerm = solarTermTC(year, month, day);
  info.clashSimple = std::string("沖") + clashAnimal + " 煞" + shaDir;
  info.clashFull = std::string("沖") + clashAnimal + "(" + clashGz + ") 煞" + shaDir;
  info.yi = kYiByOfficer[officerIdx];
  info.ji = kJiByOfficer[officerIdx];
  info.luckyHours = std::move(lucky);
  return info;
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
