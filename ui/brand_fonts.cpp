
#include "ui/brand_fonts.h"

#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QStringList>

#include <utility>

#include "utils/resource_utils.h"

namespace Ui::BrandFonts {

namespace {

struct Registry {
  QStringList families;
  bool loaded{false};
};

auto registry() -> Registry& {
  static Registry state;
  return state;
}

auto font_directory() -> QString {
  return Utils::Resources::resolve_resource_path(QStringLiteral(":/assets/fonts"));
}

} // namespace

auto register_bundled() -> QStringList {
  Registry& state = registry();
  if (state.loaded) {
    return state.families;
  }

  if (QGuiApplication::instance() == nullptr) {
    qWarning("Ui::BrandFonts::register_bundled() called before QGuiApplication exists");
    return {};
  }

  state.loaded = true;

  const QDir dir(font_directory());
  if (!dir.exists()) {
    qWarning("bundled fonts missing: %s", qUtf8Printable(dir.path()));
    return state.families;
  }

  const QStringList files = dir.entryList(
      {QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files, QDir::Name);
  for (const QString& file : files) {
    const int id = QFontDatabase::addApplicationFont(dir.filePath(file));
    if (id < 0) {
      qWarning("failed to register bundled font: %s", qUtf8Printable(file));
      continue;
    }
    for (const QString& family : QFontDatabase::applicationFontFamilies(id)) {
      if (!state.families.contains(family)) {
        state.families.append(family);
      }
    }
  }

  // None of the faces has Arabic letters. Without a substitute of ours Qt would take
  // whatever the machine has, or draw boxes.
  const QString arabic = QStringLiteral("Noto Naskh Arabic");
  if (state.families.contains(arabic)) {
    for (const QString& family : std::as_const(state.families)) {
      if (family != arabic) {
        QFont::insertSubstitution(family, arabic);
      }
    }
  }

  if (state.families.isEmpty()) {
    qWarning("no bundled fonts registered from %s", qUtf8Printable(dir.path()));
  }
  return state.families;
}

auto title_family() -> QString {

  static const QStringList preference = {
      QStringLiteral("Standard Iron Display"),
      QStringLiteral("EB Garamond"),
  };

  const QStringList registered = register_bundled();
  for (const QString& candidate : preference) {
    if (registered.contains(candidate)) {
      return candidate;
    }
  }

  return QStringLiteral("serif");
}

} // namespace Ui::BrandFonts
