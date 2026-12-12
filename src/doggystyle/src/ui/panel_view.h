// Doggystyle GUI: the panel layer, drawn in code (docs/DESIGN_SYSTEM.md, layers 1-2): #161617 tint, the shared grain
// tile (shared/ui/assets/panel_grain.png in the bundle's Resources; plain tint when it is missing), soft light, edge,
// the boxes with their titles, and the fixed texts of ui/layout.h. The texts tied to a module (the GR labels and ticks of
// SLAP and THUMP) are drawn attenuated while that module is dimmed. Clicks go through. Model: Hotline's ui/panel_view.h.
#pragma once

#include "ui/layout.h"

#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cview.h"

#include <array>

namespace FairyTapes::Ui {
class Skin;
}

namespace FairyTapes::Doggystyle::Ui {

class PanelView : public VSTGUI::CView {
public:
  PanelView(const VSTGUI::CRect& size, const FairyTapes::Ui::Skin* skin);

  // The texts of module `m` are drawn at the dimmed alpha (redraws only on a change).
  void setModuleDimmed(Module m, bool dimmed);
  bool moduleDimmed(Module m) const { return dimmed_[static_cast<std::size_t>(m)]; }

  void draw(VSTGUI::CDrawContext* context) override;

private:
  const FairyTapes::Ui::Skin* skin_;
  std::array<bool, static_cast<std::size_t>(Module::Nam) + 1> dimmed_{};
  VSTGUI::SharedPointer<VSTGUI::CFontDesc> titleFont_, brandFont_, taglineFont_, smallFont_, scaleFont_;
};

} // namespace FairyTapes::Doggystyle::Ui
