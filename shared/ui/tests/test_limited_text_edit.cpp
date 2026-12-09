/** Fairy Tapes · shared UI — the text field with a character limit, in a real VSTGUI frame on an X11 window.
 *
 *  The window part runs only under Xvfb: ctest starts it with `xvfb-run ... --xvfb` (shared/ui/CMakeLists.txt). Without
 *  that argument, or without a display, it checks the UTF-8 helpers and exits with 77 (skipped). Focusing the field makes
 *  VSTGUI create its generic text field (the STB editor, as in a Linux host); key presses go through the frame as the X11
 *  window would send them, and the frame is drawn after each step (the generic field draws its cursor from its state:
 *  an inconsistent cursor reads out of bounds, which an AddressSanitizer build reports). */
#include "fairy_ui/limited_text_edit.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformframecallback.h"
#include "vstgui/lib/platform/iplatformtextedit.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_x11.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <xcb/xcb.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace FairyTapes::Ui;
using namespace VSTGUI;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)
#define CHECK_TEXT(field, expected) do { const std::string got_ = (field).text(); if (got_ != (expected)) { std::fprintf(stderr, "  FAIL [%s:%d]: text \"%s\", expected \"%s\"\n", __FILE__, __LINE__, got_.c_str(), std::string(expected).c_str()); ++g_failed; } } while (0)

constexpr std::size_t kMax = 14;

void test_utf8_helpers() {
  CHECK(utf8Length("") == 0);
  CHECK(utf8Length("abc") == 3);
  CHECK(utf8Length("caf\xC3\xA9") == 4);            // é: two bytes, one character
  CHECK(utf8Length("\xF0\x9F\x8E\xB5x") == 2);      // a four-byte character
  CHECK(utf8Prefix("abcdef", 3) == "abc");
  CHECK(utf8Prefix("abc", 14) == "abc");
  CHECK(utf8Prefix("\xC3\xA9\xC3\xA9\xC3\xA9", 2) == "\xC3\xA9\xC3\xA9");   // never half a character
  CHECK(utf8Prefix("ab", 0).empty());
}

void test_set_text_is_cut() {
  auto f = owned(new LimitedTextEdit(CRect(0, 0, 100, 20), nullptr, 1, "0123456789ABCDEFGH", kMax));
  CHECK(f->getText().getString() == "0123456789ABCD");
  f->setText("\xC3\xA9" "0123456789ABCDEF");
  CHECK(f->getText().getString() == "\xC3\xA9" "0123456789ABC");
  CHECK(!f->cancelled());
}

// The host's run loop, reduced to what the X11 frame registers: nothing is ever run (no X events, no timers).
class FakeRunLoop : public IRunLoop, public AtomicReferenceCounted {
public:
  bool registerEventHandler(int, IEventHandler*) override { return true; }
  bool unregisterEventHandler(IEventHandler*) override { return true; }
  bool registerTimer(uint64_t, ITimerHandler*) override { return true; }
  bool unregisterTimer(ITimerHandler*) override { return true; }
};

struct Listener : IControlListener {
  int changes = 0;
  std::string last;
  void valueChanged(CControl* c) override {
    ++changes;
    if (auto* t = dynamic_cast<CTextLabel*>(c)) last = t->getText().getString();
  }
};

// A frame on an Xvfb window with one limited field.
class Harness {
public:
  explicit Harness(uint32_t parentWindow) {
    frame_ = new CFrame(CRect(0, 0, 320, 80), nullptr);
    X11::FrameConfig config;
    config.runLoop = owned(new FakeRunLoop());
    // As the plug-in editors do: the factory holds the run loop before the frame opens (X11's RunLoop::init uses it).
    if (auto* lf = getPlatformFactory().asLinuxFactory())
      if (!lf->getRunLoop()) lf->setRunLoop(config.runLoop);
    ok_ = frame_->open(reinterpret_cast<void*>(static_cast<uintptr_t>(parentWindow)), PlatformType::kX11EmbedWindowID,
                       &config);
  }
  ~Harness() {
    if (frame_) frame_->close();
  }
  bool ok() const { return ok_; }

  // A new field holding `text`, focused: the generic platform field is created with all of it selected.
  void openField(const char* text, CHoriTxtAlign align = kCenterText) {
    if (field_) {
      frame_->setFocusView(nullptr);
      frame_->removeView(field_, true);
    }
    field_ = new LimitedTextEdit(CRect(10, 20, 250, 44), &listener_, 9000, text, kMax);
    field_->setFont(makeOwned<CFontDesc>("Arial", 13, kBoldFace));
    field_->setHoriAlign(align);
    frame_->addView(field_);
    frame_->setFocusView(field_);
    draw();
  }

  LimitedTextEdit* field() const { return field_; }
  bool editing() const { return field_ && field_->getPlatformTextEdit(); }
  std::string text() const {
    auto p = field_ ? field_->getPlatformTextEdit() : nullptr;
    return p ? p->getText().getString() : std::string("<no platform field>");
  }

  void key(VirtualKey v, Modifiers mods = {}) {
    KeyboardEvent e(EventType::KeyDown);
    e.virt = v;
    e.modifiers = mods;
    send(e);
  }
  void type(char32_t c) {
    KeyboardEvent e(EventType::KeyDown);
    e.character = c;
    send(e);
  }
  void typeAscii(const char* s) {
    for (; *s; ++s) type(static_cast<char32_t>(static_cast<unsigned char>(*s)));
  }
  void left(int n) {
    for (int i = 0; i < n; ++i) key(VirtualKey::Left);
  }

  Listener listener_;

private:
  // As the X11 window does: the frame's platform callback, then a redraw.
  void send(KeyboardEvent& e) {
    dynamic_cast<IPlatformFrameCallback*>(frame_)->platformOnEvent(e);
    KeyboardEvent up(EventType::KeyUp);
    up.character = e.character;
    up.virt = e.virt;
    up.modifiers = e.modifiers;
    dynamic_cast<IPlatformFrameCallback*>(frame_)->platformOnEvent(up);
    draw();
  }
  void draw() {
    if (auto ctx = COffscreenContext::create(frame_->getViewSize().getSize())) {
      ctx->beginDraw();
      frame_->drawRect(ctx, frame_->getViewSize());
      ctx->endDraw();
    }
  }

  CFrame* frame_ = nullptr;
  LimitedTextEdit* field_ = nullptr;
  bool ok_ = false;
};

void test_typing_stops_at_the_end(Harness& h) {
  h.openField("");
  CHECK(h.editing());
  h.typeAscii("0123456789ABCDEFG");   // 17 typed, 14 kept
  CHECK_TEXT(h, "0123456789ABCD");
  h.type('X');
  CHECK_TEXT(h, "0123456789ABCD");
}

void test_typing_in_the_middle_drops_the_typed_character(Harness& h) {
  h.openField("0123456789ABCD");
  h.key(VirtualKey::End);   // drop the selection, cursor at the end
  h.left(10);               // cursor after "0123"
  h.type('Z');
  CHECK_TEXT(h, "0123456789ABCD");
  // The cursor stayed where it was (after "0123"): a Backspace removes the '3', a typed char goes there.
  h.key(VirtualKey::Back);
  CHECK_TEXT(h, "012456789ABCD");
  h.type('Q');
  CHECK_TEXT(h, "012Q456789ABCD");
  h.type('R');   // full again: dropped
  CHECK_TEXT(h, "012Q456789ABCD");
}

void test_replacing_a_selection_when_full(Harness& h) {
  h.openField("0123456789ABCD");   // all selected on opening
  h.type('x');
  CHECK_TEXT(h, "x");
  h.openField("0123456789ABCD");
  h.key(VirtualKey::End);
  h.key(VirtualKey::Left, Modifiers(ModifierKey::Shift));   // select "D"
  h.key(VirtualKey::Left, Modifiers(ModifierKey::Shift));   // select "CD"
  h.type('y');
  CHECK_TEXT(h, "0123456789ABy");
  h.type('z');
  CHECK_TEXT(h, "0123456789AByz");
  h.type('!');
  CHECK_TEXT(h, "0123456789AByz");
}

void test_backspace_after_being_blocked(Harness& h) {
  h.openField("");
  h.typeAscii("abcdefghijklmn");
  h.typeAscii("op");   // blocked
  CHECK_TEXT(h, "abcdefghijklmn");
  h.key(VirtualKey::Back);
  CHECK_TEXT(h, "abcdefghijklm");
  h.type('Z');
  CHECK_TEXT(h, "abcdefghijklmZ");
  h.key(VirtualKey::Home);
  h.key(VirtualKey::Delete);
  CHECK_TEXT(h, "bcdefghijklmZ");
}

void test_non_ascii_counts_as_one(Harness& h) {
  h.openField("");
  h.typeAscii("0123456789ABC");
  h.type(U'é');   // é: the 14th character (two UTF-8 bytes)
  CHECK_TEXT(h, "0123456789ABC\xC3\xA9");
  h.type(U'ñ');   // ñ: blocked
  CHECK_TEXT(h, "0123456789ABC\xC3\xA9");
  h.key(VirtualKey::Home);
  h.type(U'ü');   // ü at the start: blocked, the end is kept
  CHECK_TEXT(h, "0123456789ABC\xC3\xA9");
}

void test_left_aligned_field(Harness& h) {
  h.openField("0123456789ABCD", kLeftText);
  h.key(VirtualKey::End);
  h.left(1);
  h.type('W');
  CHECK_TEXT(h, "0123456789ABCD");
  h.key(VirtualKey::Back);
  CHECK_TEXT(h, "0123456789ABD");
}

void test_enter_confirms_and_escape_cancels(Harness& h) {
  h.openField("old");   // closing the previous field may report it: count from here
  h.listener_.changes = 0;
  h.listener_.last.clear();
  h.typeAscii("0123456789ABCDEFGH");
  h.key(VirtualKey::Return);
  CHECK(!h.editing());
  CHECK(!h.field()->cancelled());
  CHECK(h.listener_.changes == 1);
  CHECK(h.listener_.last == "0123456789ABCD");
  CHECK(h.field()->getText().getString() == "0123456789ABCD");

  h.openField("keep");
  h.listener_.changes = 0;
  h.listener_.last.clear();
  h.typeAscii("gone");
  h.key(VirtualKey::Escape);
  CHECK(!h.editing());
  CHECK(h.field()->cancelled());
  CHECK(h.field()->getText().getString() == "keep");
  CHECK(h.listener_.changes == 0);
}

uint32_t rootWindow(xcb_connection_t* c) {
  const xcb_setup_t* setup = xcb_get_setup(c);
  const xcb_screen_iterator_t it = xcb_setup_roots_iterator(setup);
  return it.data ? it.data->root : 0;
}
} // namespace

int main(int argc, char** argv) {
  test_utf8_helpers();

  bool underXvfb = false;
  for (int i = 1; i < argc; ++i)
    if (std::strcmp(argv[i], "--xvfb") == 0) underXvfb = true;
  const char* display = std::getenv("DISPLAY");
  if (!underXvfb || !display || !*display) {
    if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
    std::puts("test_limited_text_edit: window part skipped (run it with xvfb-run ... --xvfb)");
    return 77;
  }

  VSTGUI::init(nullptr);
  test_set_text_is_cut();

  // A window to embed into: the root window of the (virtual) display.
  xcb_connection_t* conn = xcb_connect(nullptr, nullptr);
  if (!conn || xcb_connection_has_error(conn)) {
    std::fprintf(stderr, "cannot connect to the X display %s\n", display);
    return 1;
  }
  {
    Harness h(rootWindow(conn));
    CHECK(h.ok());
    if (h.ok()) {
      test_typing_stops_at_the_end(h);
      test_typing_in_the_middle_drops_the_typed_character(h);
      test_replacing_a_selection_when_full(h);
      test_backspace_after_being_blocked(h);
      test_non_ascii_counts_as_one(h);
      test_left_aligned_field(h);
      test_enter_confirms_and_escape_cancels(h);
    }
  }
  xcb_disconnect(conn);
  VSTGUI::exit();

  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("test_limited_text_edit: ok");
  return 0;
}
