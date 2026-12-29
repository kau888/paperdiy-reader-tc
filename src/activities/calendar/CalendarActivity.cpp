#include "CalendarActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <string>

#include "MappedInputManager.h"
#include "calendar/CalendarStore.h"
#include "calendar/LunarCalendar.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/Timezones.h"

namespace {
const char* const kWeekdays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
}  // namespace

void CalendarActivity::onEnter() {
  Activity::onEnter();
  timezones::applyToClock();
  CALENDAR_STORE.load();
  mode_ = ViewMode::MONTH;

  const time_t now = std::time(nullptr);
  if (now >= 1700000000) {
    struct tm tmLocal {};
    localtime_r(&now, &tmLocal);
    year_ = tmLocal.tm_year + 1900;
    month_ = tmLocal.tm_mon + 1;
    day_ = tmLocal.tm_mday;
    todayYear_ = year_;
    todayMonth_ = month_;
    todayDay_ = day_;
    clockSynced_ = true;
  } else {
    year_ = 2026;
    month_ = 12;
    day_ = 29;
    todayYear_ = 0;
    todayMonth_ = 0;
    todayDay_ = 0;
    clockSynced_ = false;
  }
  requestUpdate();
}

void CalendarActivity::shiftDay(int delta) {
  day_ += delta;
  while (day_ < 1) {
    --month_;
    if (month_ < 1) {
      month_ = 12;
      --year_;
    }
    day_ += lunar::daysInSolarMonth(year_, month_);
  }
  while (day_ > lunar::daysInSolarMonth(year_, month_)) {
    day_ -= lunar::daysInSolarMonth(year_, month_);
    ++month_;
    if (month_ > 12) {
      month_ = 1;
      ++year_;
    }
  }
  year_ = std::clamp(year_, 1900, 2100);
}

void CalendarActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mode_ == ViewMode::DETAIL) {
      mode_ = ViewMode::MONTH;
      requestUpdate();
    } else {
      onGoHome();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    mode_ = (mode_ == ViewMode::MONTH) ? ViewMode::DETAIL : ViewMode::MONTH;
    requestUpdate();
    return;
  }

  buttonNavigator_.onNext([this] {
    shiftDay(1);
    requestUpdate();
  });
  buttonNavigator_.onPrevious([this] {
    shiftDay(-1);
    requestUpdate();
  });
}

void CalendarActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (mode_ == ViewMode::DETAIL) {
    renderDetailView();
  } else {
    renderMonthView();
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void CalendarActivity::renderMonthView() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const lunar::LunarDate selLunar = lunar::solarToLunar(year_, month_, day_);
  const lunar::TungShingInfo ts = lunar::getTungShing(year_, month_, day_);
  char headerBuf[64];
  std::snprintf(headerBuf, sizeof(headerBuf), "%04d-%02d  %s", year_, month_,
                selLunar.valid ? lunar::formatYearGanzhiZodiacTC(selLunar.year).c_str() : "");
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);

  const int pad = 12;
  const int gridW = pageW - pad * 2;
  const int cellW = gridW / 7;
  const int gridTop = metrics.topPadding + metrics.headerHeight + 12;
  const int weekdayH = 28;

  // Weekday labels row
  for (int col = 0; col < 7; ++col) {
    const int x = pad + col * cellW;
    const int tw = renderer.getTextWidth(UI_10_FONT_ID, kWeekdays[col]);
    renderer.drawText(UI_10_FONT_ID, x + (cellW - tw) / 2, gridTop, kWeekdays[col], true, EpdFontFamily::BOLD);
  }
  renderer.drawLine(pad, gridTop + weekdayH - 2, pad + cellW * 7, gridTop + weekdayH - 2, true);

  const int firstDow = lunar::dayOfWeek(year_, month_, 1);
  const int totalDays = lunar::daysInSolarMonth(year_, month_);
  const int rows = (firstDow + totalDays + 6) / 7;
  const int cellsTop = gridTop + weekdayH + 4;
  const int cellH = std::min(74, (pageH - cellsTop - 330) / std::max(5, rows));

  for (int d = 1; d <= totalDays; ++d) {
    const int slot = firstDow + (d - 1);
    const int row = slot / 7;
    const int col = slot % 7;
    const int x = pad + col * cellW;
    const int y = cellsTop + row * cellH;
    const bool selected = (d == day_);
    const bool isToday = (clockSynced_ && year_ == todayYear_ && month_ == todayMonth_ && d == todayDay_);

    const lunar::LunarDate ld = lunar::solarToLunar(year_, month_, d);
    const bool hasEvent = CALENDAR_STORE.hasEventOnDate(year_, month_, d, ld);

    if (selected) {
      renderer.fillRect(x + 2, y + 2, cellW - 4, cellH - 4, true);
    } else if (isToday) {
      renderer.drawRect(x + 2, y + 2, cellW - 4, cellH - 4, true);
      renderer.drawRect(x + 3, y + 3, cellW - 6, cellH - 6, true);
    } else {
      renderer.drawRect(x + 2, y + 2, cellW - 4, cellH - 4, true);
    }

    const bool ink = !selected;
    char dayStr[8];
    std::snprintf(dayStr, sizeof(dayStr), "%d", d);
    const int dayW = renderer.getTextWidth(UI_12_FONT_ID, dayStr);
    renderer.drawText(UI_12_FONT_ID, x + (cellW - dayW) / 2, y + 7, dayStr, ink, EpdFontFamily::BOLD);

    // Sub-label: festival > solar term > lunar month (on day 1) > lunar day
    std::string sub;
    if (const char* fest = lunar::festivalTC(ld)) {
      sub = fest;
    } else if (const char* term = lunar::solarTermTC(year_, month_, d)) {
      sub = term;
    } else if (ld.valid && ld.day == 1) {
      sub = lunar::formatMonthTC(ld.month, ld.isLeap);
    } else if (ld.valid) {
      sub = lunar::formatDayTC(ld.day);
    }
    if (!sub.empty()) {
      const int subW = renderer.getTextWidth(SMALL_FONT_ID, sub.c_str());
      renderer.drawText(SMALL_FONT_ID, x + (cellW - subW) / 2, y + cellH - 27, sub.c_str(), ink);
    }

    if (hasEvent) {
      // Top-right corner dot so it never collides with the lunar sub-label.
      renderer.fillRect(x + cellW - 14, y + 6, 8, 8, ink);
    }
  }

  // Detail section below the grid
  int detailY = cellsTop + rows * cellH + 8;
  renderer.drawLine(pad, detailY, pageW - pad, detailY, true);
  detailY += 8;

  const int selDow = lunar::dayOfWeek(year_, month_, day_);
  char dateLine[64];
  std::snprintf(dateLine, sizeof(dateLine), "%04d-%02d-%02d (%s)", year_, month_, day_, kWeekdays[selDow]);
  renderer.drawText(UI_12_FONT_ID, pad + 6, detailY, dateLine, true, EpdFontFamily::BOLD);
  detailY += renderer.getLineHeight(UI_12_FONT_ID) + 4;

  std::string lunarLine = lunar::formatFullTC(selLunar);
  if (const char* fest = lunar::festivalTC(selLunar)) {
    lunarLine += "  ·  ";
    lunarLine += fest;
  }
  if (ts.solarTerm) {
    lunarLine += "  ·  ";
    lunarLine += ts.solarTerm;
  }
  renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, lunarLine.c_str(), true);
  detailY += renderer.getLineHeight(UI_10_FONT_ID) + 4;

  // Compact 通勝 summary + 宜 / 忌
  if (ts.valid) {
    const std::string tsLine = ts.dayPillar + " · " + ts.officer + " · " + ts.clashSimple;
    renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, tsLine.c_str(), true, EpdFontFamily::BOLD);
    detailY += renderer.getLineHeight(UI_10_FONT_ID) + 4;

    const int line10 = renderer.getLineHeight(UI_10_FONT_ID);
    const std::string yiLine = std::string("宜: ") + ts.yi;
    renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, yiLine.c_str(), true);
    detailY += line10 + 3;

    const std::string jiLine = std::string("忌: ") + ts.ji;
    renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, jiLine.c_str(), true);
    detailY += line10 + 5;
  }

  if (!clockSynced_) {
    renderer.drawText(SMALL_FONT_ID, pad + 6, detailY, "Clock not synced (connect Wi-Fi for today)", true);
    detailY += renderer.getLineHeight(SMALL_FONT_ID) + 4;
  }

  const auto events = CALENDAR_STORE.eventsForDate(year_, month_, day_, selLunar);
  const int maxDetailY = pageH - metrics.buttonHintsHeight - 6;
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);
  if (!CALENDAR_STORE.lastError().empty() && detailY + line10 <= maxDetailY) {
    renderer.drawLine(pad + 6, detailY, pageW - pad - 6, detailY, true);
    detailY += 5;
    renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, CALENDAR_STORE.lastError().c_str(), true, EpdFontFamily::BOLD);
  } else if (!events.empty() && detailY + line10 <= maxDetailY) {
    renderer.drawLine(pad + 6, detailY, pageW - pad - 6, detailY, true);
    detailY += 5;
    for (const auto& ev : events) {
      if (detailY + line10 > maxDetailY) break;
      const std::string line = std::string("• ") + ev;
      renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, line.c_str(), true, EpdFontFamily::BOLD);
      detailY += line10 + 3;
    }
  }

  const auto labels = mappedInput.mapLabels("Home", "通勝", "Day -", "Day +");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void CalendarActivity::renderDetailView() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const lunar::LunarDate ld = lunar::solarToLunar(year_, month_, day_);
  const lunar::TungShingInfo ts = lunar::getTungShing(year_, month_, day_);
  const int dow = lunar::dayOfWeek(year_, month_, day_);

  char headerBuf[64];
  std::snprintf(headerBuf, sizeof(headerBuf), "通勝  %04d-%02d-%02d (%s)", year_, month_, day_, kWeekdays[dow]);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);

  const int pad = metrics.contentSidePadding + 8;
  const int contentW = pageW - pad * 2;
  const int lineSmall = renderer.getLineHeight(SMALL_FONT_ID);
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);
  const int line12 = renderer.getLineHeight(UI_12_FONT_ID);
  int y = metrics.topPadding + metrics.headerHeight + 14;

  // Lunar date + festival/solar term banner
  renderer.drawText(UI_12_FONT_ID, pad, y, lunar::formatFullTC(ld).c_str(), true, EpdFontFamily::BOLD);
  y += line12 + 4;

  std::string tags = lunar::formatYearGanzhiZodiacTC(ld.year);
  if (const char* fest = lunar::festivalTC(ld)) {
    tags += "  ·  ";
    tags += fest;
  }
  if (ts.solarTerm) {
    tags += "  ·  節氣: ";
    tags += ts.solarTerm;
  }
  renderer.drawText(UI_10_FONT_ID, pad, y, tags.c_str(), true);
  y += line10 + 10;
  renderer.drawLine(pad, y, pageW - pad, y, true);
  y += 10;

  if (ts.valid) {
    // Pillars
    const std::string pillars = "干支: " + ts.yearPillar + "  " + ts.monthPillar + "  " + ts.dayPillar;
    renderer.drawText(UI_12_FONT_ID, pad, y, pillars.c_str(), true, EpdFontFamily::BOLD);
    y += line12 + 6;

    // 建除 & 納音
    const std::string officerLine = std::string("建除: ") + ts.officer + "日    五行: " + ts.nayin;
    renderer.drawText(UI_10_FONT_ID, pad, y, officerLine.c_str(), true);
    y += line10 + 6;

    // 沖煞
    const std::string clashLine = "沖煞: " + ts.clashFull;
    renderer.drawText(UI_10_FONT_ID, pad, y, clashLine.c_str(), true);
    y += line10 + 10;

    renderer.drawLine(pad, y, pageW - pad, y, true);
    y += 10;

    // 宜
    renderer.drawText(UI_12_FONT_ID, pad, y, "宜", true, EpdFontFamily::BOLD);
    const Rect yiBounds{pad + 36, y, contentW - 36, line10 * 2 + 4};
    UITheme::drawCenteredWrappedText(renderer, yiBounds, UI_10_FONT_ID, ts.yi, 2, true, EpdFontFamily::REGULAR,
                                     UITheme::TextVerticalAlignment::TOP);
    y += line10 * 2 + 8;

    // 忌
    renderer.drawText(UI_12_FONT_ID, pad, y, "忌", true, EpdFontFamily::BOLD);
    const Rect jiBounds{pad + 36, y, contentW - 36, line10 * 2 + 4};
    UITheme::drawCenteredWrappedText(renderer, jiBounds, UI_10_FONT_ID, ts.ji, 2, true, EpdFontFamily::REGULAR,
                                     UITheme::TextVerticalAlignment::TOP);
    y += line10 * 2 + 10;

    renderer.drawLine(pad, y, pageW - pad, y, true);
    y += 10;

    // All 12 double-hour slots (2 columns x 6 rows)
    renderer.drawText(UI_10_FONT_ID, pad, y, "十二時辰 (黃道吉 / 黑道凶):", true, EpdFontFamily::BOLD);
    y += line10 + 4;

    const int colGap = 12;
    const int colW = (contentW - colGap) / 2;
    const int slotH = lineSmall + 8;
    for (int h = 0; h < 12; ++h) {
      const int row = h % 6;
      const int col = h / 6;
      const int sx = pad + col * (colW + colGap);
      const int sy = y + row * slotH;
      const auto& slot = ts.hours[h];

      if (slot.isLucky) {
        renderer.drawRect(sx, sy, colW, slotH - 3, true);
      }
      char slotBuf[64];
      std::snprintf(slotBuf, sizeof(slotBuf), "%s %s %s(%s)", slot.branch, slot.timeRange,
                    slot.isLucky ? "吉" : "凶", slot.deity);
      renderer.drawText(SMALL_FONT_ID, sx + 6, sy + 3, slotBuf, true,
                        slot.isLucky ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    }
    y += 6 * slotH + 6;
  }

  // Events for the day (from /config/calendar.json)
  const auto events = CALENDAR_STORE.eventsForDate(year_, month_, day_, ld);
  const int maxY = pageH - metrics.buttonHintsHeight - 6;
  if (!events.empty() && y + line10 <= maxY) {
    renderer.drawLine(pad, y, pageW - pad, y, true);
    y += 6;
    renderer.drawText(UI_10_FONT_ID, pad, y, "日程:", true, EpdFontFamily::BOLD);
    y += line10 + 3;
    for (const auto& ev : events) {
      if (y + line10 > maxY) break;
      const std::string line = std::string("• ") + ev;
      renderer.drawText(UI_10_FONT_ID, pad, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += line10 + 3;
    }
  }

  const auto labels = mappedInput.mapLabels("Month", "Month", "Day -", "Day +");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
