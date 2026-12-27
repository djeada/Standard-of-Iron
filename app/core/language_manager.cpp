#include "app/core/language_manager.h"

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <qcoreapplication.h>
#include <qglobal.h>
#include <qobject.h>
#include <qtmetamacros.h>
#include <qtranslator.h>

#include <string_view>

#include "app/core/user_settings.h"
#include "game/mods/mod_registry.h"
#include "game/util/asset_text.h"

namespace {

// An application translator installed last takes priority in Qt. Limit its
// vocabulary to game content so packs cannot rewrite controls or dialogs.
class ModTranslator final : public QTranslator {
public:
  ModTranslator(const QString& language, QObject* parent)
      : QTranslator(parent)
      , m_language(language) {}
  [[nodiscard]] auto isEmpty() const -> bool override { return false; }
  [[nodiscard]] auto translate(const char* context,
                               const char* text,
                               const char*,
                               int) const -> QString override {
    if (context == nullptr || text == nullptr) {
      return {};
    }
    const std::string_view scope(context);
    if (scope == Game::Util::k_missions_context ||
        scope == Game::Util::k_units_context || scope == Game::Util::k_maps_context ||
        scope == Game::Util::k_nations_context) {
      return Game::Mods::registry().translate(m_language, QString::fromUtf8(text));
    }
    return {};
  }

private:
  const QString m_language;
};

struct Language {
  const char* code;
  const char* locale;
  const char* display_name;
};

constexpr Language k_languages[] = {
    {"en", "en_us", "English"},
    {"de", "de_de", "Deutsch (German)"},
    {"es", "es_es", "Español (España)"},
    {"pt_br", "pt_br", "Português (Brasil)"},
    {"ar", "ar", "العربية (Arabic)"},
    {"tr", "tr_tr", "Türkçe (Turkish)"},
    {"pl", "pl_pl", "Polski (Polish)"},
    {"ru", "ru_ru", "Русский (Russian)"},
    {"fr", "fr_fr", "Français (French)"},
    {"it", "it_it", "Italiano (Italian)"},
};

auto layout_direction_for(const QString& language) -> Qt::LayoutDirection {
  return language == QLatin1String("ar") ? Qt::RightToLeft : Qt::LeftToRight;
}

} // namespace

LanguageManager::LanguageManager(QObject* parent)
    : QObject(parent)
    , m_current_language("en")
    , m_translator(new QTranslator(this)) {
  for (const auto& language : k_languages) {
    m_available_languages << QString::fromLatin1(language.code);
  }

#ifndef DEFAULT_LANG
#define DEFAULT_LANG "en"
#endif

  QString startup_language = normalize_language_code(QString(DEFAULT_LANG));
  if (const auto saved_language = App::Core::UserSettings::load_language();
      saved_language.has_value()) {
    const auto code = normalize_language_code(*saved_language);
    if (m_available_languages.contains(code)) {
      startup_language = code;
    }
  }

  if (m_available_languages.contains(startup_language)) {
    load_language(startup_language, false);
  } else {
    load_language("en", false);
  }
}

LanguageManager::~LanguageManager() = default;

auto LanguageManager::current_language() const -> QString {
  return m_current_language;
}

auto LanguageManager::available_languages() const -> QStringList {
  return m_available_languages;
}

void LanguageManager::set_language(const QString& requested) {
  const auto language = normalize_language_code(requested);
  if (!m_available_languages.contains(language)) {
    return;
  }
  if (language == m_current_language) {
    if (m_language_is_temporary) {
      App::Core::UserSettings::save_language(language);
      m_language_is_temporary = false;
    }
    return;
  }

  load_language(language, true);
}

auto LanguageManager::apply_temporary_language(const QString& language) -> bool {
  const QString code = normalize_language_code(language);
  if (!m_available_languages.contains(code)) {
    qWarning().noquote()
        << QStringLiteral("Ignoring unsupported language override \"%1\" (available: "
                          "%2); keeping \"%3\".")
               .arg(language,
                    m_available_languages.join(QStringLiteral(", ")),
                    m_current_language);
    return false;
  }
  if (code != m_current_language && !load_language(code, false)) {
    return false;
  }
  m_language_is_temporary = true;
  qInfo().noquote() << "Language" << code
                    << "applied for this session only; the saved choice is kept.";
  return true;
}

auto LanguageManager::is_language_temporary() const -> bool {
  return m_language_is_temporary;
}

auto LanguageManager::normalize_language_code(const QString& language) -> QString {
  QString code = language.trimmed().toLower();
  code.replace(QLatin1Char('-'), QLatin1Char('_'));
  for (const auto& entry : k_languages) {
    if (code == QLatin1String(entry.locale)) {
      return QString::fromLatin1(entry.code);
    }
  }
  return code;
}

auto LanguageManager::load_language(const QString& language, bool persist) -> bool {
  QCoreApplication::removeTranslator(m_translator);

  const QString qm_file = QString(":/translations/app_%1.qm").arg(language);

  if (!m_translator->load(qm_file)) {
    qWarning() << "Failed to load translation catalogue" << qm_file
               << "- is the build's lrelease step wired up?";
    return false;
  }

  if (m_mod_translator != nullptr) {
    QCoreApplication::removeTranslator(m_mod_translator);
    delete m_mod_translator;
    m_mod_translator = nullptr;
  }
  QCoreApplication::installTranslator(m_translator);
  if (Game::Mods::registry().has_active_mods()) {
    m_mod_translator = new ModTranslator(language, this);
    QCoreApplication::installTranslator(m_mod_translator);
  }
  QGuiApplication::setLayoutDirection(layout_direction_for(language));
  m_current_language = language;
  m_language_is_temporary = false;
  if (persist) {
    App::Core::UserSettings::save_language(language);
  }
  qInfo() << "Language changed to:" << language;
  emit language_changed();
  return true;
}

auto LanguageManager::language_display_name(const QString& language) -> QString {
  const auto code = normalize_language_code(language);
  for (const auto& entry : k_languages) {
    if (code == QLatin1String(entry.code)) {
      return QString::fromUtf8(entry.display_name);
    }
  }
  return language;
}
