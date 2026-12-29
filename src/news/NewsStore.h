#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "news/RssParser.h"

struct NewsSource {
  std::string name;
  std::string category;
  std::string url;
  bool enabled = false;
};

struct NewsArticle {
  std::string filename;  // e.g. "1798500000_a1b2c3d4.txt"
  std::string source;
  std::string category;
  std::string title;
  std::string pubDate;
  std::string link;
  std::string summary;
  int64_t savedEpoch = 0;
};

class NewsStore {
 public:
  static constexpr const char* CONFIG_PATH = "/.crosspoint/news.json";
  static constexpr const char* ROOT_DIR = "/.crosspoint/news";
  static constexpr const char* TODAY_DIR = "/.crosspoint/news/today";
  static constexpr const char* ARCHIVE_DIR = "/.crosspoint/news/archive";
  static constexpr const char* SAVED_DIR = "/.crosspoint/news/saved";

  enum class Folder { TODAY, SAVED, ARCHIVE };

  bool loadConfig();
  bool saveConfig() const;

  void ensureDirs();

  // Move all articles from today/ into archive/, then delete archive/ files older than archiveDays_.
  void rotateAndPruneArchive(int64_t nowEpoch);

  // Save a fetched article into today/.
  bool writeTodayArticle(const NewsSource& src, const RssItem& item, int64_t nowEpoch, size_t seq);

  // List articles in a folder (newest first).
  std::vector<NewsArticle> listArticles(Folder folder) const;

  // Toggle saved state: copies today/archive article to saved/, or removes from saved/.
  bool saveArticle(const NewsArticle& article) const;
  bool removeSavedArticle(const std::string& filename) const;
  bool isArticleSaved(const std::string& filename) const;

  std::vector<NewsSource>& sources() { return sources_; }
  const std::vector<NewsSource>& sources() const { return sources_; }

  bool autoSyncOnUsb() const { return autoSyncOnUsb_; }
  int autoSyncHour() const { return autoSyncHour_; }
  int autoSyncMinute() const { return autoSyncMinute_; }
  int maxItemsPerFeed() const { return maxItemsPerFeed_; }
  int archiveDays() const { return archiveDays_; }

 private:
  void populateDefaultSources();
  static const char* folderPath(Folder folder);
  static bool readArticleFile(const std::string& fullPath, const std::string& filename, NewsArticle& out);
  static uint32_t fnv1a(const std::string& s);

  std::vector<NewsSource> sources_;
  bool autoSyncOnUsb_ = true;
  int autoSyncHour_ = 7;
  int autoSyncMinute_ = 30;
  int maxItemsPerFeed_ = 10;
  int archiveDays_ = 2;
};

extern NewsStore NEWS_STORE;
