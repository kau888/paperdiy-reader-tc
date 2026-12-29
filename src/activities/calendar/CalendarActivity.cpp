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
    day_ = 28;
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

void CalendarActivity::shiftMonth(int delta) {
  month_ += delta;
  while (month_ < 1) {
    month_ += 12;
    --year_;
  }
  while (month_ > 12) {
    month_ -= 12;
    ++year_;
  }
  year_ = std::clamp(year_, 1900, 2100);
  const int maxDay = lunar::daysInSolarMonth(year_, month_);
  if (day_ > maxDay) day_ = maxDay;
}

void CalendarActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    shiftMonth(1);
    requestUpdate();
    return;
  }

  buttonNavigator_.onNextRelease([this] {
    shiftDay(1);
    requestUpdate();
  });
  buttonNavigator_.onPreviousRelease([this] {
    shiftDay(-1);
    requestUpdate();
  });
}

void CalendarActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const lunar::LunarDate selLunar = lunar::solarToLunar(year_, month_, day_);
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
  const int cellH = std::min(82, (pageH - cellsTop - 250) / std::max(5, rows));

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
    renderer.drawText(UI_12_FONT_ID, x + (cellW - dayW) / 2, y + 8, dayStr, ink, EpdFontFamily::BOLD);

    // Sub-label: festival > lunar month (on day 1) > lunar day
    std::string sub;
    if (const char* fest = lunar::festivalTC(ld)) {
      sub = fest;
    } else if (ld.valid && ld.day == 1) {
      sub = lunar::formatMonthTC(ld.month, ld.isLeap);
    } else if (ld.valid) {
      sub = lunar::formatDayTC(ld.day);
    }
    if (!sub.empty()) {
      const int subW = renderer.getTextWidth(SMALL_FONT_ID, sub.c_str());
      renderer.drawText(SMALL_FONT_ID, x + (cellW - subW) / 2, y + cellH - 28, sub.c_str(), ink);
    }

    if (hasEvent) {
      renderer.fillRect(x + cellW / 2 - 3, y + cellH - 10, 6, 4, ink);
    }
  }

  // Detail section below the grid
  int detailY = cellsTop + rows * cellH + 14;
  renderer.drawLine(pad, detailY, pageW - pad, detailY, true);
  detailY += 10;

  const int selDow = lunar::dayOfWeek(year_, month_, day_);
  char dateLine[64];
  std::snprintf(dateLine, sizeof(dateLine), "%04d-%02d-%02d (%s)", year_, month_, day_, kWeekdays[selDow]);
  renderer.drawText(UI_12_FONT_ID, pad + 6, detailY, dateLine, true, EpdFontFamily::BOLD);
  detailY += renderer.getLineHeight(UI_12_FONT_ID) + 6;

  std::string lunarLine = lunar::formatFullTC(selLunar);
  if (const char* fest = lunar::festivalTC(selLunar)) {
    lunarLine += "  ·  ";
    lunarLine += fest;
  }
  renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, lunarLine.c_str(), true);
  detailY += renderer.getLineHeight(UI_10_FONT_ID) + 8;

  if (!clockSynced_) {
    renderer.drawText(SMALL_FONT_ID, pad + 6, detailY, "Clock not synced (connect Wi-Fi for today's date)", true);
    detailY += renderer.getLineHeight(SMALL_FONT_ID) + 6;
  }

  const auto events = CALENDAR_STORE.eventsForDate(year_, month_, day_, selLunar);
  const int maxDetailY = pageH - metrics.buttonHintsHeight - 8;
  if (events.empty()) {
    if (detailY + 20 < maxDetailY) {
      renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, "No events", true);
    }
  } else {
    for (const auto& ev : events) {
      if (detailY + renderer.getLineHeight(UI_10_FONT_ID) > maxDetailY) break;
      const std::string line = std::string("• ") + ev;
      renderer.drawText(UI_10_FONT_ID, pad + 6, detailY, line.c_str(), true);
      detailY += renderer.getLineHeight(UI_10_FONT_ID) + 4;
    }
  }

  const auto labels = mappedInput.mapLabels("Home", "Next Mo", "Day -", "Day +");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
