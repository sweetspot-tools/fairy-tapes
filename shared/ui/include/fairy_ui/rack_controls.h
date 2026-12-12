// Fairy Tapes shared UI: the rack look of the controls (approved preview stripper_rack.html): a knob cap of turned,
// anodised aluminium and grey button faces with an LED. The printed parts (scale dots, end values, names, values,
// button labels) are NOT drawn here: they belong to the silkscreen layer of the editor, below the wear, so that
// scratches and tape can cover them. The controls draw only the parts that stand above the wear.
#pragma once

#include "fairy_ui/control_wear.h"
#include "fairy_ui/controls.h"
#include "fairy_ui/rack_geometry.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace FairyTapes::Ui {

enum class RackLed { Red, Yellow };

// Knob cap and pointer. The view is the usual knob cell (AnalogKnob::kPreferredWidth x kPreferredHeight); the cap is
// centred centerOffsetY() (default kCenterOffsetY) below its top; a bigger cap uses a taller view and setCenterOffsetY.
class RackKnob : public AnalogKnob {
public:
  RackKnob(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag,
           double capRadius = Rack::kDefaultCapRadius, const Skin* skin = nullptr);

  // Wear of the cap (0 = none, 1 = light, 2.2 = heavy) from a per-control seed; drawn at 25 %.
  void setWear(std::uint32_t seed, double amount);

  // A click on the printed value under the knob (the silkscreen draws it) calls this instead of starting a drag: the plug-in
  // opens a text field there. Nothing happens when it is not set.
  std::function<void()> onValueClick;
  VSTGUI::CRect valueArea() const;   // where the value is printed, in the view's coordinates

  void draw(VSTGUI::CDrawContext* context) override;
  VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
  CLASS_METHODS_NOCOPY(RackKnob, AnalogKnob)

private:
  double capRadius_;
  std::vector<ControlWearMark> wear_;
};

// On/off button: a grey face with an LED under it (lit = on), or the bell icon variant (amber face, no LED).
// The face is drawn at the top of the view; the LED sits Rack::kLedOffsetY below the face centre, so the view must be
// at least face height + about 14 px tall.
class RackToggle : public ToggleButton {
public:
  RackToggle(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag, RackLed led,
             bool bellIcon = false, const Skin* skin = nullptr);

  void setWear(std::uint32_t seed, double amount);

  void draw(VSTGUI::CDrawContext* context) override;
  CLASS_METHODS_NOCOPY(RackToggle, ToggleButton)

private:
  RackLed led_;
  bool bell_;
  std::vector<ControlWearMark> wear_;
};

// N exclusive buttons side by side (slot width = view width / N), each a grey face with an LED.
class RackChoice : public ChoiceButtons {
public:
  RackChoice(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag, int count, RackLed led,
             const Skin* skin = nullptr);

  void setWear(std::uint32_t seed, double amount);   // every button gets its own marks

  void draw(VSTGUI::CDrawContext* context) override;
  VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
  CLASS_METHODS_NOCOPY(RackChoice, ChoiceButtons)

private:
  VSTGUI::CRect slot(int index) const;
  RackLed led_;
  int count_;
  std::vector<std::vector<ControlWearMark>> wear_;
};

// Cycling selector (design system, 2026-10-21): one grey face, a click steps to the next of `count` values and wraps;
// the yellow LED under it is lit while the value is not the default. The name and the current value are printed by the
// silkscreen (PrintKind::Cycle). Value = normFromChoiceIndex(index, count).
class RackCycle : public ChoiceButtons {
public:
  RackCycle(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag, int count, const Skin* skin = nullptr);

  bool ledLit() const;   // the value is not the default one
  void setWear(std::uint32_t seed, double amount);

  void draw(VSTGUI::CDrawContext* context) override;
  VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
  CLASS_METHODS_NOCOPY(RackCycle, ChoiceButtons)

private:
  int count_;
  std::vector<ControlWearMark> wear_;
};

// Exclusive choice with the name on the face (design system, 2026-10-21): no LED, the active face lights amber. The
// buttons sit in a grid of `columns` columns (1 = stacked, N = side by side), each face (faceWidth x faceHeight, by
// default Rack::kLitFaceHeight) centred in its cell; the pitch is the cell's (the view's size over the rows and columns).
// A faceHeight under 4 px or not finite keeps the default. The names are drawn here, on the face, because they move with it.
class RackLitChoice : public ChoiceButtons {
public:
  RackLitChoice(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag,
                std::vector<std::string> names, int columns, double faceWidth = Rack::kLitFaceWidth,
                const Skin* skin = nullptr, double faceHeight = Rack::kLitFaceHeight);

  void setWear(std::uint32_t seed, double amount);   // every button gets its own marks
  VSTGUI::CRect faceRect(int index) const;           // face `index` in the parent's coordinates

  void draw(VSTGUI::CDrawContext* context) override;
  VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
  CLASS_METHODS_NOCOPY(RackLitChoice, ChoiceButtons)

private:
  std::vector<std::string> names_;
  int columns_;
  double faceWidth_;
  double faceHeight_;
  std::vector<std::vector<ControlWearMark>> wear_;
};

} // namespace FairyTapes::Ui
