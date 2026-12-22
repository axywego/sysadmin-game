#pragma once
#include "core.hpp"

// Startup is rendered on the actual game window; there are no timed animation waits.
class StartupScreen {
public:
    explicit StartupScreen(std::string capturePath = {});
    ~StartupScreen();
    StartupScreen(const StartupScreen&) = delete;
    StartupScreen& operator=(const StartupScreen&) = delete;
    void fontsReady();
    // stage 1..4. done/total are actual completed substeps, not elapsed-time estimates.
    bool frame(int stage, int done, int total, const std::string& detail = {}, int fallbackCount = 0);
    void release();
    bool captureSucceeded() const { return captureOk_; }
private:
    Texture2D logo_{};
    bool fonts_ = false, captureAttempted_ = false, captureOk_ = false;
    std::string capturePath_;
};
