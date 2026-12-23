#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QImage>
#include <QPainter>

#include <algorithm>

#include "game/visuals/tactical_palette.h"
#include "ui/icon_art.h"
#include "unit_marks.h"

namespace {

constexpr int k_size = 48;
constexpr int k_samples = 4;
constexpr int k_canvas = k_size * k_samples;

// Store the pigment as straight RGB, including at the antialiased edge. The
// alpha channel alone describes the shape of the mark.
auto save_mark(const QDir& directory, const QString& name, const QImage& mask) -> bool {
  QImage icon =
      mask.scaled(k_size, k_size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
          .convertToFormat(QImage::Format_ARGB32);
  for (int y = 0; y < icon.height(); ++y) {
    auto* row = reinterpret_cast<QRgb*>(icon.scanLine(y));
    for (int x = 0; x < icon.width(); ++x) {
      row[x] = (row[x] & 0xff000000U) | Game::Visuals::k_command_gold;
    }
  }
  return icon.save(directory.filePath(name + QStringLiteral(".png")));
}

} // namespace

auto main(int argc, char** argv) -> int {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() != 2 || !QDir().mkpath(args[1])) {
    qCritical() << "Usage: icon_export OUTPUT_DIRECTORY";
    return 1;
  }
  const QDir output(args[1]);
  QImage mask(k_canvas, k_canvas, QImage::Format_ARGB32_Premultiplied);
  const auto palette = Ui::IconArt::monochrome_palette(Qt::white);
  // The QML registry uses these filenames for the corresponding HUD marks.
  const QMap<QString, QString> aliases = {{"defend_mode", "guard"},
                                          {"human_player", "human"},
                                          {"ai_player", "ai"},
                                          {"troop_count", "population"}};
  for (const QString& name : QStringList{"gold",
                                         "food",
                                         "wood",
                                         "stone",
                                         "iron",
                                         "human_player",
                                         "ai_player",
                                         "troop_count",
                                         "defeated",
                                         "attack_mode",
                                         "defend_mode",
                                         "hold_mode",
                                         "patrol_mode",
                                         "divide_mode",
                                         "join_mode",
                                         "formation_mode",
                                         "build_mode",
                                         "heal_mode",
                                         "collect_mode",
                                         "rally_mode",
                                         "deliver_mode",
                                         "aura_mode",
                                         "stop_mode",
                                         "run_mode",
                                         "gate_mode",
                                         "auto_gather_mode",
                                         "repair_mode",
                                         "dismantle_mode",
                                         "roll_stones_mode",
                                         "cross_raft_mode"}) {
    const auto id = aliases.value(name, name.section(QStringLiteral("_mode"), 0, 0));
    if (Ui::IconArt::find(id) == nullptr) {
      qCritical() << "Missing drawing for" << id;
      return 1;
    }
    mask.fill(Qt::transparent);
    QPainter painter(&mask);
    Ui::IconArt::paint(painter, id, mask.rect(), palette);
    painter.end();
    if (!save_mark(output, name, mask)) {
      qCritical() << "Cannot write" << name;
      return 1;
    }
  }

  const auto units = unit_marks();
  for (auto it = units.cbegin(); it != units.cend(); ++it) {
    mask.fill(Qt::transparent);
    QPainter painter(&mask);
    painter.setRenderHint(QPainter::Antialiasing);
    // Leave the same two-unit border on the longest side of every portrait.
    const auto bounds = it.value().boundingRect();
    const qreal scale =
        k_canvas * (Ui::IconArt::k_design_grid - 4.0) /
        (Ui::IconArt::k_design_grid * std::max(bounds.width(), bounds.height()));
    painter.translate(k_canvas / 2.0, k_canvas / 2.0);
    painter.scale(scale, scale);
    painter.translate(-bounds.center());
    painter.fillPath(it.value(), Qt::white);
    painter.end();
    if (!save_mark(output, it.key(), mask)) {
      qCritical() << "Cannot write" << it.key();
      return 1;
    }
  }
  return 0;
}
