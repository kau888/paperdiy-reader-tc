#include "CardsActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <algorithm>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BarcodeGen.h"
#include "util/QrUtils.h"

void CardsActivity::onEnter() {
  Activity::onEnter();
  CARD_STORE.load();
  mode_ = ViewMode::LIST;
  selectorIndex_ = 0;
  requestUpdate();
}

void CardsActivity::loop() {
  const auto& cards = CARD_STORE.getCards();
  const int count = static_cast<int>(cards.size());

  if (mode_ == ViewMode::DETAIL) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      mode_ = ViewMode::LIST;
      requestUpdate();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }

  if (count == 0) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      CARD_STORE.load();
      requestUpdate();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    mode_ = ViewMode::DETAIL;
    requestUpdate();
    return;
  }

  buttonNavigator_.onNextRelease([this, count] {
    selectorIndex_ = (selectorIndex_ + 1) % count;
    requestUpdate();
  });
  buttonNavigator_.onPreviousRelease([this, count] {
    selectorIndex_ = (selectorIndex_ - 1 + count) % count;
    requestUpdate();
  });
}

void CardsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (mode_ == ViewMode::DETAIL) {
    renderDetail();
  } else {
    renderList();
  }
  renderer.displayBuffer(mode_ == ViewMode::DETAIL ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}

void CardsActivity::renderList() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, "Cards (QR / Barcode)");

  const auto& cards = CARD_STORE.getCards();
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  const int contentH = pageH - contentTop - metrics.buttonHintsHeight - metrics.verticalSpacing;

  if (cards.empty()) {
    const std::string msg = CARD_STORE.lastError().empty()
                                ? "No cards in /.crosspoint/cards.json"
                                : CARD_STORE.lastError();
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 - 20, msg.c_str(), true);
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 + 16, "Edit cards.json on SD card", true);
    const auto labels = mappedInput.mapLabels("Back", "Reload", "Up", "Down");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    return;
  }

  const int rowH = std::max(54, renderer.getLineHeight(UI_12_FONT_ID) + 20);
  const int maxVisible = std::max(1, contentH / rowH);
  int startIdx = 0;
  if (selectorIndex_ >= maxVisible) {
    startIdx = selectorIndex_ - maxVisible + 1;
  }

  const int pad = metrics.contentSidePadding;
  for (int row = 0; row < maxVisible && (startIdx + row) < static_cast<int>(cards.size()); ++row) {
    const int idx = startIdx + row;
    const auto& card = cards[idx];
    const int y = contentTop + row * rowH;
    const bool selected = (idx == selectorIndex_);

    if (selected) {
      renderer.fillRect(pad, y, pageW - pad * 2, rowH - 6, true);
    } else {
      renderer.drawRect(pad, y, pageW - pad * 2, rowH - 6, true);
    }

    const int textY = y + (rowH - 6 - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    const bool ink = !selected;
    renderer.drawText(UI_12_FONT_ID, pad + 14, textY, card.name.c_str(), ink, EpdFontFamily::BOLD);

    const char* badge = barcode::formatBadge(card.type);
    const int badgeW = renderer.getTextWidth(UI_10_FONT_ID, badge);
    const int badgeY = y + (rowH - 6 - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
    renderer.drawText(UI_10_FONT_ID, pageW - pad - 14 - badgeW, badgeY, badge, ink);
  }

  const auto labels = mappedInput.mapLabels("Back", "Show", "Up", "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void CardsActivity::renderDetail() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  const auto& cards = CARD_STORE.getCards();
  if (selectorIndex_ < 0 || selectorIndex_ >= static_cast<int>(cards.size())) {
    mode_ = ViewMode::LIST;
    renderList();
    return;
  }

  const auto& card = cards[selectorIndex_];
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, card.name.c_str());

  const int topY = metrics.topPadding + metrics.headerHeight + 24;
  const int bottomLimit = pageH - metrics.buttonHintsHeight - 90;
  const int availH = std::max(120, bottomLimit - topY);
  const int availW = pageW - 40;

  if (card.type == barcode::Format::QR) {
    const int qrSize = std::min(availW, availH) - 24;
    const int qrX = (pageW - qrSize) / 2;
    const int qrY = topY + (availH - qrSize) / 2;
    QrUtils::drawQrCode(renderer, Rect{qrX, qrY, qrSize, qrSize}, card.code);
  } else {
    std::string err;
    const auto modules = barcode::encode1D(card.type, card.code, &err);
    if (modules.empty()) {
      renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - 12,
                                err.empty() ? "Invalid barcode data" : err.c_str(), true, EpdFontFamily::BOLD);
    } else {
      const int totalModules = static_cast<int>(modules.size());
      const int barW = std::max(1, availW / totalModules);
      const int drawW = totalModules * barW;
      const int barH = std::min(220, availH - 20);
      const int startX = (pageW - drawW) / 2;
      const int startY = topY + (availH - barH) / 2;

      // Group contiguous black runs so we issue fewer fillRect calls.
      int x = 0;
      while (x < totalModules) {
        if (!modules[x]) {
          ++x;
          continue;
        }
        int runEnd = x + 1;
        while (runEnd < totalModules && modules[runEnd]) ++runEnd;
        renderer.fillRect(startX + x * barW, startY, (runEnd - x) * barW, barH, true);
        x = runEnd;
      }
    }
  }

  // Human-readable format badge and digits underneath.
  const std::string caption = std::string(barcode::formatBadge(card.type)) + "  " + card.code;
  renderer.drawCenteredText(UI_12_FONT_ID, bottomLimit + 18, caption.c_str(), true, EpdFontFamily::BOLD);

  const auto labels = mappedInput.mapLabels("Back", "Back", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
