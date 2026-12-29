#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct WeatherConfig {
  std::string city = "New York, NY";
  double lat = 40.7128;
  double lon = -74.0060;
  bool fahrenheit = true;
};

struct DailyForecast {
  std::string date;  // YYYY-MM-DD
  int weatherCode = 0;
  float tempMax = 0;
  float tempMin = 0;
  int precipProb = 0;
};

struct HourlyForecast {
  std::string time;  // YYYY-MM-DDTHH:MM
  int weatherCode = 0;
  float temp = 0;
  int precipProb = 0;
};

struct WeatherData {
  bool valid = false;
  int64_t fetchedAt = 0;
  float currentTemp = 0;
  int currentCode = 0;
  int currentHumidity = 0;
  float currentWind = 0;
  std::vector<DailyForecast> daily;    // up to 7 days
  std::vector<HourlyForecast> hourly;  // up to 72 hours (3 days)
};

class WeatherStore {
 public:
  static constexpr const char* CONFIG_PATH = "/config/weather.json";
  static constexpr const char* LEGACY_CONFIG_PATH = "/.crosspoint/weather.json";
  static constexpr const char* CACHE_PATH = "/.crosspoint/weather_cache.json";

  // Ensure /config/weather.json exists (migrating from /.crosspoint/ or writing sample template).
  bool ensureConfigFile();
  bool loadConfig();
  bool loadCache();
  bool parseOpenMeteoJson(const std::string& json, int64_t fetchedAt);
  bool saveCache(const std::string& rawJson, int64_t fetchedAt);
  std::string buildOpenMeteoUrl() const;

  static const char* weatherCodeText(int code);

  const WeatherConfig& config() const { return config_; }
  const WeatherData& data() const { return data_; }
  const std::string& lastError() const { return lastError_; }

 private:
  bool writeSampleConfig();

  WeatherConfig config_;
  WeatherData data_;
  std::string lastError_;
};

extern WeatherStore WEATHER_STORE;
