#include "WeatherStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

WeatherStore WEATHER_STORE;

namespace {
constexpr const char* kSampleWeatherConfig =
    "{\n"
    "  \"city\": \"New York, NY\",\n"
    "  \"lat\": 40.7128,\n"
    "  \"lon\": -74.0060,\n"
    "  \"unit\": \"F\"\n"
    "}\n";
}  // namespace

const char* WeatherStore::weatherCodeText(int code) {
  if (code == 0) return "Clear";
  if (code == 1) return "Mainly Clear";
  if (code == 2) return "Partly Cloudy";
  if (code == 3) return "Overcast";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if (code >= 61 && code <= 65) return "Rain";
  if (code == 66 || code == 67) return "Freezing Rain";
  if (code >= 71 && code <= 77) return "Snow";
  if (code >= 80 && code <= 82) return "Showers";
  if (code == 85 || code == 86) return "Snow Showers";
  if (code >= 95) return "Thunderstorm";
  return "Unknown";
}

static bool migrateLegacyFile(const char* srcPath, const char* dstPath) {
  if (Storage.exists(dstPath) || !Storage.exists(srcPath)) return false;
  Storage.mkdir("/config");
  HalFile src = Storage.open(srcPath, O_RDONLY);
  if (!src) return false;
  const size_t size = src.fileSize();
  if (size == 0 || size > 16 * 1024) {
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

bool WeatherStore::writeSampleConfig() {
  Storage.mkdir("/config");
  HalFile file = Storage.open(CONFIG_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const size_t len = std::strlen(kSampleWeatherConfig);
  const bool ok = file.write(kSampleWeatherConfig, len) == len;
  file.close();
  return ok;
}

bool WeatherStore::ensureConfigFile() {
  Storage.mkdir("/config");
  if (Storage.exists(CONFIG_PATH)) return true;
  if (migrateLegacyFile(LEGACY_CONFIG_PATH, CONFIG_PATH)) return true;
  return writeSampleConfig();
}

bool WeatherStore::loadConfig() {
  ensureConfigFile();
  HalFile file = Storage.open(CONFIG_PATH, O_RDONLY);
  if (!file) {
    lastError_ = "Cannot open /config/weather.json";
    return false;
  }
  const size_t size = file.fileSize();
  if (size == 0 || size > 16 * 1024) {
    file.close();
    return false;
  }
  std::string content(size, '\0');
  const int n = file.read(content.data(), size);
  file.close();
  if (n <= 0) return false;
  content.resize(static_cast<size_t>(n));

  JsonDocument doc;
  if (deserializeJson(doc, content)) return false;

  const char* city = doc["city"] | "New York, NY";
  config_.city = city;
  config_.lat = doc["lat"] | 40.7128;
  config_.lon = doc["lon"] | -74.0060;
  const char* unit = doc["unit"] | "F";
  config_.fahrenheit = (unit[0] != 'C' && unit[0] != 'c');
  return true;
}

std::string WeatherStore::buildOpenMeteoUrl() const {
  char buf[384];
  std::snprintf(buf, sizeof(buf),
                "https://api.open-meteo.com/v1/forecast"
                "?latitude=%.4f&longitude=%.4f"
                "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
                "&hourly=temperature_2m,precipitation_probability,weather_code"
                "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
                "&temperature_unit=%s&wind_speed_unit=%s"
                "&timezone=auto&forecast_days=7",
                config_.lat, config_.lon, config_.fahrenheit ? "fahrenheit" : "celsius",
                config_.fahrenheit ? "mph" : "kmh");
  return std::string(buf);
}

bool WeatherStore::saveCache(const std::string& rawJson, int64_t fetchedAt) {
  if (!parseOpenMeteoJson(rawJson, fetchedAt)) {
    return false;
  }
  Storage.mkdir("/.crosspoint");
  HalFile file = Storage.open(CACHE_PATH, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) {
    lastError_ = "Failed to save weather cache";
    return false;
  }
  char header[64];
  const int hlen = std::snprintf(header, sizeof(header), "%lld\n", static_cast<long long>(fetchedAt));
  file.write(header, static_cast<size_t>(hlen));
  const size_t written = file.write(rawJson.data(), rawJson.size());
  file.close();
  return written == rawJson.size();
}

bool WeatherStore::loadCache() {
  data_ = WeatherData{};
  lastError_.clear();

  HalFile file = Storage.open(CACHE_PATH, O_RDONLY);
  if (!file) {
    lastError_ = "No cached weather. Tap Sync Now.";
    return false;
  }
  const size_t size = file.fileSize();
  if (size == 0 || size > 128 * 1024) {
    file.close();
    lastError_ = "Weather cache invalid";
    return false;
  }
  std::string content(size, '\0');
  const int n = file.read(content.data(), size);
  file.close();
  if (n <= 0) {
    lastError_ = "Failed to read weather cache";
    return false;
  }
  content.resize(static_cast<size_t>(n));

  int64_t fetchedAt = 0;
  size_t jsonStart = 0;
  const size_t nl = content.find('\n');
  if (nl != std::string::npos && content[0] != '{') {
    fetchedAt = std::strtoll(content.substr(0, nl).c_str(), nullptr, 10);
    jsonStart = nl + 1;
  }
  return parseOpenMeteoJson(content.substr(jsonStart), fetchedAt);
}

bool WeatherStore::parseOpenMeteoJson(const std::string& json, int64_t fetchedAt) {
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, json);
  if (err) {
    lastError_ = std::string("Weather JSON error: ") + err.c_str();
    return false;
  }

  WeatherData parsed;
  parsed.fetchedAt = fetchedAt;

  JsonObject cur = doc["current"].as<JsonObject>();
  if (!cur.isNull()) {
    parsed.currentTemp = cur["temperature_2m"] | 0.0f;
    parsed.currentCode = cur["weather_code"] | 0;
    parsed.currentHumidity = cur["relative_humidity_2m"] | 0;
    parsed.currentWind = cur["wind_speed_10m"] | 0.0f;
  }

  JsonObject daily = doc["daily"].as<JsonObject>();
  if (!daily.isNull()) {
    JsonArray times = daily["time"].as<JsonArray>();
    JsonArray codes = daily["weather_code"].as<JsonArray>();
    JsonArray maxT = daily["temperature_2m_max"].as<JsonArray>();
    JsonArray minT = daily["temperature_2m_min"].as<JsonArray>();
    JsonArray pops = daily["precipitation_probability_max"].as<JsonArray>();
    const size_t cnt = std::min<size_t>(times.size(), 7);
    for (size_t i = 0; i < cnt; ++i) {
      DailyForecast d;
      d.date = times[i] | "";
      d.weatherCode = codes[i] | 0;
      d.tempMax = maxT[i] | 0.0f;
      d.tempMin = minT[i] | 0.0f;
      d.precipProb = pops[i] | 0;
      parsed.daily.push_back(std::move(d));
    }
  }

  JsonObject hourly = doc["hourly"].as<JsonObject>();
  if (!hourly.isNull()) {
    JsonArray times = hourly["time"].as<JsonArray>();
    JsonArray codes = hourly["weather_code"].as<JsonArray>();
    JsonArray temps = hourly["temperature_2m"].as<JsonArray>();
    JsonArray pops = hourly["precipitation_probability"].as<JsonArray>();
    const size_t cnt = std::min<size_t>(times.size(), 72);
    for (size_t i = 0; i < cnt; ++i) {
      HourlyForecast h;
      h.time = times[i] | "";
      h.weatherCode = codes[i] | 0;
      h.temp = temps[i] | 0.0f;
      h.precipProb = pops[i] | 0;
      parsed.hourly.push_back(std::move(h));
    }
  }

  parsed.valid = !parsed.daily.empty() || !parsed.hourly.empty();
  if (!parsed.valid) {
    lastError_ = "No forecast data in response";
    return false;
  }
  data_ = std::move(parsed);
  return true;
}
