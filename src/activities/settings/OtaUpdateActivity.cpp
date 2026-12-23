#include "OtaUpdateActivity.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <WiFi.h>

#include "LauncherExitActivity.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/OtaUpdater.h"
#include "platform/LauncherEnv.h"

void OtaUpdateActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    LOG_ERR("OTA", "WiFi connection failed, exiting");
    finish();
    return;
  }

  LOG_DBG("OTA", "WiFi connected, checking for update");

  {
    RenderLock lock(*this);
    state = CHECKING_FOR_UPDATE;
  }
  requestUpdateAndWait();

  const auto res = updater.checkForUpdate();
  staleNoteCleared = staleNoteCleared || updater.wasStaleNoteCleared();
  // NO_UPDATE here means no stock release info was found — not a failure.
  if (res == OtaUpdater::NO_UPDATE) {
    LOG_DBG("OTA", "No stock release info available");
    {
      RenderLock lock(*this);
      state = NO_UPDATE;
    }
    requestUpdate();
    return;
  }
  if (res != OtaUpdater::OK) {
    LOG_DBG("OTA", "Update check failed: %d", res);
    {
      RenderLock lock(*this);
      state = FAILED;
    }
    requestUpdate();
    return;
  }

  if (!updater.isUpdateNewer()) {
    LOG_DBG("OTA", "No newer stock firmware available");
    {
      RenderLock lock(*this);
      state = NO_UPDATE;
    }
    requestUpdate();
    return;
  }

  // Never flash stock firmware over this custom build; show the version info,
  // custom-build reminder, and saved offline "What's New" notes instead.
  {
    RenderLock lock(*this);
    state = WAITING_CONFIRMATION;
  }
  requestUpdate();
}

void OtaUpdateActivity::exitToLauncher() {
  // With CFG > GPIO on boot starts Launcher set, only that key held across a
  // reset opens Launcher, so the user has to hold it.
  if (launcher_env::bootConfig().hasKey()) {
    startActivityForResult(std::make_unique<LauncherExitActivity>(renderer, mappedInput),
                           [this](const ActivityResult&) { finish(); });
    return;
  }
  // Deep sleep and the PM1 reset expect the radio stopped first.
  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  if (!launcher_env::exitToLauncher()) {
    LOG_ERR("OTA", "Could not restart into M5Launcher");
    RenderLock lock(*this);
    launcherExitFailed = true;
    failedDetail = tr(STR_LAUNCHER_UPDATE_HINT);
    state = FAILED;
  }
  requestUpdate();
}

void OtaUpdateActivity::onEnter() {
  Activity::onEnter();
  launcherManaged = launcher_env::isUnderLauncher();
  staleNoteCleared = OtaUpdater::pruneStaleUpdateNote();

  // Turn on WiFi immediately
  LOG_DBG("OTA", "Turning on WiFi...");
  WiFi.mode(WIFI_STA);

  // Launch WiFi selection subactivity
  LOG_DBG("OTA", "Launching WifiSelectionActivity...");
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void OtaUpdateActivity::onExit() {
  Activity::onExit();

  // Success path reboots via the SHUTTING_DOWN state's plain ESP.restart()
  // (loop() above) so the new firmware boots normally. Back-out paths land
  // here with wifi still active; silent-restart to free the LWIP/mbedTLS
  // fragmentation, same as the other wifi activities.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
  // A failed exit to Launcher already stopped Wi-Fi after its TLS fetches.
  if (launcherExitFailed) silentRestart();
}

void OtaUpdateActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  const auto height = renderer.getLineHeight(UI_10_FONT_ID);
  const auto top = (pageHeight - height) / 2;
  const int barY = top + height + metrics.verticalSpacing;
  const bool a4 = BoardConfig::isEegoA4();
  const unsigned step = a4 ? 10 : 2;
  const bool progressOnly = state == UPDATE_IN_PROGRESS && lastUpdaterPercentage != UNINITIALIZED_PERCENTAGE;
  if (state == UPDATE_IN_PROGRESS) {
    const auto total = updater.getTotalSize();
    const auto processed = updater.getProcessedSize();
    const unsigned int percent = total ? static_cast<uint64_t>(processed) * 100 / total : 0;
    if (progressOnly && percent / step == lastUpdaterPercentage / step) return;
    lastUpdaterPercentage = percent;
  }

  if (progressOnly) {
    renderer.fillRect(0, barY, pageWidth, pageHeight - barY, false);
  } else {
    renderer.clearScreen();
    GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_UPDATE));
  }

  if (state == CHECKING_FOR_UPDATE) {
    renderer.drawCenteredText(UI_10_FONT_ID, top, tr(STR_CHECKING_UPDATE));
  } else if (state == WAITING_CONFIRMATION) {
    const int contentW = pageWidth - metrics.contentSidePadding * 2;
    int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;

    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y,
                      (std::string(tr(STR_CURRENT_VERSION)) + CROSSPOINT_VERSION).c_str());
    y += height + metrics.verticalSpacing;
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y,
                      (std::string(tr(STR_NEW_VERSION)) + updater.getLatestVersion()).c_str());
    y += height + metrics.verticalSpacing * 2;

    const Rect msgBounds{metrics.contentSidePadding, y, contentW, height * 3};
    UITheme::drawCenteredWrappedText(renderer, msgBounds, UI_10_FONT_ID,
                                     "A newer stock firmware is available. Please make a new custom build.", 3, true,
                                     EpdFontFamily::BOLD, UITheme::TextVerticalAlignment::TOP);
    y += height * 3 + metrics.verticalSpacing;

    const char* noteStatus = updater.wasNoteSaved() ? "Saved offline: /stock_update_notes.txt"
                                                    : "Could not save offline note to SD card.";
    renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, noteStatus);
    y += height + metrics.verticalSpacing * 2;

    const std::string& notes = updater.getReleaseNotes();
    const char* previewText = notes.empty() ? "(No release notes provided.)" : notes.c_str();
    const int notesMaxY = pageHeight - metrics.buttonHintsHeight - metrics.verticalSpacing;
    if (notesMaxY > y + height) {
      renderer.drawText(UI_10_FONT_ID, metrics.contentSidePadding, y, "What's New:", true, EpdFontFamily::BOLD);
      y += height + metrics.verticalSpacing;
      const int maxLines = std::max(1, (notesMaxY - y) / height);
      const Rect notesBounds{metrics.contentSidePadding, y, contentW, notesMaxY - y};
      UITheme::drawCenteredWrappedText(renderer, notesBounds, UI_10_FONT_ID, previewText, maxLines, true,
                                       EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);
    }

    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == UPDATE_IN_PROGRESS) {
    if (!progressOnly) renderer.drawCenteredText(UI_10_FONT_ID, top, tr(STR_UPDATING));

    int y = barY;
    GUI.drawProgressBar(
        renderer,
        Rect{metrics.contentSidePadding, y, pageWidth - metrics.contentSidePadding * 2, metrics.progressBarHeight},
        lastUpdaterPercentage, 100);

    y += metrics.progressBarHeight + metrics.verticalSpacing;
    // Percent label is drawn by BaseTheme::drawProgressBar; this slot is left intentionally empty
    // so the bytes line below stays at the same Y it was at when the activity drew its own percent.
    y += height + metrics.verticalSpacing;
    renderer.drawCenteredText(
        UI_10_FONT_ID, y,
        (std::to_string(updater.getProcessedSize()) + " / " + std::to_string(updater.getTotalSize())).c_str());
    if (progressOnly) {
      renderer.displayWindow(0, barY, pageWidth, pageHeight - barY);
      return;
    }
  } else if (state == NO_UPDATE) {
    renderer.drawCenteredText(UI_10_FONT_ID, top, tr(STR_NO_UPDATE), true, EpdFontFamily::BOLD);
    if (staleNoteCleared) {
      renderer.drawCenteredText(UI_10_FONT_ID, top + height + metrics.verticalSpacing,
                                "Cleared older offline update note.");
    }
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == FAILED) {
    renderer.drawCenteredText(UI_10_FONT_ID, top, tr(STR_UPDATE_FAILED), true, EpdFontFamily::BOLD);
    if (failedDetail != nullptr) {
      renderer.drawCenteredText(UI_10_FONT_ID, top + height + metrics.verticalSpacing, failedDetail);
    }
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == FINISHED) {
    renderer.drawCenteredText(UI_10_FONT_ID, top, tr(STR_UPDATE_COMPLETE), true, EpdFontFamily::BOLD);
    const int hintY = top + height + metrics.verticalSpacing;
    const Rect hintBounds{metrics.contentSidePadding, hintY, pageWidth - metrics.contentSidePadding * 2,
                          pageHeight - hintY};
    UITheme::drawCenteredWrappedText(renderer, hintBounds, UI_10_FONT_ID, tr(STR_POWER_ON_HINT), 3, true,
                                     EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);
  }

  // Clean once when the result replaces a progress bar that advanced on A4.
  const bool clean =
      a4 && (state == FINISHED || state == FAILED) && lastUpdaterPercentage >= step && lastUpdaterPercentage <= 100;
  if (clean) lastUpdaterPercentage = UNINITIALIZED_PERCENTAGE;
  renderer.displayBuffer(clean ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
}

void OtaUpdateActivity::runUpdateInstall() {
  LOG_DBG("OTA", "New update available, starting download...");
  {
    RenderLock lock(*this);
    lastUpdaterPercentage = UNINITIALIZED_PERCENTAGE;
    state = UPDATE_IN_PROGRESS;
  }
  requestUpdateAndWait();
  const auto res = updater.installUpdate(
      [](void* ctx) {
        // immediate=true notifies the render task directly. The default deferred path only
        // sets a flag consumed at the end of ActivityManager::loop(), which never runs while
        // installUpdate() blocks this task.
        static_cast<OtaUpdateActivity*>(ctx)->requestUpdate(true);
      },
      this);

  if (res != OtaUpdater::OK) {
    LOG_DBG("OTA", "Update failed: %d", res);
    {
      RenderLock lock(*this);
      failedDetail = res == OtaUpdater::WRONG_DEVICE_ERROR ? tr(STR_FIRMWARE_WRONG_DEVICE)
                     : res == OtaUpdater::LAUNCHER_MANAGED ? tr(STR_UPDATE_VIA_LAUNCHER)
                                                           : nullptr;
      state = FAILED;
    }
    requestUpdate();
    return;
  }

  {
    RenderLock lock(*this);
    state = FINISHED;
  }
  requestUpdateAndWait();
  // Hold the completion screen briefly so the user sees it, then restart.
  delay(3000);
  {
    RenderLock lock(*this);
    state = SHUTTING_DOWN;
  }
}

void OtaUpdateActivity::loop() {
  if (state == WAITING_CONFIRMATION) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
      finish();
    }
    return;
  }

  if (state == FAILED) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
      finish();
    }
    return;
  }

  if (state == NO_UPDATE) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
      finish();
    }
    return;
  }

  if (state == SHUTTING_DOWN) {
    ESP.restart();
  }
}
