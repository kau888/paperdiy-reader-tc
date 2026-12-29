#include "RssParser.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace rss {
namespace {

std::string stripCdata(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  size_t pos = 0;
  while (pos < s.size()) {
    const size_t start = s.find("<![CDATA[", pos);
    if (start == std::string::npos) {
      out.append(s, pos, s.size() - pos);
      break;
    }
    out.append(s, pos, start - pos);
    const size_t contentStart = start + 9;
    const size_t end = s.find("]]>", contentStart);
    if (end == std::string::npos) {
      out.append(s, contentStart, s.size() - contentStart);
      break;
    }
    out.append(s, contentStart, end - contentStart);
    pos = end + 3;
  }
  return out;
}

std::string decodeEntities(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] != '&') {
      out.push_back(s[i]);
      continue;
    }
    const size_t semi = s.find(';', i + 1);
    if (semi == std::string::npos || semi - i > 10) {
      out.push_back(s[i]);
      continue;
    }
    const std::string ent = s.substr(i + 1, semi - i - 1);
    if (ent == "amp") {
      out.push_back('&');
    } else if (ent == "lt") {
      out.push_back('<');
    } else if (ent == "gt") {
      out.push_back('>');
    } else if (ent == "quot") {
      out.push_back('"');
    } else if (ent == "apos" || ent == "#39" || ent == "#x27") {
      out.push_back('\'');
    } else if (ent == "nbsp" || ent == "#160") {
      out.push_back(' ');
    } else if (ent == "#8217" || ent == "#8216" || ent == "rsquo" || ent == "lsquo") {
      out.push_back('\'');
    } else if (ent == "#8220" || ent == "#8221" || ent == "rdquo" || ent == "ldquo") {
      out.push_back('"');
    } else if (ent == "#8211" || ent == "#8212" || ent == "ndash" || ent == "mdash") {
      out.push_back('-');
    } else if (ent == "#8230" || ent == "hellip") {
      out.append("...");
    } else {
      out.append(s, i, semi - i + 1);
    }
    i = semi;
  }
  return out;
}

std::string stripHtmlTags(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  bool inTag = false;
  for (char c : s) {
    if (c == '<') {
      inTag = true;
      continue;
    }
    if (c == '>') {
      inTag = false;
      out.push_back(' ');
      continue;
    }
    if (!inTag) out.push_back(c);
  }
  return out;
}

std::string collapseWhitespace(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  bool prevSpace = true;
  for (unsigned char c : s) {
    if (std::isspace(c)) {
      if (!prevSpace) {
        out.push_back(' ');
        prevSpace = true;
      }
    } else {
      out.push_back(static_cast<char>(c));
      prevSpace = false;
    }
  }
  if (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

std::string utf8Truncate(const std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t len = maxBytes;
  while (len > 0 && (static_cast<unsigned char>(s[len]) & 0xC0) == 0x80) {
    --len;
  }
  return s.substr(0, len);
}

// Find the inner text of the first matching tag (<tag ...>...</tag>) inside `block`.
std::string extractTagValue(const std::string& block, const char* tag) {
  const std::string openPrefix = std::string("<") + tag;
  size_t pos = 0;
  while (pos < block.size()) {
    const size_t openPos = block.find(openPrefix, pos);
    if (openPos == std::string::npos) return "";
    const size_t afterName = openPos + openPrefix.size();
    if (afterName >= block.size()) return "";
    const char nextCh = block[afterName];
    if (nextCh != '>' && !std::isspace(static_cast<unsigned char>(nextCh)) && nextCh != '/') {
      pos = afterName;
      continue;
    }
    const size_t tagEnd = block.find('>', afterName);
    if (tagEnd == std::string::npos) return "";
    if (tagEnd > afterName && block[tagEnd - 1] == '/') {
      pos = tagEnd + 1;
      continue;
    }
    const std::string closeTag = std::string("</") + tag + ">";
    const size_t closePos = block.find(closeTag, tagEnd + 1);
    if (closePos == std::string::npos) return "";
    return block.substr(tagEnd + 1, closePos - (tagEnd + 1));
  }
  return "";
}

std::string extractAtomLink(const std::string& block) {
  const std::string inner = extractTagValue(block, "link");
  if (!inner.empty()) return inner;
  size_t pos = 0;
  while ((pos = block.find("<link", pos)) != std::string::npos) {
    const size_t end = block.find('>', pos);
    if (end == std::string::npos) break;
    const std::string tag = block.substr(pos, end - pos + 1);
    const size_t hrefPos = tag.find("href=\"");
    if (hrefPos != std::string::npos) {
      const size_t valStart = hrefPos + 6;
      const size_t valEnd = tag.find('"', valStart);
      if (valEnd != std::string::npos) return tag.substr(valStart, valEnd - valStart);
    }
    pos = end + 1;
  }
  return "";
}

}  // namespace

std::string cleanText(const std::string& raw, size_t maxBytes) {
  std::string s = stripCdata(raw);
  s = decodeEntities(s);
  s = stripHtmlTags(s);
  s = decodeEntities(s);  // Handle double-escaped HTML inside CDATA/description
  s = collapseWhitespace(s);
  return utf8Truncate(s, maxBytes);
}

std::vector<RssItem> parseFeed(const std::string& xml, size_t maxItems) {
  std::vector<RssItem> items;
  if (xml.empty() || maxItems == 0) return items;

  const bool isAtom = (xml.find("<item") == std::string::npos && xml.find("<entry") != std::string::npos);
  const char* openTag = isAtom ? "<entry" : "<item";
  const char* closeTag = isAtom ? "</entry>" : "</item>";
  const size_t closeLen = isAtom ? 8 : 7;

  size_t pos = 0;
  while (items.size() < maxItems && pos < xml.size()) {
    const size_t start = xml.find(openTag, pos);
    if (start == std::string::npos) break;
    const size_t after = start + (isAtom ? 6 : 5);
    if (after < xml.size() && xml[after] != '>' && !std::isspace(static_cast<unsigned char>(xml[after]))) {
      pos = after;
      continue;
    }
    const size_t headEnd = xml.find('>', after);
    if (headEnd == std::string::npos) break;
    const size_t end = xml.find(closeTag, headEnd + 1);
    if (end == std::string::npos) break;

    const std::string block = xml.substr(headEnd + 1, end - (headEnd + 1));
    pos = end + closeLen;

    RssItem item;
    item.title = cleanText(extractTagValue(block, "title"), 180);
    if (item.title.empty()) continue;

    if (isAtom) {
      std::string body = extractTagValue(block, "summary");
      if (body.empty()) body = extractTagValue(block, "content");
      item.summary = cleanText(body, 600);
      item.link = cleanText(extractAtomLink(block), 256);
      std::string dt = extractTagValue(block, "published");
      if (dt.empty()) dt = extractTagValue(block, "updated");
      item.pubDate = cleanText(dt, 48);
    } else {
      std::string body = extractTagValue(block, "description");
      if (body.empty()) body = extractTagValue(block, "content:encoded");
      item.summary = cleanText(body, 600);
      item.link = cleanText(extractTagValue(block, "link"), 256);
      item.pubDate = cleanText(extractTagValue(block, "pubDate"), 48);
    }

    items.push_back(std::move(item));
  }
  return items;
}

}  // namespace rss
