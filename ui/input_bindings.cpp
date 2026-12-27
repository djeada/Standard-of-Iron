#include "input_bindings.h"

#include <QJSEngine>
#include <QKeySequence>
#include <QQmlEngine>
#include <QVariantMap>
#include <Qt>

#include <array>

#include "app/core/user_settings.h"

namespace UserSettings = App::Core::UserSettings;

namespace {

constexpr char kUnboundToken[] = "None";

constexpr char kAlternateSuffix[] = "|alt";

struct RenamedAction {
  const char* legacy_id;
  const char* current_id;
};

constexpr std::array<RenamedAction, 2> k_renamed_actions{
    {{"rts.camera_orbit_left", "rts.camera_tilt_down"},
     {"rts.camera_orbit_right", "rts.camera_tilt_up"}}};

constexpr int kModifierMask =
    Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

struct NamedModifier {
  Qt::KeyboardModifier modifier;
  const char* name;
};

constexpr std::array<NamedModifier, 4> k_modifier_names{{{Qt::ControlModifier, "Ctrl"},
                                                         {Qt::AltModifier, "Alt"},
                                                         {Qt::ShiftModifier, "Shift"},
                                                         {Qt::MetaModifier, "Meta"}}};

struct NamedButton {
  Qt::MouseButton button;
  const char* name;
};

constexpr std::array<NamedButton, 5> k_button_names{
    {{Qt::LeftButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Left")},
     {Qt::RightButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Right")},
     {Qt::MiddleButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Middle")},
     {Qt::BackButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Back")},
     {Qt::ForwardButton, QT_TRANSLATE_NOOP("InputBindings", "Mouse Forward")}}};

struct NamedBareKey {
  Qt::Key key;
  const char* name;
};

constexpr std::array<NamedBareKey, 5> k_bare_modifier_keys{{{Qt::Key_Shift, "Shift"},
                                                            {Qt::Key_Control, "Ctrl"},
                                                            {Qt::Key_Alt, "Alt"},
                                                            {Qt::Key_AltGr, "AltGr"},
                                                            {Qt::Key_Meta, "Meta"}}};

struct ShiftedDigit {
  int symbol;
  int digit;
};

constexpr std::array<ShiftedDigit, 10> k_shifted_digits{
    {{Qt::Key_Exclam, Qt::Key_1},
     {Qt::Key_At, Qt::Key_2},
     {Qt::Key_NumberSign, Qt::Key_3},
     {Qt::Key_Dollar, Qt::Key_4},
     {Qt::Key_Percent, Qt::Key_5},
     {Qt::Key_AsciiCircum, Qt::Key_6},
     {Qt::Key_Ampersand, Qt::Key_7},
     {Qt::Key_Asterisk, Qt::Key_8},
     {Qt::Key_ParenLeft, Qt::Key_9},
     {Qt::Key_ParenRight, Qt::Key_0}}};

auto modifiers_to_string(int modifiers) -> QString {
  QString text;
  for (const auto& entry : k_modifier_names) {
    if ((modifiers & entry.modifier) != 0) {
      text += QString::fromLatin1(entry.name) + QLatin1Char('+');
    }
  }
  return text;
}

auto modifiers_from_string(const QString& text) -> int {
  int modifiers = 0;
  const auto parts = text.split(QLatin1Char('+'), Qt::SkipEmptyParts);
  for (const QString& part : parts) {
    for (const auto& entry : k_modifier_names) {
      if (part.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
        modifiers |= entry.modifier;
      }
    }
  }
  return modifiers;
}

auto key_combination_to_int(const QKeySequence& sequence) -> int {
  if (sequence.count() != 1) {
    return 0;
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  return sequence[0].toCombined();
#else
  return sequence[0];
#endif
}

auto sequence_from_combined(int combined) -> QKeySequence {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  return QKeySequence(QKeyCombination::fromCombined(combined));
#else
  return QKeySequence(combined);
#endif
}

} // namespace

InputBindings* InputBindings::m_instance = nullptr;

InputBindings::InputBindings(QObject* parent)
    : QObject(parent) {
  // Connected before anything else can be, so every listener to the signal
  // already sees the new revision.
  connect(this, &InputBindings::bindings_changed, this, [this]() { ++m_revision; });
  load_stored_bindings();
}

void InputBindings::load_stored_bindings() {
  for (const auto& renamed : k_renamed_actions) {
    const QString legacy = QString::fromLatin1(renamed.legacy_id);
    const QString current = QString::fromLatin1(renamed.current_id);
    const QString carried = UserSettings::load_input_binding(legacy);
    if (carried.isEmpty()) {
      continue;
    }
    if (UserSettings::load_input_binding(current).isEmpty()) {
      UserSettings::save_input_binding(current, carried);
    }
    UserSettings::save_input_binding(legacy, QString());
  }

  for (const ActionSpec& spec : catalog()) {
    for (int slot = 0; slot < kSlotCount; ++slot) {
      const QString key = storage_key(spec.id, slot);
      const QString stored = UserSettings::load_input_binding(key);
      if (stored.isEmpty()) {
        continue;
      }
      if (stored == QLatin1String(kUnboundToken)) {
        m_overrides.insert(key, QString());
        continue;
      }
      const Chord chord = parse(stored);
      if (!chord.is_valid()) {
        qWarning() << "Ignoring unreadable saved binding for" << key << stored;
        continue;
      }
      m_overrides.insert(key, format(chord));
    }
  }
}

auto InputBindings::instance() -> InputBindings* {
  if (m_instance == nullptr) {
    m_instance = new InputBindings();
  }
  return m_instance;
}

auto InputBindings::create(QQmlEngine* engine,
                           QJSEngine* scriptEngine) -> InputBindings* {
  Q_UNUSED(engine)
  Q_UNUSED(scriptEngine)
  auto* bindings = instance();
  QQmlEngine::setObjectOwnership(bindings, QQmlEngine::CppOwnership);
  return bindings;
}

auto InputBindings::spec_for(const QString& action_id) const -> const ActionSpec* {
  for (const ActionSpec& spec : catalog()) {
    if (spec.id == action_id) {
      return &spec;
    }
  }
  return nullptr;
}

auto InputBindings::is_slot(int slot) -> bool {
  return slot >= 0 && slot < kSlotCount;
}

auto InputBindings::storage_key(const QString& action_id, int slot) -> QString {
  return slot == Alternate ? action_id + QLatin1String(kAlternateSuffix) : action_id;
}

auto InputBindings::default_in(const ActionSpec& spec, int slot) -> QString {
  return slot == Alternate ? spec.default_alternate : spec.default_shortcut;
}

auto InputBindings::shortcut_for(const QString& action_id, int slot) const -> QString {
  if (!is_slot(slot)) {
    return {};
  }
  const auto* spec = spec_for(action_id);
  return spec != nullptr ? shortcut_in(*spec, slot) : QString();
}

auto InputBindings::shortcut_in(const ActionSpec& spec, int slot) const -> QString {
  const auto it = m_overrides.constFind(storage_key(spec.id, slot));
  return it == m_overrides.cend() ? default_in(spec, slot) : it.value();
}

auto InputBindings::display_shortcut_for(const QString& action_id,
                                         int slot) const -> QString {
  return describe(shortcut_for(action_id, slot));
}

auto InputBindings::default_shortcut_for(const QString& action_id,
                                         int slot) const -> QString {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr || !is_slot(slot)) {
    return {};
  }
  return default_in(*spec, slot);
}

auto InputBindings::contexts_overlap(const QString& lhs, const QString& rhs) -> bool {
  return lhs == rhs || lhs == QLatin1String(kContextGlobal) ||
         rhs == QLatin1String(kContextGlobal);
}

auto InputBindings::conflicts_for(const QString& action_id,
                                  const QString& shortcut,
                                  int slot) const -> QStringList {
  QStringList conflicts;
  const ActionSpec* subject = spec_for(action_id);
  const Chord chord = parse(shortcut);
  if (subject == nullptr || !chord.is_valid() || !is_slot(slot)) {
    return conflicts;
  }

  // Report the other slot of the same command first, then other commands
  // in catalogue order. Both slots of a command count as one conflict.
  const auto collides = [&](const ActionSpec& spec) {
    for (int candidate = 0; candidate < kSlotCount; ++candidate) {
      if (&spec == subject && candidate == slot) {
        continue;
      }
      if (parse(shortcut_in(spec, candidate)) == chord) {
        return true;
      }
    }
    return false;
  };
  if (collides(*subject)) {
    conflicts.append(action_id);
  }
  for (const auto& other : catalog()) {
    if (&other != subject && contexts_overlap(subject->context, other.context) &&
        collides(other)) {
      conflicts.append(other.id);
    }
  }
  return conflicts;
}

auto InputBindings::assign(const QString& action_id,
                           const QString& shortcut,
                           int slot) -> bool {
  return bind(action_id, shortcut, slot, false);
}

void InputBindings::assign_overriding(const QString& action_id,
                                      const QString& shortcut,
                                      int slot) {
  bind(action_id, shortcut, slot, true);
}

auto InputBindings::bind(const QString& action_id,
                         const QString& shortcut,
                         int slot,
                         bool replace) -> bool {
  const auto chord = parse(shortcut);
  if (!is_slot(slot) || !chord.is_valid() || spec_for(action_id) == nullptr) {
    return false;
  }
  const auto conflicts = conflicts_for(action_id, shortcut, slot);
  if (!replace && !conflicts.isEmpty()) {
    return false;
  }
  for (const auto& conflict : conflicts) {
    for (int candidate = 0; candidate < kSlotCount; ++candidate) {
      if (conflict == action_id && candidate == slot) {
        continue;
      }
      if (parse(shortcut_for(conflict, candidate)) == chord) {
        store(conflict, candidate, {});
      }
    }
  }
  store(action_id, slot, format(chord));
  emit bindings_changed();
  return true;
}

void InputBindings::clear_binding(const QString& action_id, int slot) {
  if (spec_for(action_id) == nullptr || !is_slot(slot)) {
    return;
  }
  store(action_id, slot, QString());
  emit bindings_changed();
}

void InputBindings::reset_action(const QString& action_id) {
  if (spec_for(action_id) == nullptr) {
    return;
  }
  int removed = 0;
  for (int slot = 0; slot < kSlotCount; ++slot) {
    const QString key = storage_key(action_id, slot);
    if (m_overrides.remove(key) == 0) {
      continue;
    }
    UserSettings::save_input_binding(key, QString());
    ++removed;
  }
  if (removed == 0) {
    return;
  }
  emit bindings_changed();
}

void InputBindings::reload_from_settings() {
  m_overrides.clear();
  load_stored_bindings();
  emit bindings_changed();
}

void InputBindings::reset_to_defaults() {
  if (m_overrides.isEmpty()) {
    return;
  }
  m_overrides.clear();
  UserSettings::clear_input_bindings();
  emit bindings_changed();
}

void InputBindings::store(const QString& action_id, int slot, const QString& shortcut) {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr || !is_slot(slot)) {
    return;
  }
  const QString key = storage_key(action_id, slot);

  if (shortcut == default_in(*spec, slot)) {
    m_overrides.remove(key);
    UserSettings::save_input_binding(key, QString());
    return;
  }

  m_overrides.insert(key, shortcut);
  UserSettings::save_input_binding(
      key, shortcut.isEmpty() ? QString::fromLatin1(kUnboundToken) : shortcut);
}

auto InputBindings::actions() const -> QVariantList {
  QVariantList list;
  list.reserve(catalog().size());
  for (const ActionSpec& spec : catalog()) {
    const QString shortcut = shortcut_in(spec, Primary);
    const QString alternate = shortcut_in(spec, Alternate);
    QVariantMap entry;
    entry[QStringLiteral("id")] = spec.id;
    entry[QStringLiteral("context")] = spec.context;
    entry[QStringLiteral("category")] = spec.category;
    entry[QStringLiteral("name")] = spec.name;
    entry[QStringLiteral("description")] = spec.description;
    entry[QStringLiteral("shortcut")] = shortcut;
    entry[QStringLiteral("displayShortcut")] = describe(shortcut);
    entry[QStringLiteral("defaultShortcut")] = spec.default_shortcut;
    entry[QStringLiteral("unbound")] = shortcut.isEmpty();
    entry[QStringLiteral("conflicts")] = conflicts_for(spec.id, shortcut, Primary);
    entry[QStringLiteral("alternate")] = alternate;
    entry[QStringLiteral("displayAlternate")] = describe(alternate);
    entry[QStringLiteral("defaultAlternate")] = spec.default_alternate;
    entry[QStringLiteral("alternateUnbound")] = alternate.isEmpty();
    entry[QStringLiteral("alternateConflicts")] =
        conflicts_for(spec.id, alternate, Alternate);
    entry[QStringLiteral("isDefault")] =
        shortcut == spec.default_shortcut && alternate == spec.default_alternate;
    list.append(entry);
  }
  return list;
}

auto InputBindings::has_conflicts() const -> bool {
  for (const ActionSpec& spec : catalog()) {
    for (int slot = 0; slot < kSlotCount; ++slot) {
      if (!conflicts_for(spec.id, shortcut_in(spec, slot), slot).isEmpty()) {
        return true;
      }
    }
  }
  return false;
}

auto InputBindings::is_default() const -> bool {
  return m_overrides.isEmpty();
}

auto InputBindings::actions_for_key(int key,
                                    int modifiers,
                                    const QString& context) const -> QStringList {
  return matching_actions({.key = key, .modifiers = modifiers}, context);
}

auto InputBindings::actions_for_mouse(int button,
                                      int modifiers,
                                      const QString& context) const -> QStringList {
  return matching_actions({.mouse_button = button, .modifiers = modifiers}, context);
}

auto InputBindings::matching_actions(Chord input,
                                     const QString& context) const -> QStringList {
  if (!input.is_valid()) {
    return {};
  }
  input.modifiers &= kModifierMask;
  QStringList exact;
  QStringList fallback;
  for (const auto& spec : catalog()) {
    if (!contexts_overlap(spec.context, context)) {
      continue;
    }
    for (int slot = 0; slot < kSlotCount; ++slot) {
      const auto binding = parse(shortcut_in(spec, slot));
      if (binding.key != input.key || binding.mouse_button != input.mouse_button ||
          (binding.modifiers != 0 && binding.modifiers != input.modifiers)) {
        continue;
      }
      auto& matches = binding.modifiers == input.modifiers ? exact : fallback;
      if (matches.contains(spec.id)) {
        continue;
      }
      if (spec.contextual) {
        matches.prepend(spec.id);
      } else {
        matches.append(spec.id);
      }
    }
  }
  return exact.isEmpty() ? fallback : exact;
}

auto InputBindings::canonical_key_for(const QString& action_id) const -> int {
  const ActionSpec* spec = spec_for(action_id);
  if (spec == nullptr) {
    return 0;
  }
  return parse(spec->default_shortcut).key;
}

auto InputBindings::control_group_of(const QString& action_id) -> int {
  const QLatin1String prefix(kControlGroupPrefix);
  if (!action_id.startsWith(prefix)) {
    return 0;
  }
  bool ok = false;
  const int group = action_id.mid(prefix.size()).toInt(&ok);
  return ok && group >= 1 && group <= kControlGroupCount ? group : 0;
}

auto InputBindings::digit_row_key(int key, quint32 native_scan_code) -> int {
  if (key >= Qt::Key_0 && key <= Qt::Key_9) {
    return key;
  }
#if defined(Q_OS_WIN)
  constexpr quint32 k_first_digit_scan_code = 2;
#elif defined(Q_OS_MACOS)
  constexpr quint32 k_first_digit_scan_code = 0;
#else
  constexpr quint32 k_first_digit_scan_code = 10;
#endif
  if (k_first_digit_scan_code != 0 && native_scan_code >= k_first_digit_scan_code &&
      native_scan_code < k_first_digit_scan_code + 10) {
    const auto offset = static_cast<int>(native_scan_code - k_first_digit_scan_code);
    return offset == 9 ? Qt::Key_0 : Qt::Key_1 + offset;
  }
  for (const auto& entry : k_shifted_digits) {
    if (entry.symbol == key) {
      return entry.digit;
    }
  }
  return key;
}

auto InputBindings::grave_row_key(int key, quint32 native_scan_code) -> int {
#if defined(Q_OS_WIN)
  constexpr quint32 k_grave_scan_code = 41;
#elif defined(Q_OS_MACOS)
  constexpr quint32 k_grave_scan_code = 0;
#else
  constexpr quint32 k_grave_scan_code = 49;
#endif
  const bool grave_position =
      k_grave_scan_code != 0 && native_scan_code == k_grave_scan_code;
  return grave_position || key == Qt::Key_AsciiTilde ? Qt::Key_QuoteLeft : key;
}

auto InputBindings::is_modifier_key(int key) -> bool {
  for (const auto& entry : k_bare_modifier_keys) {
    if (key == entry.key) {
      return true;
    }
  }
  return false;
}

auto InputBindings::encode_key(int key, int modifiers) -> QString {
  if (key == 0) {
    return {};
  }
  Chord chord;
  chord.key = key;

  chord.modifiers = is_modifier_key(key) ? 0 : (modifiers & kModifierMask);
  return format(chord);
}

auto InputBindings::encode_mouse(int button, int modifiers) -> QString {
  if (button == 0) {
    return {};
  }
  Chord chord;
  chord.mouse_button = button;
  chord.modifiers = modifiers & kModifierMask;
  return format(chord);
}

auto InputBindings::format(const Chord& chord) -> QString {
  if (!chord.is_valid()) {
    return {};
  }

  if (chord.mouse_button != 0) {
    for (const auto& entry : k_button_names) {
      if (chord.mouse_button == static_cast<int>(entry.button)) {
        return modifiers_to_string(chord.modifiers) + QString::fromLatin1(entry.name);
      }
    }
    return {};
  }

  for (const auto& entry : k_bare_modifier_keys) {
    if (chord.key == entry.key) {
      return QString::fromLatin1(entry.name);
    }
  }

  const QString text = sequence_from_combined(chord.key | chord.modifiers)
                           .toString(QKeySequence::PortableText);
  return text;
}

auto InputBindings::parse(const QString& shortcut) -> Chord {
  Chord chord;
  const QString text = shortcut.trimmed();
  if (text.isEmpty() ||
      text.compare(QLatin1String(kUnboundToken), Qt::CaseInsensitive) == 0) {
    return chord;
  }

  const int mouse_index = text.indexOf(QLatin1String("Mouse"), 0, Qt::CaseInsensitive);
  if (mouse_index >= 0) {
    const QString button_text = text.mid(mouse_index).trimmed();
    for (const auto& entry : k_button_names) {
      if (button_text.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
        chord.mouse_button = entry.button;
        chord.modifiers = modifiers_from_string(text.left(mouse_index));
        return chord;
      }
    }
    return {};
  }

  for (const auto& entry : k_bare_modifier_keys) {
    if (text.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
      chord.key = entry.key;
      return chord;
    }
  }

  const int combined = key_combination_to_int(
      QKeySequence::fromString(text, QKeySequence::PortableText));
  if (combined == 0) {
    return {};
  }
  chord.key = combined & ~kModifierMask;
  chord.modifiers = combined & kModifierMask;
  if (chord.key == 0 || chord.key == Qt::Key_unknown) {
    return {};
  }
  return chord;
}

auto InputBindings::describe(const QString& shortcut) -> QString {
  const Chord chord = parse(shortcut);
  if (!chord.is_valid()) {
    return tr("Unbound");
  }
  if (chord.mouse_button != 0) {
    for (const auto& entry : k_button_names) {
      if (chord.mouse_button == static_cast<int>(entry.button)) {
        return modifiers_to_string(chord.modifiers) + tr(entry.name);
      }
    }
    return shortcut;
  }
  for (const auto& entry : k_bare_modifier_keys) {
    if (chord.key == entry.key) {
      return shortcut;
    }
  }
  return sequence_from_combined(chord.key | chord.modifiers)
      .toString(QKeySequence::NativeText);
}
