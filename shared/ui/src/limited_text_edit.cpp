// Fairy Tapes shared UI: the text field with a character limit (see fairy_ui/limited_text_edit.h).
#include "fairy_ui/limited_text_edit.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/common/generictextedit.h"
#include "vstgui/lib/platform/iplatformframecallback.h"
#include "vstgui/lib/platform/iplatformtextedit.h"

namespace FairyTapes::Ui {

using namespace VSTGUI;

LimitedTextEdit::LimitedTextEdit(const CRect& size, IControlListener* listener, int32_t tag, UTF8StringPtr txt,
                                 std::size_t maxChars)
    : CTextEdit(size, listener, tag, nullptr), maxChars_(maxChars) {
  setText(UTF8String(txt ? txt : ""));
}

void LimitedTextEdit::setText(const UTF8String& txt) {
  if (utf8Length(txt.getString()) <= maxChars_) CTextEdit::setText(txt);
  else CTextEdit::setText(UTF8String(utf8Prefix(txt.getString(), maxChars_)));
}

void LimitedTextEdit::onKeyboardEvent(KeyboardEvent& event) {
  if (event.type == EventType::KeyDown && event.virt == VirtualKey::Escape) cancelled_ = true;
  CTextEdit::onKeyboardEvent(event);
}

void LimitedTextEdit::platformOnKeyboardEvent(KeyboardEvent& event) {
  if (event.type == EventType::KeyDown && event.virt == VirtualKey::Escape) cancelled_ = true;
  CTextEdit::platformOnKeyboardEvent(event);
}

// Called by the platform field after its text changed (the generic field: after the key event that changed it, through
// CFrame::doAfterEventProcessing; native fields: on their change notification).
void LimitedTextEdit::platformTextDidChange() {
  if (trimming_ || !platformControl) return;   // our own Backspaces: the loop below checks again
  const SharedPointer<IPlatformTextEdit> field = platformControl;
  std::size_t length = utf8Length(field->getText().getString());
  if (length > maxChars_) {
    trimming_ = true;
    auto* frameCallback = dynamic_cast<IPlatformFrameCallback*>(getFrame());
    if (dynamic_cast<GenericTextEdit*>(field.get()) && frameCallback) {
      // The generic (STB) field: Backspace before the cursor, as many times as needed, through the frame as a key from
      // the window would come (its keyboard hook takes it). One at a time, counting again: a character outside the
      // Basic Multilingual Plane is two UTF-16 units for the field (only a paste can bring one, and Linux has none).
      // Bounded: each press removes at most one unit, and a press that removes nothing stops the loop.
      CBaseObjectGuard guard(this);
      for (std::size_t guardPresses = 4 * length; length > maxChars_ && guardPresses > 0; --guardPresses) {
        KeyboardEvent press(EventType::KeyDown);
        press.virt = VirtualKey::Back;
        frameCallback->platformOnEvent(press);
        if (platformControl != field) break;   // the field closed meanwhile
        const std::size_t now = utf8Length(field->getText().getString());
        if (now >= length && !press.consumed) break;
        length = now;
      }
    } else {
      // A native field (Win32, Cocoa): its own control keeps a consistent cursor when the text is set.
      field->setText(UTF8String(utf8Prefix(field->getText().getString(), maxChars_)));
    }
    trimming_ = false;
  }
  if (platformControl) CTextEdit::platformTextDidChange();
}

} // namespace FairyTapes::Ui
