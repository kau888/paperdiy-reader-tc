#include "SyncActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

void SyncActivity::onEnter() {
  Activity::onEnter();
  state_ = State::RUNNING;
  statusLine_ = "Starting sync...";
  started_ = false;
  doneAtMs_ = 0;
  requestUpdate();
}

void SyncActivity::loop() {
  if (!started_) {
    started_ = true;
    report_ = paperdiy_sync::runFullSync([this](const std::string& status) {
      {
        RenderLock lock(*this);
        statusLine_ = status;
      }
      requestUpdateAndWait();
    });
    {
      RenderLock lock(*this);
      state_ = State::DONE;
      doneAtMs_ = millis();
    }
    requestUpdate();
    return;
  }

  if (state_ == State::DONE) {
    if (report_.allOk() && (millis() - doneAtMs_) >= 1500) {
      onGoHome();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      onGoHome();
    }
  }
}

void SyncActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, "Sync Now");

  if (state_ == State::RUNNING) {
    renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - 20, "Syncing...", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 + 18, statusLine_.c_str(), true);
  } else {
    const char* title = report_.wifiOk ? "Sync Complete" : "Sync Failed";
    renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - 40, title, true, EpdFontFamily::BOLD);
    const Rect msgBounds{24, pageH / 2, pageW - 48, 80};
    UITheme::drawCenteredWrappedText(renderer, msgBounds, UI_10_FONT_ID, report_.message.c_str(), 3, true,
                                     EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);
    renderer.drawCenteredText(SMALL_FONT_ID, pageH / 2 + 90, "Wi-Fi turned OFF to save battery", true);

    const auto labels = mappedInput.mapLabels("Home", "Done", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
