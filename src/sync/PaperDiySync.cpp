#include "PaperDiySync.h"

#include <HalClock.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_sntp.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "WifiCredentialStore.h"
#include "network/HttpDownloader.h"
#include "news/NewsStore.h"
#include "news/RssParser.h"
#include "util/Timezones.h"
#include "weather/WeatherStore.h"

namespace paperdiy_sync {
namespace {

constexpr const char* SYNC_STATE_PATH = "/.crosspoint/sync_state.txt";
constexpr size_t MAX_WEATHER_BYTES = 128 * 1024;
constexpr size_t MAX_RSS_BYTES = 192 * 1024;

std::string todayYmd() {
  const time_t now = std::time(nullptr);
  if (now < 1700000000) return "";
  struct tm tmLocal {};
  localtime_r(&now, &tmLocal);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday);
  return std::string(buf);
}

bool tryConnectCred(const WifiCredential& cred, unsigned long timeoutMs) {
  if (cred.ssid.empty()) return false;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  delay(50);
  if (cred.password.empty()) {
    WiFi.begin(cred.ssid.c_str());
  } else {
    WiFi.begin(cred.ssid.c_str(), cred.password.c_str());
  }
  const unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    delay(150);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool fetchToString(const std::string& url, std::string& out, size_t maxBytes) {
  out.clear();
  bool overflow = false;
  const bool ok = HttpDownloader::fetchUrl(url, [&](const uint8_t* data, size_t len) -> bool {
    if (out.size() + len > maxBytes) {
      overflow = true;
      return false;
    }
    out.append(reinterpret_cast<const char*>(data), len);
    return true;
  });
  return ok && !overflow && !out.empty();
}

// PaperDIY has no hardware RTC, so HalClock::syncFromNTP() returns false immediately.
// Sync the ESP32 system clock directly via SNTP instead.
bool syncSystemClockNtp(int maxWaitMs = 6000) {
  if (WiFi.status() != WL_CONNECTED) return false;
  configTzTime("UTC0", "pool.ntp.org", "time.nist.gov", "time.google.com");
  const unsigned long start = millis();
  while ((millis() - start) < static_cast<unsigned long>(maxWaitMs)) {
    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED || std::time(nullptr) >= 1700000000) {
      timezones::applyToClock();
      return true;
    }
    delay(100);
  }
  timezones::applyToClock();
  return std::time(nullptr) >= 1700000000;
}

}  // namespace

LastSyncState loadLastSyncState() {
  LastSyncState st;
  HalFile file = Storage.open(SYNC_STATE_PATH, O_RDONLY);
  if (!file) return st;
  char buf[96] = {};
  const int n = file.read(buf, sizeof(buf) - 1);
  file.close();
  if (n <= 0) return st;
  std::string s(buf, static_cast<size_t>(n));
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
    s.pop_back();
  }
  const size_t p1 = s.find('|');
  if (p1 == std::string::npos) {
    // Legacy format: just YYYY-MM-DD
    st.ymd = s;
    return st;
  }
  st.ymd = s.substr(0, p1);
  const size_t p2 = s.find('|', p1 + 1);
  if (p2 == std::string::npos) {
    st.timestamp = s.substr(p1 + 1);
    return st;
  }
  st.timestamp = s.substr(p1 + 1, p2 - p1 - 1);
  const std::string status = s.substr(p2 + 1);
  st.hasStatus = true;
  st.ok = (status == "OK");
  return st;
}

void saveLastSyncState(const std::string& ymd, const std::string& timestamp, bool ok) {
  Storage.mkdir("/.crosspoint");
  HalFile file = Storage.open(SYNC_STATE_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return;
  const std::string line = ymd + "|" + timestamp + "|" + (ok ? "OK" : "ERR");
  file.write(line.data(), line.size());
  file.close();
}

std::string loadLastSyncDate() { return loadLastSyncState().ymd; }

void saveLastSyncDate(const std::string& ymd) {
  if (ymd.empty()) return;
  saveLastSyncState(ymd, "", true);
}

bool connectSavedWifi(unsigned long timeoutMs, std::string& outSsid) {
  outSsid.clear();
  WIFI_STORE.loadFromFile();
  const size_t count = WIFI_STORE.getCredentialCount();
  if (count == 0) return false;

  const unsigned long start = millis();
  const std::string last = WIFI_STORE.getLastConnectedSsid();
  if (!last.empty()) {
    const auto cred = WIFI_STORE.findCredential(last);
    if (cred && tryConnectCred(*cred, std::min<unsigned long>(timeoutMs, 8000))) {
      outSsid = cred->ssid;
      return true;
    }
  }

  for (size_t i = 0; i < count; ++i) {
    const unsigned long elapsed = millis() - start;
    if (elapsed >= timeoutMs) break;
    const auto cred = WIFI_STORE.getCredentialAt(i);
    if (!cred || cred->ssid == last) continue;
    const unsigned long rem = timeoutMs - elapsed;
    if (tryConnectCred(*cred, std::min<unsigned long>(rem, 6000))) {
      outSsid = cred->ssid;
      WIFI_STORE.setLastConnectedSsid(cred->ssid);
      return true;
    }
  }
  return false;
}

void disconnectWifi() {
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    delay(20);
    WiFi.mode(WIFI_OFF);
  }
}

bool syncDateOnBootIfNeeded() {
  if (std::time(nullptr) >= 1700000000) return false;
  WIFI_STORE.loadFromFile();
  if (WIFI_STORE.getCredentialCount() == 0) return false;

  LOG_INF("SYNC", "Clock unset on boot; attempting quick Wi-Fi NTP sync");
  std::string ssid;
  if (!connectSavedWifi(6000, ssid)) {
    disconnectWifi();
    return false;
  }
  timezones::applyToClock();
  const bool ok = syncSystemClockNtp();
  if (ok) {
    timezones::applyToClock();
  }
  disconnectWifi();
  return ok;
}

SyncReport runFullSync(const ProgressCallback& onProgress) {
  SyncReport report;
  const auto emit = [&](const std::string& s) {
    if (onProgress) onProgress(s);
  };

  WEATHER_STORE.loadConfig();
  NEWS_STORE.loadConfig();

  emit("Connecting to saved Wi-Fi...");
  std::string ssid;
  if (!connectSavedWifi(12000, ssid)) {
    disconnectWifi();
    report.message = "Wi-Fi failed. Check /.crosspoint/wifi.json";
    return report;
  }
  report.wifiOk = true;

  // 1. NTP Date / Time sync
  emit("Syncing date & time...");
  timezones::applyToClock();
  report.timeOk = syncSystemClockNtp();
  if (report.timeOk) {
    timezones::applyToClock();
  }
  const int64_t nowEpoch = static_cast<int64_t>(std::time(nullptr));

  // 2. Weather (Open-Meteo, 7-day + 72-hour)
  emit("Fetching weather...");
  std::string weatherJson;
  if (fetchToString(WEATHER_STORE.buildOpenMeteoUrl(), weatherJson, MAX_WEATHER_BYTES)) {
    report.weatherOk = WEATHER_STORE.saveCache(weatherJson, nowEpoch);
  }

  // 3. News rotation (today -> archive, prune archive > archiveDays)
  emit("Archiving old news...");
  NEWS_STORE.rotateAndPruneArchive(nowEpoch);
  auto existingHashes = NEWS_STORE.collectExistingHashes();

  // 4. Fetch enabled RSS feeds
  const auto& sources = NEWS_STORE.sources();
  const int maxPerFeed = NEWS_STORE.maxItemsPerFeed();
  for (const auto& src : sources) {
    if (!src.enabled) continue;
    ++report.newsFeedsTotal;
    emit("Fetching " + src.name + "...");
    std::string xml;
    if (!fetchToString(src.url, xml, MAX_RSS_BYTES)) continue;
    const auto items = rss::parseFeed(xml, static_cast<size_t>(maxPerFeed));
    if (items.empty()) continue;
    ++report.newsFeedsOk;
    for (size_t i = 0; i < items.size(); ++i) {
      bool skipped = false;
      if (NEWS_STORE.writeTodayArticle(src, items[i], nowEpoch, existingHashes, &skipped)) {
        ++report.articlesSaved;
      } else if (skipped) {
        ++report.articlesSkipped;
      }
    }
  }

  disconnectWifi();

  const std::string ymd = todayYmd();
  std::string ts;
  {
    const time_t nowT = std::time(nullptr);
    if (nowT >= 1700000000) {
      struct tm tmLocal {};
      localtime_r(&nowT, &tmLocal);
      char tsBuf[24];
      std::snprintf(tsBuf, sizeof(tsBuf), "%02d-%02d %02d:%02d", tmLocal.tm_mon + 1, tmLocal.tm_mday,
                    tmLocal.tm_hour, tmLocal.tm_min);
      ts = tsBuf;
    }
  }
  if (!ymd.empty() || !ts.empty()) {
    saveLastSyncState(ymd, ts, report.allOk());
  }

  char msg[160];
  std::snprintf(msg, sizeof(msg), "Time:%s  Weather:%s  News:%d/%d (%d new, %d dup)", report.timeOk ? "OK" : "ERR",
                report.weatherOk ? "OK" : "ERR", report.newsFeedsOk, report.newsFeedsTotal, report.articlesSaved,
                report.articlesSkipped);
  report.message = msg;
  return report;
}

bool shouldAutoSyncNow() {
  NEWS_STORE.loadConfig();
  if (!NEWS_STORE.autoSyncOnUsb()) return false;
  if (!powerManager.getBatteryStatus().externalPower) return false;

  const time_t now = std::time(nullptr);
  if (now < 1700000000) return false;

  timezones::applyToClock();
  struct tm tmLocal {};
  localtime_r(&now, &tmLocal);

  const int nowMin = tmLocal.tm_hour * 60 + tmLocal.tm_min;
  const int targetMin = NEWS_STORE.autoSyncHour() * 60 + NEWS_STORE.autoSyncMinute();
  if (nowMin < targetMin) return false;

  char ymdBuf[16];
  std::snprintf(ymdBuf, sizeof(ymdBuf), "%04d-%02d-%02d", tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday);
  return loadLastSyncDate() != ymdBuf;
}

}  // namespace paperdiy_sync
