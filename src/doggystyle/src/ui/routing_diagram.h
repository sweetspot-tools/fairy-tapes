// Doggystyle GUI: the ROUTING tab of the back (docs/DESIGN_SYSTEM.md, "Scheda ROUTING"; spec 2026-12-12 §7), transcribed call by
// call from the approved preview (src/doggystyle/docs/mockups/doggystyle_rack.html, ROUTING tab) in the order of the audio
// engine (chain.cpp): IN -> meter IN -> INPUT gain -> dry tap -> SLAP and THUMP in parallel (each with its own gain reduction),
// listening to the signal through the DETECTOR HP (a control line only, never audio) -> BLEND (constant-power crossfade) -> MIX
// (dry from the tap) -> NAM (its IN switch drawn off, the default) -> OUTPUT gain -> meter OUT -> OUT; the global BYPASS goes from
// the input to the output switch. One row at Y 204 (SLAP 54 px above, THUMP 54 px below). Pure, unit tested (tests/test_back.cpp).
#pragma once

#include "fairy_ui/routing.h"

#include <string>

namespace FairyTapes::Doggystyle::Ui {

inline FairyTapes::Ui::BackRouting doggystyleRouting() {
  using FairyTapes::Ui::LegendSymbol;
  using FairyTapes::Ui::RoutingAlign;
  using FairyTapes::Ui::RoutingInk;
  FairyTapes::Ui::RoutingBuilder b;
  auto s = [](double v) { return std::to_string(v); };
  const double Y = 204;        // the row of the input, the detector, BLEND, MIX, NAM, OUTPUT
  const double YS = 150;       // SLAP
  const double YT = 258;       // THUMP
  const double TOP = 114;      // the global BYPASS line, over the row
  const auto K = "\xC2\xB7";   // middle dot

  // ---- input, gain, meter tap, dry tap, split
  b.jack(60, Y, std::string("IN L ") + K + " R");
  b.ln("M69 " + s(Y) + " H92");
  b.dot(80, Y);
  b.amp(92, Y, "INPUT");
  b.ln("M120 " + s(Y) + " H210");
  b.tap(142, Y, 22, "IN METER", "CLIP IN");
  // the dry tap after the INPUT gain: it comes back under the branches into MIX
  b.dot(182, Y);
  b.ln("M182 " + s(Y) + " V316 H625 V235");
  b.arrowUp(625, 228);
  b.txt("DRY", 420, 308, 9, RoutingInk::Dim);
  b.dot(210, Y);
  b.ln("M210 " + s(Y) + " V" + s(YS) + " H270");
  b.ln("M210 " + s(Y) + " V" + s(YT) + " H270");
  b.ln("M210 " + s(Y) + " H270", true);   // the detector's feed: control only
  b.block(270, 370, YS, 44, "SLAP", {"FET-style", "transformer"});
  b.block(270, 370, YT, 44, "THUMP", {"VCA-style", "tube"});
  b.block(270, 370, Y, 34, "DETECTOR HP", {"sidechain only"});
  // what the detector hears drives the gain reduction of each branch (control lines)
  b.ln("M320 187 V176", true);
  b.arrowUp(320, 175);
  b.ln("M320 221 V232", true);
  b.arrowDown(320, 233);

  // ---- blend: both branches into one crossfader, then the mix with the dry
  b.ln("M370 " + s(YS) + " H410 V191 H450");
  b.ln("M370 " + s(YT) + " H410 V217 H450");
  b.arrow(450, 191);
  b.arrow(450, 217);
  b.block(450, 540, Y, 44, "BLEND", {"slap / thump"}, false);
  b.ln("M540 " + s(Y) + " H580");
  b.block(580, 670, Y, 44, "MIX", {"dry / comp"});

  // ---- NAM with its IN switch in the default position (off): the lever is thrown on the line that jumps the block
  b.ln("M670 " + s(Y) + " H687.4");
  b.ring(690, Y);
  b.ring(702, Y);
  b.ring(702, Y - 14);
  b.ln("M690 " + s(Y) + " L701 " + s(Y - 12), false, 1.8);
  b.ln("M702 " + s(Y - 16.6) + " V158 H818 V" + s(Y));
  b.dot(818, Y);
  b.txt("IN", 754, 152, 9, RoutingInk::Dim);
  b.ln("M704.6 " + s(Y) + " H720");
  b.block(720, 800, Y, 44, "NAM", {"model", "drive"});
  b.ln("M800 " + s(Y) + " H830");
  b.amp(830, Y, "OUTPUT");
  b.ln("M858 " + s(Y) + " H877.4");

  // ---- global BYPASS: from the input jack straight to the output switch
  b.ln("M80 " + s(Y) + " V" + s(TOP) + " H880 V187.4");
  b.txt("BYPASS", 560, TOP + 13, 9, RoutingInk::Dim);
  b.txt("output = input, bit for bit", 872, TOP + 13, 9, RoutingInk::Dim, RoutingAlign::End);
  b.ring(880, Y);
  b.ring(880, Y - 14);
  b.ring(896, Y);
  b.ln("M896 " + s(Y) + " L882.5 " + s(Y - 1), false, 1.8);
  b.ln("M898.6 " + s(Y) + " H935");
  b.tap(916, Y, 30, "OUT METER", "CLIP OUT");
  b.jack(944, Y, std::string("OUT L ") + K + " R");

  FairyTapes::Ui::BackRouting r;
  r.flow = b.take();
  r.legend.symbols = {LegendSymbol::Module,  LegendSymbol::GainStage, LegendSymbol::Switch,
                      LegendSymbol::Jack,    LegendSymbol::Control,   LegendSymbol::MeterPoint};
  r.legend.meterLabel = "meter / clip point";
  r.legend.notes = {
      "DETECTOR HP filters only what the two compressors listen to, never the audio. Each branch has its own gain-reduction row; "
      "BLEND is constant power.",
      "The NAM IN switch is off by default (the NAM stage is skipped); with no model or on a load error the NAM stage passes the "
      "signal through."};
  return r;
}

} // namespace FairyTapes::Doggystyle::Ui
