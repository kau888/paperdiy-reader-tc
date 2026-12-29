#include "LauncherActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "sync/PaperDiySync.h"
#include "util/Timezones.h"

namespace {

struct LauncherEntry {
  const char* title;
  const char* subtitle;
  HomeMenuItem item;
};

// Slot 0 (Sync Now) spans the full top row; slots 1..6 form a 2-column x 3-row tile grid.
constexpr LauncherEntry kEntries[] = {
    {"Sync Now", "立即同步  ·  Time, Weather & News", HomeMenuItem::SYNC_NOW},
    {"Books", "電子書", HomeMenuItem::BOOKS},
    {"News", "新聞", HomeMenuItem::NEWS},
    {"Cards", "條碼 / QR", HomeMenuItem::CARDS},
    {"Calendar", "日曆 / 通勝", HomeMenuItem::CALENDAR},
    {"Weather", "天氣", HomeMenuItem::WEATHER},
    {"Settings", "設定", HomeMenuItem::SETTINGS_MENU},
};

constexpr int kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

}  // namespace

LauncherActivity::LauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                   const HomeMenuItem initialItem)
    : Activity("Launcher", renderer, mappedInput) {
  for (int i = 0; i < kEntryCount; ++i) {
    if (kEntries[i].item == initialItem) {
      selectorIndex_ = i;
      break;
    }
  }
}

void LauncherActivity::onEnter() {
  Activity::onEnter();
  timezones::applyToClock();
  statusBanner_.clear();
  requestUpdate();
}

void LauncherActivity::activateSelected() {
  statusBanner_.clear();
  switch (kEntries[selectorIndex_].item) {
    case HomeMenuItem::BOOKS:
      activityManager.goToBooks();
      return;
    case HomeMenuItem::NEWS:
      activityManager.goToNews();
      return;
    case HomeMenuItem::CARDS:
      activityManager.goToCards();
      return;
    case HomeMenuItem::CALENDAR:
      activityManager.goToCalendar();
      return;
    case HomeMenuItem::WEATHER:
      activityManager.goToWeather();
      return;
    case HomeMenuItem::SYNC_NOW:
      activityManager.goToSync();
      return;
    case HomeMenuItem::SETTINGS_MENU:
      activityManager.goToSettings();
      return;
    default:
      return;
  }
}

void LauncherActivity::loop() {
  // Check optional USB-powered daily auto-sync once per minute.
  static unsigned long lastAutoCheckMs = 0;
  const unsigned long nowMs = millis();
  if (lastAutoCheckMs == 0 || (nowMs - lastAutoCheckMs) >= 60000) {
    lastAutoCheckMs = nowMs;
    if (paperdiy_sync::shouldAutoSyncNow()) {
      activityManager.goToSync();
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateSelected();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (!statusBanner_.empty()) {
      statusBanner_.clear();
      requestUpdate();
    }
    return;
  }

  buttonNavigator_.onNext([this] {
    selectorIndex_ = (selectorIndex_ + 1) % kEntryCount;
    statusBanner_.clear();
    requestUpdate();
  });
  buttonNavigator_.onPrevious([this] {
    selectorIndex_ = (selectorIndex_ - 1 + kEntryCount) % kEntryCount;
    statusBanner_.clear();
    requestUpdate();
  });
}

void LauncherActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  std::string header = "PaperDIY";
  const time_t now = std::time(nullptr);
  if (now >= 1700000000) {
    struct tm tmLocal {};
    localtime_r(&now, &tmLocal);
    char dateBuf[24];
    std::snprintf(dateBuf, sizeof(dateBuf), "  ·  %04d-%02d-%02d", tmLocal.tm_year + 1900, tmLocal.tm_mon + 1,
                  tmLocal.tm_mday);
    header += dateBuf;
  }

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, header.c_str(), nullptr, false);

  const int pad = 18;
  const int gap = 14;
  const int contentTop = metrics.topPadding + metrics.headerHeight + 20;
  const int bottomReserve = metrics.buttonHintsHeight + 48;
  const int availH = pageH - contentTop - bottomReserve;

  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const int subH = renderer.getLineHeight(UI_10_FONT_ID);

  // Full-width top banner tile: Sync Now (slot 0)
  const int syncH = std::min(110, availH / 4);
  const int fullW = pageW - pad * 2;
  {
    const bool selected = (selectorIndex_ == 0);
    if (selected) {
      renderer.fillRect(pad, contentTop, fullW, syncH, true);
    } else {
      renderer.drawRect(pad, contentTop, fullW, syncH, true);
      renderer.drawRect(pad + 1, contentTop + 1, fullW - 2, syncH - 2, true);
    }
    const bool ink = !selected;
    std::string syncSub = kEntries[0].subtitle;
    const auto st = paperdiy_sync::loadLastSyncState();
    if (!st.timestamp.empty()) {
      syncSub = "Last: " + st.timestamp + (st.hasStatus ? (st.ok ? "  OK" : "  ERR") : "");
    } else if (!st.ymd.empty()) {
      syncSub = "Last: " + st.ymd + (st.hasStatus ? (st.ok ? "  OK" : "  ERR") : "");
    }
    const int blockTop = contentTop + (syncH - titleH - subH - 6) / 2;
    const int tw = renderer.getTextWidth(UI_12_FONT_ID, kEntries[0].title, EpdFontFamily::BOLD);
    const int sw = renderer.getTextWidth(UI_10_FONT_ID, syncSub.c_str());
    renderer.drawText(UI_12_FONT_ID, pad + (fullW - tw) / 2, blockTop, kEntries[0].title, ink, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, pad + (fullW - sw) / 2, blockTop + titleH + 6, syncSub.c_str(), ink);
  }

  // 2-column x 3-row tile grid for the remaining 6 items
  const int gridTop = contentTop + syncH + gap + 4;
  const int gridAvailH = pageH - gridTop - bottomReserve;
  const int tileW = (fullW - gap) / 2;
  const int tileH = (gridAvailH - gap * 2) / 3;

  for (int i = 1; i < kEntryCount; ++i) {
    const int gridIdx = i - 1;
    const int row = gridIdx / 2;
    const int col = gridIdx % 2;
    const int x = pad + col * (tileW + gap);
    const int y = gridTop + row * (tileH + gap);
    const bool selected = (i == selectorIndex_);

    if (selected) {
      renderer.fillRect(x, y, tileW, tileH, true);
    } else {
      renderer.drawRect(x, y, tileW, tileH, true);
    }

    const bool ink = !selected;
    const int blockTop = y + (tileH - titleH - subH - 8) / 2;
    const int tw = renderer.getTextWidth(UI_12_FONT_ID, kEntries[i].title, EpdFontFamily::BOLD);
    const int sw = renderer.getTextWidth(UI_10_FONT_ID, kEntries[i].subtitle);
    renderer.drawText(UI_12_FONT_ID, x + (tileW - tw) / 2, blockTop, kEntries[i].title, ink, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x + (tileW - sw) / 2, blockTop + titleH + 8, kEntries[i].subtitle, ink);
  }

  if (!statusBanner_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, pageH - metrics.buttonHintsHeight - 32, statusBanner_.c_str(), true,
                              EpdFontFamily::BOLD);
  }

  const auto labels = mappedInput.mapLabels("", "Open", "Prev", "Next");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
