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

void fillCircle(const GfxRenderer& renderer, int cx, int cy, int r, bool state = true) {
  if (r <= 0) return;
  for (int dy = -r; dy <= r; ++dy) {
    int dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r) ++dx;
    renderer.fillRect(cx - dx, cy + dy, dx * 2 + 1, 1, state);
  }
}

void drawSun(const GfxRenderer& renderer, int cx, int cy, int r, bool rays) {
  fillCircle(renderer, cx, cy, r, true);
  if (!rays) return;
  const int inner = r + 3;
  const int outer = r + std::max(5, r / 2 + 3);
  const int diagIn = (inner * 7) / 10;
  const int diagOut = (outer * 7) / 10;
  // N, S, E, W
  renderer.drawLine(cx, cy - inner, cx, cy - outer, 2, true);
  renderer.drawLine(cx, cy + inner, cx, cy + outer, 2, true);
  renderer.drawLine(cx - inner, cy, cx - outer, cy, 2, true);
  renderer.drawLine(cx + inner, cy, cx + outer, cy, 2, true);
  // Diagonals
  renderer.drawLine(cx - diagIn, cy - diagIn, cx - diagOut, cy - diagOut, 2, true);
  renderer.drawLine(cx + diagIn, cy - diagIn, cx + diagOut, cy - diagOut, 2, true);
  renderer.drawLine(cx - diagIn, cy + diagIn, cx - diagOut, cy + diagOut, 2, true);
  renderer.drawLine(cx + diagIn, cy + diagIn, cx + diagOut, cy + diagOut, 2, true);
}

void drawCloud(const GfxRenderer& renderer, int x, int y, int w, int h) {
  const int baseH = std::max(4, h / 2);
  const int baseY = y + h - baseH;
  const int rLeft = std::max(3, (h * 2) / 5);
  const int rMid = std::max(4, (h * 11) / 20);
  const int rRight = std::max(3, (h * 7) / 20);

  // Outer silhouette in black
  fillCircle(renderer, x + rLeft, baseY + 1, rLeft, true);
  fillCircle(renderer, x + (w * 9) / 20, y + rMid, rMid, true);
  fillCircle(renderer, x + w - rRight, baseY + 2, rRight, true);
  renderer.fillRect(x + rLeft, baseY, w - rLeft - rRight, baseH, true);

  // Hollow interior slightly for a lighter e-paper look
  const int t = (w >= 32) ? 2 : 1;
  if (rLeft > t + 1 && rMid > t + 1 && baseH > t * 2) {
    fillCircle(renderer, x + rLeft, baseY + 1, rLeft - t, false);
    fillCircle(renderer, x + (w * 9) / 20, y + rMid, rMid - t, false);
    fillCircle(renderer, x + w - rRight, baseY + 2, rRight - t, false);
    renderer.fillRect(x + rLeft, baseY + t, w - rLeft - rRight, baseH - t * 2, false);
  }
}

void drawWeatherIcon(const GfxRenderer& renderer, int x, int y, int size, int code) {
  const int cx = x + size / 2;
  const int cy = y + size / 2;

  if (code == 0 || code == 1) {
    // Clear / Mainly Clear
    drawSun(renderer, cx, cy, std::max(4, size / 5), true);
    return;
  }

  if (code == 2) {
    // Partly Cloudy: sun upper-right, cloud lower-left
    drawSun(renderer, x + (size * 2) / 3, y + size / 3, std::max(3, size / 7), true);
    drawCloud(renderer, x + 1, y + (size * 2) / 5, (size * 4) / 5, (size * 11) / 20);
    return;
  }

  if (code == 3) {
    // Overcast
    drawCloud(renderer, x + 1, y + size / 4, size - 2, (size * 11) / 20);
    return;
  }

  if (code == 45 || code == 48) {
    // Fog: 3 horizontal bars
    const int lineW = (size >= 36) ? 3 : 2;
    const int y1 = y + (size * 3) / 10;
    const int y2 = y + size / 2;
    const int y3 = y + (size * 7) / 10;
    renderer.fillRect(x + 2, y1, size - 8, lineW, true);
    renderer.fillRect(x + 6, y2, size - 8, lineW, true);
    renderer.fillRect(x + 2, y3, size - 10, lineW, true);
    return;
  }

  // Precipitation / storm icons: cloud in upper portion
  const int cloudH = (size * 11) / 24;
  drawCloud(renderer, x + 2, y + 1, size - 4, cloudH);
  const int dropTop = y + cloudH + 3;
  const int dropBot = y + size - 2;

  if (code >= 51 && code <= 57) {
    // Drizzle: 2 short slanted drops
    renderer.drawLine(cx - size / 6, dropTop, cx - size / 4, std::min(dropBot, dropTop + size / 5), 2, true);
    renderer.drawLine(cx + size / 6, dropTop + 2, cx + size / 12, std::min(dropBot, dropTop + size / 5 + 2), 2, true);
  } else if ((code >= 61 && code <= 65) || (code >= 80 && code <= 82)) {
    // Rain / Showers: 3 diagonal drops
    const int step = std::max(5, size / 4);
    for (int i = -1; i <= 1; ++i) {
      const int dx = cx + i * step;
      renderer.drawLine(dx + 1, dropTop, dx - 2, dropBot, 2, true);
    }
  } else if (code == 66 || code == 67) {
    // Freezing rain: drop + ice dot
    renderer.drawLine(cx - size / 5, dropTop, cx - size / 4, dropBot, 2, true);
    fillCircle(renderer, cx + size / 5, (dropTop + dropBot) / 2, std::max(2, size / 12), true);
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
    // Snow: 3 small snowflakes/plus marks
    const int step = std::max(6, size / 4);
    const int sy = (dropTop + dropBot) / 2;
    const int r = std::max(2, size / 12);
    for (int i = -1; i <= 1; ++i) {
      const int sx = cx + i * step;
      const int oy = (i == 0) ? sy + 2 : sy - 1;
      renderer.drawLine(sx - r, oy, sx + r, oy, 1, true);
      renderer.drawLine(sx, oy - r, sx, oy + r, 1, true);
    }
  } else if (code >= 95) {
    // Thunderstorm: zigzag lightning bolt
    const int midY = (dropTop + dropBot) / 2;
    renderer.drawLine(cx + 2, dropTop - 1, cx - 3, midY + 1, 2, true);
    renderer.drawLine(cx - 3, midY + 1, cx + 2, midY + 1, 2, true);
    renderer.drawLine(cx + 2, midY + 1, cx - 3, dropBot, 2, true);
  } else {
    renderer.drawLine(cx, dropTop, cx - 2, dropBot, 2, true);
  }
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

  drawWeatherIcon(renderer, pageW - pad - 18 - 54, y + (boxH - 54) / 2, 54, data.currentCode);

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
  const int dailyIconSize = 30;
  for (size_t i = 0; i < data.daily.size(); ++i) {
    const auto& d = data.daily[i];
    const int ry = y + static_cast<int>(i) * rowH;
    const std::string shortDate = (d.date.size() >= 10) ? d.date.substr(5) : d.date;

    drawWeatherIcon(renderer, pad + 2, ry + (rowH - 6 - dailyIconSize) / 2, dailyIconSize, d.weatherCode);

    char rowLeft[64];
    std::snprintf(rowLeft, sizeof(rowLeft), "%s  %s", shortDate.c_str(), WeatherStore::weatherCodeText(d.weatherCode));
    renderer.drawText(UI_10_FONT_ID, pad + 2 + dailyIconSize + 10, ry + 8, rowLeft, true, EpdFontFamily::BOLD);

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
  const int hourlyIconSize = 24;

  for (int i = 0; i < kHoursPerPage && (hourOffset_ + i) < static_cast<int>(data.hourly.size()); ++i) {
    const auto& h = data.hourly[hourOffset_ + i];
    const int ry = y + i * rowH;

    // Format "MM-DD HH:00"
    std::string label = h.time;
    if (h.time.size() >= 16) {
      label = h.time.substr(5, 5) + " " + h.time.substr(11, 5);
    }

    drawWeatherIcon(renderer, pad, ry + (rowH - 4 - hourlyIconSize) / 2, hourlyIconSize, h.weatherCode);

    char left[64];
    std::snprintf(left, sizeof(left), "%s  %s", label.c_str(), WeatherStore::weatherCodeText(h.weatherCode));
    renderer.drawText(UI_10_FONT_ID, pad + hourlyIconSize + 10, ry + 8, left, true,
                      (i == 0) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);

    char right[40];
    std::snprintf(right, sizeof(right), "%.0f°%s  %d%%", h.temp, unit, h.precipProb);
    const int rw = renderer.getTextWidth(UI_10_FONT_ID, right);
    renderer.drawText(UI_10_FONT_ID, pageW - pad - rw, ry + 8, right, true);

    renderer.drawLine(pad, ry + rowH - 4, pageW - pad, ry + rowH - 4, true);
  }

  const auto labels = mappedInput.mapLabels("7-Day", "7-Day", "Prev 12h", "Next 12h");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
