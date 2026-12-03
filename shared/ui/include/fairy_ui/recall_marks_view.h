// Fairy Tapes shared UI: the recall marks, blue pen marks across the scale dots of the knobs that have moved from their
// recalled value (fairy_ui/recall_marks.h). One transparent view over the whole panel, placed over the wear and below the
// controls; clicks go through. Driven by data: the plug-in gives its knobs (parameter id, cap centre, cap radius) and, on
// every change, the current and recalled values of each knob. The notes layer preference shows or hides the whole view
// (setVisible). Ported from The Stripper's RecallMarksView: same pen, same stroke.
#pragma once

#include "vstgui/lib/cview.h"

#include <cstdint>
#include <vector>

namespace FairyTapes::Ui {

struct RecallKnob {
  int id;              // parameter id
  double cx, cy;       // cap centre, in the view's coordinates
  double capRadius;
};

class RecallMarksView : public VSTGUI::CView {
public:
  RecallMarksView(const VSTGUI::CRect& size, std::vector<RecallKnob> knobs, std::uint32_t seed);

  void setSeed(std::uint32_t seed);                                   // the wobble of the strokes (the instance seed)
  void setMarksExist(bool exist);                                     // false until the project was loaded or marked
  void setValues(int id, double current, double recalled);            // normalised, for a knob's parameter id
  void setKnobShown(int id, bool shown);                              // a knob hidden by the layout gets no mark

  const std::vector<RecallKnob>& knobs() const { return knobs_; }
  bool markShown(int id) const;                                       // a mark is drawn for this knob now

  void draw(VSTGUI::CDrawContext* context) override;
  CLASS_METHODS_NOCOPY(RecallMarksView, VSTGUI::CView)

private:
  struct KnobState {
    double current = 0.0, recalled = 0.0;
    bool shown = true;
  };
  int indexOf(int id) const;

  std::vector<RecallKnob> knobs_;
  std::vector<KnobState> state_;
  std::uint32_t seed_;
  bool exist_ = false;
};

} // namespace FairyTapes::Ui
