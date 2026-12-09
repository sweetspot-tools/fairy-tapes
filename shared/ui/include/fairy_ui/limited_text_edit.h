// Fairy Tapes shared UI: a one-line text field that stops at a character limit while typing (the tape labels).
// Escape cancels (cancelled() turns true and the field reports nothing to keep), Enter or leaving the field confirms.
// Characters are Unicode code points of the UTF-8 text, not bytes.
//
// How the limit is kept (platformTextDidChange, after every change made in the field):
// - VSTGUI's generic field (Linux, and Windows when asked for): the extra characters are taken back with synthetic
//   Backspace key presses sent through the frame, so the field's own editor removes them and keeps its cursor and
//   selection consistent. Setting a shorter text from outside would leave its cursor past the end (it then draws out of
//   bounds). After typing, the cursor stands right after what was inserted, so Backspace removes just that: typing in
//   the middle of a full field drops the typed character, not the last one.
// - Native fields (Windows, macOS): the text is set again, cut to the limit.
#pragma once

#include "vstgui/lib/controls/ctextedit.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace FairyTapes::Ui {

// Code points in UTF-8 text (bytes that are not continuation bytes).
inline std::size_t utf8Length(std::string_view s) {
  std::size_t n = 0;
  for (char ch : s)
    if ((static_cast<unsigned char>(ch) & 0xC0u) != 0x80u) ++n;
  return n;
}

// The first `maxChars` code points of UTF-8 text (never splits a character).
inline std::string utf8Prefix(std::string_view s, std::size_t maxChars) {
  std::size_t n = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    if ((static_cast<unsigned char>(s[i]) & 0xC0u) != 0x80u) {
      if (n == maxChars) return std::string(s.substr(0, i));
      ++n;
    }
  }
  return std::string(s);
}

class LimitedTextEdit : public VSTGUI::CTextEdit {
public:
  LimitedTextEdit(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag, VSTGUI::UTF8StringPtr txt,
                  std::size_t maxChars);

  std::size_t maxChars() const { return maxChars_; }
  bool cancelled() const { return cancelled_; }
  // The editing is abandoned: what was typed is not to be kept (the owner closes the field).
  void cancel() { cancelled_ = true; }

  // Cut to the limit. Do not call it while the field is being edited: VSTGUI's generic field is not safe with a text
  // set from outside that is shorter than where its cursor stands.
  void setText(const VSTGUI::UTF8String& txt) override;
  void onKeyboardEvent(VSTGUI::KeyboardEvent& event) override;

protected:
  ~LimitedTextEdit() noexcept override = default;
  void platformOnKeyboardEvent(VSTGUI::KeyboardEvent& event) override;
  void platformTextDidChange() override;

private:
  std::size_t maxChars_;
  bool cancelled_ = false;
  bool trimming_ = false;
};

} // namespace FairyTapes::Ui
