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
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace FairyTapes::Ui {

class ModelScan {
public:
  // What runs on the worker (scanFolders by default) and how the worker is started (a std::thread by default): tests
  // replace them to make the scan or the thread creation fail.
  using ScanFn = std::function<std::vector<ModelEntry>(const std::vector<std::string>&, const std::function<bool()>&)>;
  using SpawnFn = std::function<std::thread(std::function<void()>)>;

  explicit ModelScan(ScanFn scan = {}, SpawnFn spawn = {}) : scan_(std::move(scan)), spawn_(std::move(spawn)) {
    if (!scan_)
      scan_ = [](const std::vector<std::string>& folders, const std::function<bool()>& cancelled) {
        return scanFolders(folders, 5000, 8, cancelled);
      };
    if (!spawn_) spawn_ = [](std::function<void()> body) { return std::thread(std::move(body)); };
  }
  ModelScan(const ModelScan&) = delete;
  ModelScan& operator=(const ModelScan&) = delete;
  ~ModelScan() { stop(); }

  // Scans `folders` on a worker thread; a scan still running is cancelled and waited for first. Never throws: a scan that
  // throws, or a thread that cannot be started, ends as an empty result.
  void start(std::vector<std::string> folders) {
    stop();
    cancel_.store(false);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      result_.clear();
      done_ = taken_ = false;
    }
    ++liveCounter();   // before the worker can finish; taken back below when no worker started
    try {
      thread_ = spawn_([this, folders = std::move(folders)] {
        std::vector<ModelEntry> found;
        try {
          found = scan_(folders, [this] { return cancel_.load(std::memory_order_relaxed); });
        } catch (...) {
          found.clear();   // a bad path or no memory: nothing found, never std::terminate
        }
        {
          std::lock_guard<std::mutex> lock(mutex_);
          if (!cancel_.load()) result_ = std::move(found);
          done_ = true;
        }
        --liveCounter();
      });
      if (!thread_.joinable()) {
        --liveCounter();
        finishEmpty();
      }
    } catch (...) {
      --liveCounter();
      finishEmpty();   // no thread (resources exhausted): an empty scan
    }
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
  void finishEmpty() {
    std::lock_guard<std::mutex> lock(mutex_);
    result_.clear();
    done_ = true;
  }
  static std::atomic<int>& liveCounter() {
    static std::atomic<int> n{0};
    return n;
  }

  ScanFn scan_;
  SpawnFn spawn_;
  std::thread thread_;
  std::atomic<bool> cancel_{false};
  std::mutex mutex_;
  std::vector<ModelEntry> result_;
  bool done_ = false, taken_ = false;
};

} // namespace FairyTapes::Ui
