#pragma once

#include <string>
#include <vector>

#include "util/BarcodeGen.h"

struct LoyaltyCard {
  std::string name;
  std::string code;
  barcode::Format type = barcode::Format::CODE128;
};

class CardStore {
 public:
  static constexpr const char* CARDS_PATH = "/config/cards.json";
  static constexpr const char* LEGACY_CARDS_PATH = "/.crosspoint/cards.json";

  // Load cards from /config/cards.json on the SD card (auto-migrating from /.crosspoint/cards.json if present).
  // If neither file exists, creates a sample template file so the user can edit it.
  // Ensure /config/cards.json exists (migrating from /.crosspoint/ or writing sample template).
  bool ensureConfigFile();
  bool load();

  const std::vector<LoyaltyCard>& getCards() const { return cards_; }
  bool isLoaded() const { return loaded_; }
  const std::string& lastError() const { return lastError_; }

 private:
  bool writeSampleFile();

  std::vector<LoyaltyCard> cards_;
  bool loaded_ = false;
  std::string lastError_;
};

extern CardStore CARD_STORE;
