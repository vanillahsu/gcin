// McBopomofo's engine for the gcin module. This does what McBopomofo.cpp does
// in fcitx5-mcbopomofo: it keeps the input state that KeyHandler returns, turns
// it into text to commit, a composing buffer and a page of candidates, and
// handles the keys while the candidates are shown.
//
// States gcin has no window for (associated phrases, dictionary services, the
// feature and date menus, number and ICU input) are left at once for the
// composing buffer, so a key can never leave the input method in one of them.

#include "mcbopomofo-core.h"

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <typeinfo>
#include <vector>

#include "Engine/Mandarin/Mandarin.h"
#include "KeyHandler.h"
#include "LanguageModelLoader.h"
#include "Log.h"

namespace gcin_mcbopomofo {
extern std::string data_dir, user_dir;
}

using namespace McBopomofo;
using Formosa::Mandarin::BopomofoKeyboardLayout;

namespace {

// the strings of zh_TW.po in fcitx5-mcbopomofo
class KeyHandlerStrings : public KeyHandler::LocalizedStrings {
 public:
  std::string cursorIsBetweenSyllables(const std::string &prev, const std::string &next) override {
    return "游標在「" + prev + "」與「" + next + "」之間";
  }
  std::string syllablesRequired(size_t n) override { return "至少需要選取" + std::to_string(n) + "個字"; }
  std::string syllablesMaximum(size_t n) override { return "最多只能選取" + std::to_string(n) + "個字"; }
  std::string phraseAlreadyExists() override { return "詞庫已經有這個詞"; }
  std::string pressEnterToAddThePhrase() override { return "請按 Enter 加入自訂詞庫"; }
  std::string markedWithSyllablesAndStatus(const std::string &marked, const std::string &reading,
                                           const std::string &status) override {
    return "選取了「" + marked + "」，注音「" + reading + "」：" + status;
  }
  std::string bopomofoFontAnnotationModeTooltip(bool variants, bool pua) override {
    if (variants && pua)
      return "注音字型模式：組字區含有破音字選擇字元及個別注音標記";
    if (variants)
      return "注音字型模式：組字區含有破音字選擇字元";
    if (pua)
      return "注音字型模式：組字區含有個別注音標記";
    return "注音字型破音字標記模式開啟";
  }
  std::string markingNotAvailableInFontAnnotationMode() override {
    return "注音字型破音字標記模式開啟時，不能增加新詞";
  }
};

class LoaderStrings : public LanguageModelLoader::LocalizedStrings {
 public:
  std::string userPhraseFileHeader() override {
    return "# 手動加詞資料檔\n#\n# 每行一個詞，後面接注音，音節之間用「-」連接，例如：\n#\n"
           "#   小麥注音 ㄒㄧㄠˇ-ㄇㄞˋ-ㄓㄨˋ-ㄧㄣ\n#\n# 以「#」開頭的行是註解。\n\n";
  }
  std::string excludedPhraseFileHeader() override {
    return "# 手動刪詞資料檔\n#\n# 每行一個不要出現的詞，後面接注音，音節之間用「-」連接，例如：\n#\n"
           "#   家祠 ㄐㄧㄚ-ㄘˊ\n#\n# 以「#」開頭的行是註解。\n\n";
  }
};

size_t utf8_chars(const std::string &s, size_t bytes) {
  size_t n = 0;
  for (size_t i = 0; i < bytes && i < s.size(); i++)
    if ((static_cast<unsigned char>(s[i]) & 0xc0) != 0x80)
      n++;
  return n;
}

bool is_unsupported(InputState *s) {
  return dynamic_cast<InputStates::AssociatedPhrases *>(s) ||
         dynamic_cast<InputStates::AssociatedPhrasesPlain *>(s) ||
         dynamic_cast<InputStates::SelectingDictionary *>(s) ||
         dynamic_cast<InputStates::ShowingCharInfo *>(s) ||
         dynamic_cast<InputStates::SelectingFeature *>(s) ||
         dynamic_cast<InputStates::SelectingDateMacro *>(s) ||
         dynamic_cast<InputStates::CustomMenu *>(s) ||
         dynamic_cast<InputStates::NumberInput *>(s) ||
         dynamic_cast<InputStates::IcuTransformInput *>(s) ||
         dynamic_cast<InputStates::Big5 *>(s);
}

}  // namespace

// characters of the private use areas, which the fonts do not have, as the
// Apple logo data.txt gives for ㄆㄧㄥˊ-ㄍㄨㄛˇ
static bool has_private_use(const std::string &s) {
  for (size_t i = 0; i < s.size();) {
    unsigned char b = s[i];
    size_t n = b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
    if (i + n > s.size())
      break;
    uint32_t c = n == 1 ? b : b & (0x7f >> n);
    for (size_t k = 1; k < n; k++)
      c = (c << 6) | (s[i + k] & 0x3f);
    if ((c >= 0xe000 && c <= 0xf8ff) || c >= 0xf0000)
      return true;
    i += n;
  }
  return false;
}

struct McbCore {
  std::shared_ptr<LanguageModelLoader> loader;
  std::shared_ptr<KeyHandler> handler;
  std::unique_ptr<InputState> state = std::make_unique<InputStates::Empty>();
  std::string commit, taken;
  std::string selection_keys = "123456789";
  size_t page = 0, highlight = 0;  // highlight counts from the first candidate

  KeyHandler::StateCallback callback() {
    return [this](std::unique_ptr<InputState> next) { enter_any(std::move(next)); };
  }

  void enter_any(std::unique_ptr<InputState> next) {
    if (auto *seq = dynamic_cast<InputStates::StateSequence *>(next.get())) {
      for (auto &s : seq->states)
        enter(std::move(s));
    } else {
      enter(std::move(next));
    }
  }

  void enter(std::unique_ptr<InputState> next) {
    if (is_unsupported(next.get())) {
      auto inputting = handler->buildInputtingState();
      if (inputting->composingBuffer.empty()) {
        handler->reset();
        state = std::make_unique<InputStates::Empty>();
      } else {
        state = std::move(inputting);
      }
      return;
    }
    if (dynamic_cast<InputStates::EmptyIgnoringPrevious *>(next.get())) {
      state = std::make_unique<InputStates::Empty>();
      return;
    }
    if (dynamic_cast<InputStates::Empty *>(next.get())) {
      // as fcitx5-mcbopomofo does, leaving the buffer for Empty commits it
      if (auto *prev = dynamic_cast<InputStates::NotEmpty *>(state.get()))
        commit += prev->composingBuffer;
      state = std::move(next);
      return;
    }
    if (auto *c = dynamic_cast<InputStates::Committing *>(next.get())) {
      commit += c->text;
      state = std::make_unique<InputStates::Empty>();
      return;
    }
    if (auto *c = dynamic_cast<InputStates::ChoosingCandidate *>(next.get())) {
      page = 0;
      highlight = 0;
      // the punctuation lists are left as they are
      if (typeid(*c) == typeid(InputStates::ChoosingCandidate)) {
        std::vector<InputStates::ChoosingCandidate::Candidate> shown;
        for (const auto &cand : c->candidates)
          if (!has_private_use(cand.value))
            shown.push_back(cand);
        if (!shown.empty() && shown.size() != c->candidates.size())
          next = std::make_unique<InputStates::ChoosingCandidate>(c->composingBuffer, c->cursorIndex,
                                                                   c->originalCursor, std::move(shown));
      }
    }
    state = std::move(next);
  }

  InputStates::ChoosingCandidate *choosing() {
    return dynamic_cast<InputStates::ChoosingCandidate *>(state.get());
  }

  size_t per_page() const { return selection_keys.empty() ? 9 : selection_keys.size(); }

  void select(size_t index) {
    auto *c = choosing();
    if (!c || index >= c->candidates.size())
      return;
    // the callback replaces the state that holds the candidate
    auto candidate = c->candidates[index];
    size_t original = c->originalCursor;
    handler->candidateSelected(candidate, original, callback());
  }

  void to_page(size_t p) {
    page = p;
    highlight = page * per_page();
  }

  void next_page() {
    auto *c = choosing();
    if (!c)
      return;
    size_t pages = (c->candidates.size() + per_page() - 1) / per_page();
    to_page(page + 1 < pages ? page + 1 : 0);
  }

  void prev_page() {
    auto *c = choosing();
    if (!c)
      return;
    size_t pages = (c->candidates.size() + per_page() - 1) / per_page();
    to_page(page > 0 ? page - 1 : (pages ? pages - 1 : 0));
  }

  void move_highlight(int by) {
    auto *c = choosing();
    if (!c || c->candidates.empty())
      return;
    if (by < 0 && highlight > 0)
      highlight--;
    else if (by > 0 && highlight + 1 < c->candidates.size())
      highlight++;
    page = highlight / per_page();
  }

  // every key is used while the candidates are shown
  void candidate_key(const Key &key, int name) {
    auto *c = choosing();
    auto *punctuation = dynamic_cast<InputStates::ChoosingPunctuationList *>(c);
    auto error = [] {};

    if (name == MCB_KEY_ASCII && !key.ctrlPressed && key.ascii) {
      size_t i = selection_keys.find(key.ascii);
      if (i != std::string::npos) {
        if (page * per_page() + i < c->candidates.size())
          select(page * per_page() + i);
        return;
      }
    }

    // Shift with Left or Right moves where the candidates replace the buffer
    if (!punctuation && key.shiftPressed &&
        (key.name == Key::KeyName::LEFT || key.name == Key::KeyName::RIGHT)) {
      size_t cursor = handler->candidateCursorIndex();
      if (key.name == Key::KeyName::LEFT && cursor > 0)
        cursor--;
      else if (key.name == Key::KeyName::RIGHT)
        cursor++;
      handler->setCandidateCursorIndex(cursor);
      auto inputting = handler->buildInputtingState();
      enter(handler->buildChoosingCandidateState(inputting.get(), handler->candidateCursorIndex()));
      return;
    }

    if (key.ascii == Key::RETURN) {
      select(highlight);
      return;
    }

    if (key.ascii == Key::ESC || key.ascii == Key::BACKSPACE) {
      if (punctuation)
        handler->candidatePanelPunctuationListCancelled(punctuation->originalCursor, callback());
      else
        handler->candidatePanelCancelled(c->originalCursor, callback());
      return;
    }

    if (punctuation &&
        handler->candidatePanelPunctuationMaybeEntered(key, punctuation->originalCursor, callback()))
      return;

    switch (name) {
      case MCB_KEY_RIGHT:
        move_highlight(1);
        return;
      case MCB_KEY_LEFT:
        move_highlight(-1);
        return;
      case MCB_KEY_DOWN:
      case MCB_KEY_PAGE_DOWN:
        next_page();
        return;
      case MCB_KEY_UP:
      case MCB_KEY_PAGE_UP:
        prev_page();
        return;
      default:
        break;
    }
    if (key.ascii == Key::SPACE) {
      next_page();
      return;
    }

    handler->handleCandidateKeyForTraditionalBopomofoIfRequired(
        key, [this] { select(highlight); }, callback(), error);
  }
};

static Key make_key(int name, int ascii, int shift, int ctrl, int numpad) {
  switch (name) {
    case MCB_KEY_ASCII:
      return Key::asciiKey(static_cast<char>(ascii), shift, ctrl, numpad);
    case MCB_KEY_LEFT:
      return Key::namedKey(Key::KeyName::LEFT, shift, ctrl);
    case MCB_KEY_RIGHT:
      return Key::namedKey(Key::KeyName::RIGHT, shift, ctrl);
    case MCB_KEY_UP:
      return Key::namedKey(Key::KeyName::UP, shift, ctrl);
    case MCB_KEY_DOWN:
      return Key::namedKey(Key::KeyName::DOWN, shift, ctrl);
    case MCB_KEY_HOME:
      return Key::namedKey(Key::KeyName::HOME, shift, ctrl);
    case MCB_KEY_END:
      return Key::namedKey(Key::KeyName::END, shift, ctrl);
    default:
      return Key::namedKey(Key::KeyName::UNKNOWN, shift, ctrl);
  }
}

// An exception must not leave the daemon, which every application waits for.
#define GUARD(core, fallback, body)                                   \
  try {                                                               \
    body                                                              \
  } catch (const std::exception &e) {                                 \
    FCITX_MCBOPOMOFO_ERROR() << e.what();                             \
    if (core) {                                                       \
      (core)->state = std::make_unique<InputStates::Empty>();         \
      if ((core)->handler) (core)->handler->reset();                  \
    }                                                                 \
    return fallback;                                                  \
  }

extern "C" {

McbCore *mcb_new(const char *data_dir, const char *user_dir) {
  McbCore *core = nullptr;
  try {
    gcin_mcbopomofo::data_dir = data_dir;
    gcin_mcbopomofo::user_dir = user_dir;
    core = new McbCore;
    core->loader = std::make_shared<LanguageModelLoader>(std::make_unique<LoaderStrings>());
    core->loader->loadModelForMode(InputMode::McBopomofo);
    core->handler = std::make_shared<KeyHandler>(core->loader->getLM(), core->loader->getVariantAnnotator(),
                                                 core->loader, std::make_unique<KeyHandlerStrings>());
    core->handler->setInputMode(InputMode::McBopomofo);
    core->handler->setKeyboardLayout(BopomofoKeyboardLayout::StandardLayout());
    // gcin has no window for them
    core->handler->setAssociatedPhrasesEnabled(false);
    return core;
  } catch (const std::exception &e) {
    FCITX_MCBOPOMOFO_ERROR() << e.what();
    delete core;
    return nullptr;
  }
}

void mcb_free(McbCore *core) { delete core; }

void mcb_set_layout(McbCore *core, const char *name) {
  std::string n = name ? name : "";
  const BopomofoKeyboardLayout *layout = BopomofoKeyboardLayout::StandardLayout();
  if (n == "et")
    layout = BopomofoKeyboardLayout::ETenLayout();
  else if (n == "hsu")
    layout = BopomofoKeyboardLayout::HsuLayout();
  else if (n == "et26")
    layout = BopomofoKeyboardLayout::ETen26Layout();
  else if (n == "ibm")
    layout = BopomofoKeyboardLayout::IBMLayout();
  else if (n == "pinyin" || n == "pinyin-no-tone")
    layout = BopomofoKeyboardLayout::HanyuPinyinLayout();
  core->handler->setKeyboardLayout(layout);
}

void mcb_set_selection_keys(McbCore *core, const char *keys) {
  core->selection_keys = keys && *keys ? keys : "123456789";
}

void mcb_default_options(McbOptions *o) {
  *o = McbOptions();
  o->choose_candidate_using_space = 1;
}

void mcb_set_options(McbCore *core, const McbOptions *o) {
  static const KeyHandlerCtrlEnter ctrl_enter[MCB_CTRL_ENTER_N] = {
    KeyHandlerCtrlEnter::Disabled,
    KeyHandlerCtrlEnter::OutputBpmfReadings,
    KeyHandlerCtrlEnter::OutputHTMLRubyText,
    KeyHandlerCtrlEnter::OutputHanyuPinyin,
    KeyHandlerCtrlEnter::OutputTaiwanBrailleUnicode,
    KeyHandlerCtrlEnter::OutputTaiwanBrailleAscii,
  };
  KeyHandler *h = core->handler.get();
  h->setChooseCandidateUsingSpace(o->choose_candidate_using_space);
  h->setSelectPhraseAfterCursorAsCandidate(o->select_phrase_after_cursor);
  h->setMoveCursorAfterSelection(o->move_cursor_after_selection);
  h->setEscKeyClearsEntireComposingBuffer(o->esc_clears_buffer);
  h->setKeepInvalidSyllableForFurtherInput(o->keep_invalid_syllable);
  h->setPutLowercaseLettersToComposingBuffer(o->put_lowercase_to_buffer);
  h->setHalfWidthPunctuationEnabled(o->half_width_punctuation);
  h->setRepeatedPunctuationToSelectCandidateEnabled(o->repeated_punctuation_selects);
  int c = o->ctrl_enter;
  h->setCtrlEnterKeyBehavior(ctrl_enter[c >= 0 && c < MCB_CTRL_ENTER_N ? c : 0]);
}

int mcb_key(McbCore *core, int name, int ascii, int shift, int ctrl, int numpad) {
  GUARD(core, 1, {
    Key key = make_key(name, ascii, shift, ctrl, numpad);
    if (core->choosing()) {
      core->candidate_key(key, name);
      return 1;
    }
    return core->handler->handle(key, core->state.get(), core->callback(), [] {}) ? 1 : 0;
  })
}

const char *mcb_take_commit(McbCore *core) {
  core->taken = std::move(core->commit);
  core->commit.clear();
  return core->taken.c_str();
}

int mcb_is_empty(McbCore *core) { return dynamic_cast<InputStates::NotEmpty *>(core->state.get()) == nullptr; }

const char *mcb_buffer(McbCore *core, int *cursor) {
  *cursor = 0;
  auto *s = dynamic_cast<InputStates::NotEmpty *>(core->state.get());
  if (!s)
    return "";
  // McBopomofo counts the cursor in bytes
  *cursor = static_cast<int>(utf8_chars(s->composingBuffer, s->cursorIndex));
  return s->composingBuffer.c_str();
}

const char *mcb_tooltip(McbCore *core) {
  auto *s = dynamic_cast<InputStates::NotEmpty *>(core->state.get());
  return s ? s->tooltip.c_str() : "";
}

int mcb_candidate_count(McbCore *core) {
  auto *c = core->choosing();
  if (!c)
    return 0;
  size_t start = core->page * core->per_page();
  if (start >= c->candidates.size())
    return 0;
  return static_cast<int>(std::min(core->per_page(), c->candidates.size() - start));
}

const char *mcb_candidate(McbCore *core, int index) {
  auto *c = core->choosing();
  size_t i = core->page * core->per_page() + index;
  if (!c || index < 0 || i >= c->candidates.size())
    return "";
  return c->candidates[i].value.c_str();
}

int mcb_candidate_highlight(McbCore *core) {
  return static_cast<int>(core->highlight) - static_cast<int>(core->page * core->per_page());
}

int mcb_has_prev_page(McbCore *core) { return core->choosing() && core->page > 0; }

int mcb_has_next_page(McbCore *core) {
  auto *c = core->choosing();
  return c && (core->page + 1) * core->per_page() < c->candidates.size();
}

void mcb_prev_page(McbCore *core) { core->prev_page(); }
void mcb_next_page(McbCore *core) { core->next_page(); }

void mcb_select(McbCore *core, int index) {
  GUARD(core, , {
    if (index >= 0)
      core->select(core->page * core->per_page() + index);
  })
}

void mcb_flush(McbCore *core) {
  GUARD(core, , {
    if (!mcb_is_empty(core))
      core->handler->handleForceCommitAndReset(core->callback());
    core->handler->reset();
    core->state = std::make_unique<InputStates::Empty>();
  })
}

void mcb_reset(McbCore *core) {
  core->handler->reset();
  core->state = std::make_unique<InputStates::Empty>();
}

void mcb_reload_user_phrases(McbCore *core) {
  GUARD(core, , { core->loader->reloadUserModelsIfNeeded(); })
}

}  // extern "C"
