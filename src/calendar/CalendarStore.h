#pragma once

#include <string>
#include <vector>

#include "calendar/LunarCalendar.h"

struct CalendarEvent {
  std::string title;
  int year = 0;         // 0 if yearly repeating
  int month = 0;        // 1..12
  int day = 0;          // 1..31
  bool isLunar = false;
  bool isLeap = false;  // only used for lunar dates
};

class CalendarStore {
 public:
  static constexpr const char* EVENTS_PATH = "/config/calendar.json";
  static constexpr const char* LEGACY_EVENTS_PATH = "/.crosspoint/calendar.json";

  // Ensure /config/calendar.json exists (migrating from /.crosspoint/ or writing sample template).
  bool ensureConfigFile();
  bool load();
  std::vector<std::string> eventsForDate(int year, int month, int day, const lunar::LunarDate& lunar) const;
  bool hasEventOnDate(int year, int month, int day, const lunar::LunarDate& lunar) const;
  const std::string& lastError() const { return lastError_; }

 private:
  bool writeSampleFile();

  std::vector<CalendarEvent> events_;
  std::string lastError_;
};

extern CalendarStore CALENDAR_STORE;
