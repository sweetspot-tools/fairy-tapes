// Doggystyle GUI: the NAM model name written on a strip of paper tape (NAM box, kModelStrip of ui/layout.h). A click opens
// the model browser (the editor wires onClick). Adapted from The Stripper's ui/model_strip.h, drawn with the shared tape
// kit (fairy_ui/tape_draw.h, fairy_ui/tape_font.h) in the tape font of the preferences.
#pragma once

#include "fairy_ui/tape_font.h"

#include "vstgui/lib/cview.h"

#include <functional>
#include <string>

namespace FairyTapes::Doggystyle::Ui {

class ModelStrip : public VSTGUI::CView {
public:
  enum class Kind { NoModel, Loading, Loaded, Error };

  explicit ModelStrip(const VSTGUI::CRect& size);

  // `text` is the model name (no extension) or the error message; ignored for NoModel and Loading.
  // `kept` (Error only): the name of the model that is still active after the error, shown as "<error> - <name> kept".
  void setModel(Kind kind, std::string text, std::string kept = {});
  Kind kind() const { return kind_; }
  const std::string& text() const { return text_; }
  // What is written on the tape: "No model", "Loading...", the name or the error (with the kept model, cut by the
  // measured width so that it never overflows the strip: the name is shortened, then "Too long" replaces "Path too long").
  std::string shownText() const;
  void setDimmed(bool dimmed);
  bool dimmed() const { return dimmed_; }
  void setFont(FairyTapes::Ui::TapeFontId font);   // the handwriting font chosen in the preferences
  std::function<void()> onClick;

  void draw(VSTGUI::CDrawContext* context) override;
  VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
  CLASS_METHODS_NOCOPY(ModelStrip, VSTGUI::CView)

private:
  Kind kind_ = Kind::NoModel;
  std::string text_, kept_;
  bool dimmed_ = false;
  FairyTapes::Ui::TapeFontId font_ = FairyTapes::Ui::TapeFontId::Zeyada;
};

} // namespace FairyTapes::Doggystyle::Ui
