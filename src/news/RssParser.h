#pragma once

#include <string>
#include <vector>

struct RssItem {
  std::string title;
  std::string summary;
  std::string link;
  std::string pubDate;
};

namespace rss {

// Strip CDATA wrappers, HTML tags, decode common entities, and collapse whitespace.
std::string cleanText(const std::string& raw, size_t maxBytes = 600);

// Parse an RSS 2.0 or Atom XML feed into up to `maxItems` items.
std::vector<RssItem> parseFeed(const std::string& xml, size_t maxItems = 10);

}  // namespace rss
