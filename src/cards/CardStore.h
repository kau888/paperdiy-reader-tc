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
  static constexpr const char* CARDS_PATH = "/.crosspoint/cards.json";

  // Load cards from /.crosspoint/cards.json on the SD card.
  // If the file does not exist, creates a sample template file so the user can edit it.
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
