/**
 * Fairy Tapes · shared UI — the model folder scan on a worker thread, owned by the model browser (fairy_ui/model_browser.h).
 * Header-only and free of VSTGUI so it is unit tested (tests/test_model_source.cpp).
 *
 * The worker is never detached: a new start() and the destructor cancel the running scan and join it. The scan asks for
 * the cancel at every directory entry (scanFolders), so the wait is short; once the owner is gone no thread runs this
 * code any more, and a host may unload the plug-in module right after closing the editor.
 */

#pragma once

#include "fairy_ui/model_source.h"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace FairyTapes::Ui {

class ModelScan {
public:
  ModelScan() = default;
  ModelScan(const ModelScan&) = delete;
  ModelScan& operator=(const ModelScan&) = delete;
  ~ModelScan() { stop(); }

  // Scans `folders` on a worker thread; a scan still running is cancelled and waited for first.
  void start(std::vector<std::string> folders) {
    stop();
    cancel_.store(false);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      result_.clear();
      done_ = taken_ = false;
    }
    ++liveCounter();
    thread_ = std::thread([this, folders = std::move(folders)] {
      std::vector<ModelEntry> found = scanFolders(folders, 5000, 8, [this] { return cancel_.load(std::memory_order_relaxed); });
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!cancel_.load()) result_ = std::move(found);
        done_ = true;
      }
      --liveCounter();
    });
  }

  // Cancels the running scan (if any) and waits for its thread.
  void stop() {
    cancel_.store(true);
    if (thread_.joinable()) thread_.join();
  }

  // The result of the last scan once it finished, handed over once; std::nullopt before (and after).
  std::optional<std::vector<ModelEntry>> take() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!done_ || taken_) return std::nullopt;
    taken_ = true;
    return std::move(result_);
  }

  // Scan threads started and not yet finished, in this module (tests: none may be left once the owner is gone).
  static int liveThreads() { return liveCounter().load(); }

private:
  static std::atomic<int>& liveCounter() {
    static std::atomic<int> n{0};
    return n;
  }

  std::thread thread_;
  std::atomic<bool> cancel_{false};
  std::mutex mutex_;
  std::vector<ModelEntry> result_;
  bool done_ = false, taken_ = false;
};

} // namespace FairyTapes::Ui
