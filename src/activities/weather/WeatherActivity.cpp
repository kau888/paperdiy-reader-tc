#include "WeatherActivity.h"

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
#include "weather/WeatherStore.h"

namespace {
constexpr int kHoursPerPage = 12;

std::string formatUpdated(int64_t epoch) {
  if (epoch < 1700000000) return "Updated: unknown";
  const time_t t = static_cast<time_t>(epoch);
  struct tm tmLocal {};
  localtime_r(&t, &tmLocal);
  char buf[48];
  std::snprintf(buf, sizeof(buf), "Updated %02d-%02d %02d:%02d", tmLocal.tm_mon + 1, tmLocal.tm_mday,
                tmLocal.tm_hour, tmLocal.tm_min);
  return std::string(buf);
}
}  // namespace

void WeatherActivity::onEnter() {
  Activity::onEnter();
  timezones::applyToClock();
  WEATHER_STORE.loadConfig();
  WEATHER_STORE.loadCache();
  mode_ = ViewMode::DAILY;
  hourOffset_ = 0;
  requestUpdate();
}

void WeatherActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mode_ == ViewMode::HOURLY) {
      mode_ = ViewMode::DAILY;
      requestUpdate();
    } else {
      onGoHome();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    mode_ = (mode_ == ViewMode::DAILY) ? ViewMode::HOURLY : ViewMode::DAILY;
    hourOffset_ = 0;
    requestUpdate();
    return;
  }

  if (mode_ == ViewMode::HOURLY) {
    const int total = static_cast<int>(WEATHER_STORE.data().hourly.size());
    buttonNavigator_.onNext([this, total] {
      if (hourOffset_ + kHoursPerPage < total) {
        hourOffset_ += kHoursPerPage;
        requestUpdate();
      }
    });
    buttonNavigator_.onPrevious([this] {
      if (hourOffset_ >= kHoursPerPage) {
        hourOffset_ -= kHoursPerPage;
        requestUpdate();
      }
    });
  }
}

void WeatherActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& data = WEATHER_STORE.data();
  if (!data.valid) {
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int pageW = renderer.getScreenWidth();
    const int pageH = renderer.getScreenHeight();
    GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight},
                   WEATHER_STORE.config().city.c_str());
    renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - 20, "No weather data cached", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 + 16, "Run Sync Now from the Launcher", true);
    const auto labels = mappedInput.mapLabels("Home", "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  if (mode_ == ViewMode::HOURLY) {
    renderHourly();
  } else {
    renderDaily();
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void WeatherActivity::renderDaily() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const auto& cfg = WEATHER_STORE.config();
  const auto& data = WEATHER_STORE.data();
  const char* unit = cfg.fahrenheit ? "F" : "C";
  const char* windUnit = cfg.fahrenheit ? "mph" : "km/h";

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, cfg.city.c_str());

  const int pad = 18;
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);
  const int line12 = renderer.getLineHeight(UI_12_FONT_ID);
  int y = metrics.topPadding + metrics.headerHeight + 18;

  // Current conditions summary box
  const int boxH = 120;
  renderer.drawRect(pad, y, pageW - pad * 2, boxH, true);
  renderer.drawRect(pad + 1, y + 1, pageW - pad * 2 - 2, boxH - 2, true);

  char curBuf[64];
  std::snprintf(curBuf, sizeof(curBuf), "Now: %.0f°%s  %s", data.currentTemp, unit,
                WeatherStore::weatherCodeText(data.currentCode));
  renderer.drawText(UI_12_FONT_ID, pad + 16, y + 18, curBuf, true, EpdFontFamily::BOLD);

  char detailBuf[80];
  std::snprintf(detailBuf, sizeof(detailBuf), "Humidity: %d%%    Wind: %.0f %s", data.currentHumidity,
                data.currentWind, windUnit);
  renderer.drawText(UI_10_FONT_ID, pad + 16, y + 18 + line12 + 10, detailBuf, true);

  renderer.drawText(SMALL_FONT_ID, pad + 16, y + boxH - 28, formatUpdated(data.fetchedAt).c_str(), true);

  y += boxH + 22;
  renderer.drawText(UI_12_FONT_ID, pad, y, "7-Day Forecast", true, EpdFontFamily::BOLD);
  y += line12 + 10;
  renderer.drawLine(pad, y, pageW - pad, y, true);
  y += 10;

  const int maxY = pageH - metrics.buttonHintsHeight - 10;
  const int rowH = std::max(54, (maxY - y) / std::max(1, static_cast<int>(data.daily.size())));
  for (size_t i = 0; i < data.daily.size(); ++i) {
    const auto& d = data.daily[i];
    const int ry = y + static_cast<int>(i) * rowH;
    const std::string shortDate = (d.date.size() >= 10) ? d.date.substr(5) : d.date;

    char rowLeft[64];
    std::snprintf(rowLeft, sizeof(rowLeft), "%s  %s", shortDate.c_str(), WeatherStore::weatherCodeText(d.weatherCode));
    renderer.drawText(UI_10_FONT_ID, pad + 4, ry + 8, rowLeft, true, EpdFontFamily::BOLD);

    char rowRight[64];
    std::snprintf(rowRight, sizeof(rowRight), "%.0f / %.0f°%s  %d%%", d.tempMax, d.tempMin, unit, d.precipProb);
    const int rw = renderer.getTextWidth(UI_10_FONT_ID, rowRight);
    renderer.drawText(UI_10_FONT_ID, pageW - pad - 4 - rw, ry + 8, rowRight, true);

    renderer.drawLine(pad, ry + rowH - 6, pageW - pad, ry + rowH - 6, true);
  }

  const auto labels = mappedInput.mapLabels("Home", "72h Hourly", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void WeatherActivity::renderHourly() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const auto& cfg = WEATHER_STORE.config();
  const auto& data = WEATHER_STORE.data();
  const char* unit = cfg.fahrenheit ? "F" : "C";

  char headerBuf[64];
  std::snprintf(headerBuf, sizeof(headerBuf), "%s  (%d-%d/%zu h)", cfg.city.c_str(), hourOffset_ + 1,
                std::min(hourOffset_ + kHoursPerPage, static_cast<int>(data.hourly.size())), data.hourly.size());
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, headerBuf);

  const int pad = 18;
  int y = metrics.topPadding + metrics.headerHeight + 14;
  const int maxY = pageH - metrics.buttonHintsHeight - 10;
  const int rowH = std::max(44, (maxY - y) / kHoursPerPage);

  for (int i = 0; i < kHoursPerPage && (hourOffset_ + i) < static_cast<int>(data.hourly.size()); ++i) {
    const auto& h = data.hourly[hourOffset_ + i];
    const int ry = y + i * rowH;

    // Format "MM-DD HH:00"
    std::string label = h.time;
    if (h.time.size() >= 16) {
      label = h.time.substr(5, 5) + " " + h.time.substr(11, 5);
    }

    char left[64];
    std::snprintf(left, sizeof(left), "%s   %s", label.c_str(), WeatherStore::weatherCodeText(h.weatherCode));
    renderer.drawText(UI_10_FONT_ID, pad, ry + 8, left, true, (i == 0) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);

    char right[40];
    std::snprintf(right, sizeof(right), "%.0f°%s  %d%%", h.temp, unit, h.precipProb);
    const int rw = renderer.getTextWidth(UI_10_FONT_ID, right);
    renderer.drawText(UI_10_FONT_ID, pageW - pad - rw, ry + 8, right, true);

    renderer.drawLine(pad, ry + rowH - 4, pageW - pad, ry + rowH - 4, true);
  }

  const auto labels = mappedInput.mapLabels("7-Day", "7-Day", "Prev 12h", "Next 12h");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
