#include "CalendarStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstdio>
#include <cstring>

CalendarStore CALENDAR_STORE;

namespace {
constexpr const char* kSampleCalendarJson =
    "{\n"
    "  \"events\": [\n"
    "    { \"title\": \"New Year's Day\", \"date\": \"01-01\", \"calendar\": \"solar\", \"repeat\": \"yearly\" },\n"
    "    { \"title\": \"Independence Day\", \"date\": \"07-04\", \"calendar\": \"solar\", \"repeat\": \"yearly\" },\n"
    "    { \"title\": \"Christmas\", \"date\": \"12-25\", \"calendar\": \"solar\", \"repeat\": \"yearly\" },\n"
    "    { \"title\": \"農曆春節\", \"date\": \"01-01\", \"calendar\": \"lunar\", \"repeat\": \"yearly\" },\n"
    "    { \"title\": \"中秋節\", \"date\": \"08-15\", \"calendar\": \"lunar\", \"repeat\": \"yearly\" }\n"
    "  ]\n"
    "}\n";

bool parseDate(const char* str, int& year, int& month, int& day) {
  year = 0;
  month = 0;
  day = 0;
  if (!str) return false;
  if (std::sscanf(str, "%d-%d-%d", &year, &month, &day) == 3) {
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
  }
  year = 0;
  if (std::sscanf(str, "%d-%d", &month, &day) == 2) {
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
  }
  return false;
}
bool migrateLegacyFile(const char* srcPath, const char* dstPath) {
  if (Storage.exists(dstPath) || !Storage.exists(srcPath)) return false;
  Storage.mkdir("/config");
  HalFile src = Storage.open(srcPath, O_RDONLY);
  if (!src) return false;
  const size_t size = src.fileSize();
  if (size == 0 || size > 64 * 1024) {
    src.close();
    return false;
  }
  std::string content(size, '\0');
  const int n = src.read(content.data(), size);
  src.close();
  if (n <= 0) return false;
  content.resize(static_cast<size_t>(n));
  HalFile dst = Storage.open(dstPath, O_WRONLY | O_CREAT | O_TRUNC);
  if (!dst) return false;
  const bool ok = dst.write(content.data(), content.size()) == content.size();
  dst.close();
  return ok;
}
}  // namespace

bool CalendarStore::writeSampleFile() {
  Storage.mkdir("/config");
  HalFile file = Storage.open(EVENTS_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) {
    LOG_ERR("CAL", "Failed to create sample %s", EVENTS_PATH);
    return false;
  }
  const size_t len = std::strlen(kSampleCalendarJson);
  const bool ok = file.write(kSampleCalendarJson, len) == len;
  file.close();
  return ok;
}

bool CalendarStore::ensureConfigFile() {
  Storage.mkdir("/config");
  if (Storage.exists(EVENTS_PATH)) return true;
  if (migrateLegacyFile(LEGACY_EVENTS_PATH, EVENTS_PATH)) return true;
  return writeSampleFile();
}

bool CalendarStore::load() {
  events_.clear();
  lastError_.clear();

  ensureConfigFile();

  HalFile file = Storage.open(EVENTS_PATH, O_RDONLY);
  if (!file) {
    lastError_ = "Cannot open /config/calendar.json";
    return false;
  }

  const size_t size = file.fileSize();
  if (size == 0 || size > 64 * 1024) {
    file.close();
    lastError_ = "calendar.json is empty or too large";
    return false;
  }

  std::string content;
  content.resize(size);
  const int bytesRead = file.read(content.data(), size);
  file.close();
  if (bytesRead <= 0) {
    lastError_ = "Failed to read calendar.json";
    return false;
  }
  content.resize(static_cast<size_t>(bytesRead));

  // Strip UTF-8 BOM (often added by Windows Notepad / editors).
  if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
      static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF) {
    content.erase(0, 3);
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, content);
  if (err) {
    lastError_ = std::string("calendar.json error: ") + err.c_str();
    LOG_ERR("CAL", "Failed to parse %s: %s", EVENTS_PATH, err.c_str());
    return false;
  }

  JsonArray arr = doc["events"].as<JsonArray>();
  if (arr.isNull()) {
    lastError_ = "Missing \"events\" array";
    return false;
  }

  for (JsonVariant v : arr) {
    const char* title = v["title"] | "";
    const char* dateStr = v["date"] | "";
    const char* calStr = v["calendar"] | "solar";
    const char* repStr = v["repeat"] | "none";
    if (title[0] == '\0' || dateStr[0] == '\0') continue;

    CalendarEvent ev;
    if (!parseDate(dateStr, ev.year, ev.month, ev.day)) continue;
    ev.title = title;
    ev.isLunar = (std::strcmp(calStr, "lunar") == 0);
    ev.isLeap = v["leap"] | false;
    if (std::strcmp(repStr, "yearly") == 0) {
      ev.year = 0;
    }
    events_.push_back(std::move(ev));
  }

  LOG_INF("CAL", "Loaded %zu calendar events", events_.size());
  return true;
}

std::vector<std::string> CalendarStore::eventsForDate(int year, int month, int day,
                                                      const lunar::LunarDate& lunar) const {
  std::vector<std::string> out;
  for (const auto& ev : events_) {
    if (ev.isLunar) {
      if (!lunar.valid) continue;
      if (ev.isLeap != lunar.isLeap) continue;
      if (ev.year != 0 && ev.year != lunar.year) continue;
      if (ev.month == lunar.month && ev.day == lunar.day) {
        out.push_back(ev.title);
      }
    } else {
      if (ev.year != 0 && ev.year != year) continue;
      if (ev.month == month && ev.day == day) {
        out.push_back(ev.title);
      }
    }
  }
  return out;
}

bool CalendarStore::hasEventOnDate(int year, int month, int day, const lunar::LunarDate& lunar) const {
  for (const auto& ev : events_) {
    if (ev.isLunar) {
      if (lunar.valid && ev.isLeap == lunar.isLeap && (ev.year == 0 || ev.year == lunar.year) &&
          ev.month == lunar.month && ev.day == lunar.day) {
        return true;
      }
    } else {
      if ((ev.year == 0 || ev.year == year) && ev.month == month && ev.day == day) {
        return true;
      }
    }
  }
  return false;
}
