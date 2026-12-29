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
#include "util/Timezones.h"

namespace {

struct LauncherEntry {
  const char* title;
  const char* subtitle;
  HomeMenuItem item;
};

constexpr LauncherEntry kEntries[] = {
    {"Books", "電子書  ·  eReader", HomeMenuItem::BOOKS},
    {"News", "新聞  ·  Phase 2", HomeMenuItem::NEWS},
    {"Cards", "條碼 / QR  ·  Membership", HomeMenuItem::CARDS},
    {"Calendar", "日曆 / 農曆  ·  Events", HomeMenuItem::CALENDAR},
    {"Weather", "天氣  ·  Phase 2", HomeMenuItem::WEATHER},
    {"Sync Now", "立即同步  ·  Phase 2", HomeMenuItem::SYNC_NOW},
    {"Settings", "設定  ·  Device & Timezone", HomeMenuItem::SETTINGS_MENU},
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
    case HomeMenuItem::CARDS:
      activityManager.goToCards();
      return;
    case HomeMenuItem::CALENDAR:
      activityManager.goToCalendar();
      return;
    case HomeMenuItem::SETTINGS_MENU:
      activityManager.goToSettings();
      return;
    case HomeMenuItem::NEWS:
      statusBanner_ = "News reader arrives in Phase 2";
      requestUpdate();
      return;
    case HomeMenuItem::WEATHER:
      statusBanner_ = "Weather forecast arrives in Phase 2";
      requestUpdate();
      return;
    case HomeMenuItem::SYNC_NOW:
      statusBanner_ = "Wi-Fi Sync arrives in Phase 2";
      requestUpdate();
      return;
    default:
      return;
  }
}

void LauncherActivity::loop() {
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

  buttonNavigator_.onNextRelease([this] {
    selectorIndex_ = (selectorIndex_ + 1) % kEntryCount;
    statusBanner_.clear();
    requestUpdate();
  });
  buttonNavigator_.onPreviousRelease([this] {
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

  const int pad = metrics.contentSidePadding + 6;
  const int contentTop = metrics.topPadding + metrics.headerHeight + 24;
  const int bottomReserve = metrics.buttonHintsHeight + 52;
  const int availH = pageH - contentTop - bottomReserve;
  const int rowH = std::min(92, availH / kEntryCount);

  for (int i = 0; i < kEntryCount; ++i) {
    const int y = contentTop + i * rowH;
    const bool selected = (i == selectorIndex_);
    const int boxH = rowH - 10;

    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, boxH, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, boxH, true);
    }

    const bool ink = !selected;
    const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
    const int subH = renderer.getLineHeight(UI_10_FONT_ID);
    const int blockTop = y + (boxH - titleH - subH - 4) / 2;

    renderer.drawText(UI_12_FONT_ID, pad + 18, blockTop, kEntries[i].title, ink, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, pad + 18, blockTop + titleH + 4, kEntries[i].subtitle, ink);
  }

  if (!statusBanner_.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, pageH - metrics.buttonHintsHeight - 34, statusBanner_.c_str(), true,
                              EpdFontFamily::BOLD);
  }

  const auto labels = mappedInput.mapLabels("", "Open", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
