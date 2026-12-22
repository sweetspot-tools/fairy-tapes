// Model picker popup (LOCAL tab) as a modal overlay inside the editor frame. Shared by the plug-ins that load NAM models.
// The folder scan runs on a worker thread (ModelScan, fairy_ui/model_scan.h); the editor calls poll() from its UI timer to
// pick up the result. The browser owns that thread: a rescan and the destructor cancel it and wait for it (it stops at the
// next directory entry), so no scan outlives the browser and the host may unload the module once the editor is closed.
#pragma once

#include "fairy_ui/model_source.h"

#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/cviewcontainer.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace VSTGUI {
class CTextEdit;
}

namespace FairyTapes::Ui {

// Where the user's model folders live (each plug-in keeps them in its own preferences). `load` returns std::nullopt
// when the user never touched the list: the browser then proposes the existing ones of a short default list.
struct ModelFolderStore {
  std::function<std::optional<std::vector<std::string>>()> load;
  std::function<void(const std::vector<std::string>&)> save;
};

class BrowserButton;
class ListBox;
class ModelScan;

class ModelBrowser : public VSTGUI::CViewContainer, public VSTGUI::IControlListener {
public:
  static constexpr int kPopupWidth = 760;
  static constexpr int kPopupHeight = 430;

  // `frameSize`: the overlay covers it and centres the popup. `loadedPath`: path of the model now loaded (green dot).
  ModelBrowser(const VSTGUI::CRect& frameSize, std::string loadedPath, ModelFolderStore store);

  std::function<void(const std::string& path)> onLoad;   // LOAD (path) or NO MODEL (empty path)
  std::function<void()> onClose;                         // CANCEL, X or after a load: the editor removes the view

  void poll();   // UI timer: picks up a finished scan

  // IControlListener (search field)
  void valueChanged(VSTGUI::CControl* control) override;

  void drawBackgroundRect(VSTGUI::CDrawContext* context, const VSTGUI::CRect& updateRect) override;
  // The children get the click as usual; a click that none of them takes is still swallowed here.
  void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

protected:
  ~ModelBrowser() override;

private:
  void build();
  void rescan();
  void applyFilter();
  void refreshFolders();
  void saveFolders();
  void addFolder();
  void removeFolder();
  void selectModel(int index);
  void loadSelected();
  VSTGUI::CRect popup() const;   // popup rectangle in view coordinates

  std::string loadedPath_;
  ModelFolderStore store_;
  std::vector<std::string> folders_;
  std::vector<ModelEntry> all_, shown_;
  int folderIndex_ = 0;   // 0 = all folders, i > 0 = folders_[i - 1]
  std::string selectedPath_;
  std::string status_;    // line under the model list
  bool scanning_ = false;

  ListBox* folderList_ = nullptr;
  ListBox* modelList_ = nullptr;
  VSTGUI::CTextEdit* search_ = nullptr;
  BrowserButton* loadButton_ = nullptr;
  BrowserButton* removeButton_ = nullptr;
  std::unique_ptr<ModelScan> scan_;
};

} // namespace FairyTapes::Ui
