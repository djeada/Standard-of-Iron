#include "picture.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Miniatures {

namespace {

// The sun stands to the right and a little in front: the shadow of a point falls this
// far to the left, and this far up the picture, for every pixel it is above the ground.
constexpr qreal k_shadow_left = 0.62;
constexpr qreal k_shadow_up = 0.10;
constexpr int k_shadow_alpha = 118;
// How far boots and corners reach out over the line the thing stands on.
constexpr int k_toes = 9;
constexpr int k_shadow_blur = 5;

auto cut_out(const Shot& shot) -> QImage {
  QImage figure = shot.on_dark.convertToFormat(QImage::Format_ARGB32);
  const QImage light = shot.on_light.convertToFormat(QImage::Format_ARGB32);
  for (int y = 0; y < figure.height(); ++y) {
    auto* row = reinterpret_cast<QRgb*>(figure.scanLine(y));
    const auto* other = reinterpret_cast<const QRgb*>(light.constScanLine(y));
    for (int x = 0; x < figure.width(); ++x) {
      row[x] = is_figure(row[x], other[x]) ? (row[x] | 0xff000000U) : 0U;
    }
  }
  return figure.convertToFormat(QImage::Format_ARGB32_Premultiplied)
      .scaled(figure.size() / shot.samples,
              Qt::IgnoreAspectRatio,
              Qt::SmoothTransformation);
}

// Where the light falls stays; what colour it falls on goes.
auto bare_plaster(const QImage& painted) -> QImage {
  QImage bare = painted.convertToFormat(QImage::Format_ARGB32);
  constexpr float k_shade[3] = {150.0F, 128.0F, 102.0F};
  constexpr float k_light[3] = {250.0F, 241.0F, 220.0F};
  for (int y = 0; y < bare.height(); ++y) {
    auto* row = reinterpret_cast<QRgb*>(bare.scanLine(y));
    for (int x = 0; x < bare.width(); ++x) {
      const float grey = static_cast<float>(qGray(row[x])) / 255.0F;
      const float light = std::pow(grey, 0.62F);
      int tone[3];
      for (int i = 0; i < 3; ++i) {
        tone[i] = static_cast<int>(std::lerp(k_shade[i], k_light[i], light));
      }
      row[x] = qRgba(tone[0], tone[1], tone[2], qAlpha(row[x]));
    }
  }
  return bare.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

auto soften(const QImage& image) -> QImage {
  const QSize small(std::max(1, image.width() / k_shadow_blur),
                    std::max(1, image.height() / k_shadow_blur));
  return image.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
      .scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

auto shadow_of(const QImage& figure, const QPoint& feet) -> QImage {
  QImage dark = figure;
  QPainter tint(&dark);
  tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
  tint.fillRect(dark.rect(), QColor(44, 24, 30, k_shadow_alpha));
  tint.end();

  QImage fallen(figure.size(), QImage::Format_ARGB32_Premultiplied);
  fallen.fill(Qt::transparent);
  QPainter painter(&fallen);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  // Up in the figure becomes left and a little up along the ground.
  painter.translate(feet);
  painter.setTransform(QTransform(1.0, 0.0, k_shadow_left, k_shadow_up, 0.0, 0.0),
                       true);
  painter.translate(-feet);
  painter.drawImage(0, 0, dark);
  painter.end();
  return soften(fallen);
}

auto drawn_bounds(const QImage& image) -> QRect {
  QRect bounds;
  for (int y = 0; y < image.height(); ++y) {
    const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
    for (int x = 0; x < image.width(); ++x) {
      if (qAlpha(row[x]) > 2) {
        bounds |= QRect(x, y, 1, 1);
      }
    }
  }
  return bounds;
}

// Strikes pieces off along jagged lines. The torn edge shows the pale wood, and the
// pieces lie flat on the ground beside the thing.
auto break_off(const QImage& whole, int pieces) -> QImage {
  static const std::array<QPolygonF, k_most_broken> k_cuts{{{{-0.1, -0.1},
                                                             {0.44, -0.1},
                                                             {0.36, 0.12},
                                                             {0.25, 0.10},
                                                             {0.19, 0.28},
                                                             {-0.1, 0.36}},
                                                            {{1.1, 0.18},
                                                             {0.80, 0.26},
                                                             {0.71, 0.44},
                                                             {0.60, 0.47},
                                                             {0.72, 0.60},
                                                             {0.80, 0.74},
                                                             {1.1, 0.80}},
                                                            {{0.44, -0.1},
                                                             {0.36, 0.12},
                                                             {0.50, 0.24},
                                                             {0.47, 0.36},
                                                             {0.60, 0.47},
                                                             {0.71, 0.44},
                                                             {0.80, 0.26},
                                                             {1.1, 0.18},
                                                             {1.1, -0.1}},
                                                            {{-0.1, 0.36},
                                                             {0.19, 0.28},
                                                             {0.30, 0.44},
                                                             {0.26, 0.60},
                                                             {0.41, 0.72},
                                                             {0.36, 1.1},
                                                             {-0.1, 1.1}}}};
  struct Place {
    double x;
    double y;
    double turn;
  };
  static constexpr std::array<Place, k_most_broken> k_places{{{-0.20, 0.95, 24.0},
                                                              {1.16, 0.93, -38.0},
                                                              {1.06, 0.99, 24.0},
                                                              {-0.02, 1.00, -20.0}}};

  const QRectF box = drawn_bounds(whole);
  const auto on_the_thing = [&box](const QPolygonF& cut) {
    return QTransform(box.width(), 0, 0, box.height(), box.x(), box.y()).map(cut);
  };
  QImage rest = whole;
  QPainterPath gone;
  QImage picture(whole.size(), QImage::Format_ARGB32_Premultiplied);
  picture.fill(Qt::transparent);
  QPainter ground(&picture);
  ground.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  for (int i = 0; i < std::clamp(pieces, 0, k_most_broken); ++i) {
    const auto index = static_cast<std::size_t>(i);
    const QPolygonF cut = on_the_thing(k_cuts.at(index));
    QPainterPath piece;
    piece.addPolygon(cut);
    piece.closeSubpath();

    const Place& place = k_places.at(index);
    const QPointF middle = cut.intersected(QPolygonF(box)).boundingRect().center();
    ground.save();
    ground.translate(box.x() + (place.x * box.width()),
                     box.y() + (place.y * box.height()));
    ground.scale(0.62, 0.30);
    ground.rotate(place.turn);
    ground.translate(-middle);
    ground.setClipPath(piece);
    ground.drawImage(0, 0, whole);
    ground.restore();

    QPainter knife(&rest);
    knife.setRenderHint(QPainter::Antialiasing);
    knife.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    knife.strokePath(piece, QPen(QColor(206, 176, 128), box.width() * 0.045));
    gone = gone.united(piece);
  }
  // Cut in one go: where two pieces met, two soft edges would leave a hair.
  QPainter knife(&rest);
  knife.setRenderHint(QPainter::Antialiasing);
  knife.setCompositionMode(QPainter::CompositionMode_DestinationOut);
  knife.fillPath(gone, Qt::black);
  knife.end();
  ground.drawImage(0, 0, rest);
  return picture;
}

} // namespace

auto is_figure(QRgb on_dark, QRgb on_light) -> bool {
  constexpr int k_same = 9;
  return std::abs(qRed(on_dark) - qRed(on_light)) <= k_same &&
         std::abs(qGreen(on_dark) - qGreen(on_light)) <= k_same &&
         std::abs(qBlue(on_dark) - qBlue(on_light)) <= k_same;
}

auto finish_pair(const Shot& shot, int broken) -> Pair {
  const QImage whole = cut_out(shot);
  const QImage painted = broken > 0 ? break_off(whole, broken) : whole;
  const QImage bare = bare_plaster(painted);
  // A thing stands on its foremost edge, whatever its middle is.
  const QPoint feet(shot.feet.x(), drawn_bounds(whole).bottom() - k_toes);
  const QImage shadow = shadow_of(painted, feet);

  const QRect bounds = drawn_bounds(painted) | drawn_bounds(shadow);
  if (bounds.isEmpty()) {
    return {};
  }
  const int half =
      std::max({feet.x() - bounds.left(), bounds.right() + 1 - feet.x(), 1});
  const QRect kept(
      feet.x() - half, bounds.top(), 2 * half, feet.y() + k_below_feet - bounds.top());

  const auto on_its_shadow = [&](const QImage& figure) {
    QImage picture(kept.size(), QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.drawImage(-kept.topLeft(), shadow);
    painter.drawImage(-kept.topLeft(), figure);
    return picture;
  };
  return {.painted = on_its_shadow(painted), .bare = on_its_shadow(bare)};
}

auto finish_sign(const Shot& shot) -> QImage {
  const QImage painted = cut_out(shot);
  return painted.copy(drawn_bounds(painted));
}

} // namespace Miniatures
