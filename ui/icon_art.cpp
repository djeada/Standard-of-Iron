#include "icon_art.h"

#include <QHash>
#include <QPainter>
#include <QRectF>
#include <QStringView>

#include <algorithm>
#include <utility>

namespace Ui::IconArt {

namespace {

using S = Stroke;

auto fill(QString path, Tone tone) -> Stroke {
  return Stroke{std::move(path), tone, true, 0.0F};
}

auto line(QString path, Tone tone, float width) -> Stroke {
  return Stroke{std::move(path), tone, false, width};
}

auto pick_head() -> Stroke {
  return fill(QStringLiteral("M9.4 2.8 Q15.2 1.4 21 5.6 L19.2 8.4 Q14.6 4.8 10.4 5.8 "
                             "Z"),
              Tone::Metal);
}

auto pick_haft() -> Stroke {
  return line(QStringLiteral("M13.8 5.2 L6.4 19.8"), Tone::Metal, 2.4F);
}

auto boulder_body(Tone tone) -> Stroke {
  return fill(QStringLiteral("M2.6 21.6 L5.2 16.2 L10.4 14.4 L16.4 16.8 L18.2 21.6 Z"),
              tone);
}

auto build_catalog() -> std::vector<Art> {
  std::vector<Art> catalog;

  const auto add = [&catalog](const char* id, std::vector<Stroke> strokes) {
    catalog.push_back(Art{QString::fromLatin1(id), std::move(strokes)});
  };

  // Small marks are cut from one colour. The inner contours of a filled path
  // are transparent (odd-even fill), so they read on iron and on selected keys.
  const auto mark = [&add](const char* id, const char* path) {
    add(id, {fill(QString::fromLatin1(path), Tone::Metal)});
  };

  add("idle",
      {line(QStringLiteral("M12 4 L17.6 6.4 L20 12 L17.6 17.6 L12 20 L6.4 17.6 L4 12 "
                           "L6.4 6.4 Z"),
            Tone::Metal,
            2.0F),
       fill(QStringLiteral("M12 9 L15 12 L12 15 L9 12 Z"), Tone::Ember)});

  add("move",
      {line(QStringLiteral("M4 12 L13 12"), Tone::Metal, 3.0F),
       fill(QStringLiteral("M12.4 6.4 L20.4 12 L12.4 17.6 Z"), Tone::Metal),
       line(QStringLiteral("M6 12 L11 12"), Tone::Ink, 1.0F)});

  add("attack",
      {fill(QStringLiteral("M2.4 2.4 L6.9 3.8 L18.6 15.5 L15.6 18.5 L3.8 6.9 Z"),
            Tone::Edge),
       line(QStringLiteral("M16.5 16.5 L20.8 20.8"), Tone::Ember, 2.4F),
       line(QStringLiteral("M14.4 19.8 L19.8 14.4"), Tone::Ember, 1.8F),
       line(QStringLiteral("M20.6 3.7 L6.2 18.1"), Tone::Ink, 5.1F),
       fill(QStringLiteral("M21.6 2.4 L20.2 6.9 L8.4 18.5 L5.4 15.5 L17.1 3.8 Z"),
            Tone::Metal),
       line(QStringLiteral("M17.9 6.1 L8.6 15.4"), Tone::Ink, 0.9F),
       line(QStringLiteral("M7.5 16.5 L3.2 20.8"), Tone::Ember, 2.4F),
       line(QStringLiteral("M4.2 14.4 L9.6 19.8"), Tone::Ember, 1.8F)});

  mark("patrol",
       "M2 6 L15 6 L15 2 L22 7.5 L15 12 L15 9 L2 9 Z "
       "M22 15 L9 15 L9 12 L2 16.5 L9 22 L9 18 L22 18 Z");

  add("guard",
      {fill(QStringLiteral("M4.2 4 Q12 0.1 19.8 4 L19.8 20 Q12 23.9 4.2 20 Z"),
            Tone::Metal),
       fill(QStringLiteral("M5.9 5 Q12 2.5 18.1 5 L18.1 19 Q12 21.5 5.9 19 Z"),
            Tone::Ink),
       fill(QStringLiteral(
                "M12 5 L13.5 10.1 L17.4 6.9 L15.8 11.5 L13.5 12 L17.4 16.2 L13 14.1 "
                "L12 19 L11 14.1 L6.6 16.2 L10.5 12 L8.2 11.5 L6.6 6.9 L10.5 10.1 Z"),
            Tone::Ember),
       fill(QStringLiteral("M12 9.5 L14.5 12 L12 14.5 L9.5 12 Z"), Tone::Metal)});

  add("hold",
      {line(QStringLiteral("M12 3.6 L12 17"), Tone::Metal, 2.8F),
       line(QStringLiteral("M7 8.4 L17 8.4"), Tone::Metal, 2.4F),
       line(QStringLiteral("M4.6 20.4 L19.4 20.4"), Tone::Metal, 3.0F),
       fill(QStringLiteral("M12 1.6 L14.2 3.8 L12 6 L9.8 3.8 Z"), Tone::Ember)});

  mark("divide",
       "M1.5 12 L8 6 L8 10.5 L11 10.5 L11 13.5 L8 13.5 L8 18 Z "
       "M22.5 12 L16 6 L16 10.5 L13 10.5 L13 13.5 L16 13.5 L16 18 Z "
       "M10.5 2 L13.5 2 L13.5 8 L10.5 8 Z M10.5 16 L13.5 16 L13.5 22 L10.5 22 Z");
  mark("join",
       "M2 10.5 L5 10.5 L5 6 L11 12 L5 18 L5 13.5 L2 13.5 Z "
       "M22 10.5 L19 10.5 L19 6 L13 12 L19 18 L19 13.5 L22 13.5 Z "
       "M10.5 2 L13.5 2 L13.5 8 L10.5 8 Z M10.5 16 L13.5 16 L13.5 22 L10.5 22 Z");

  add("construct",
      {line(QStringLiteral("M4 20.4 L4 8 L12 3.4 L20 8 L20 20.4"), Tone::Metal, 2.4F),
       line(QStringLiteral("M4 13.2 L20 13.2"), Tone::Metal, 2.0F),
       line(QStringLiteral("M12 5.4 L12 13.2"), Tone::Ink, 1.1F),
       fill(QStringLiteral("M12 15.4 L14.2 17.6 L12 19.8 L9.8 17.6 Z"), Tone::Ember)});

  add("repair",
      {fill(QStringLiteral("M2.8 12.4 L21.2 12.4 L18.6 16.4 L14 16.4 L14 20.6 L10 "
                           "20.6 L10 16.4 L5.4 16.4 Z"),
            Tone::Metal),
       fill(QStringLiteral("M6.6 20.2 L17.4 20.2 L17.4 22.2 L6.6 22.2 Z"), Tone::Metal),
       line(QStringLiteral("M4.4 11.8 L11.2 6.6"), Tone::Metal, 2.6F),
       fill(QStringLiteral("M11 2.2 L19.4 6.4 L17.2 10.4 L8.8 6.2 Z"), Tone::Metal),
       fill(QStringLiteral("M16.4 9 L18.6 11.2 L16.4 13.4 L14.2 11.2 Z"),
            Tone::Ember)});

  add("dismantle",
      {fill(QStringLiteral("M4 12.4 L20 12.4 L20 20.4 L4 20.4 Z"), Tone::Metal),
       fill(QStringLiteral("M9 14.6 L15 14.6 L15 18.2 L9 18.2 Z"), Tone::Ink),
       line(QStringLiteral("M12 2 L12 6.6"), Tone::Ember, 2.2F),
       fill(QStringLiteral("M8.4 5.8 L15.6 5.8 L12 10.4 Z"), Tone::Ember)});

  add("chop_wood",
      {fill(QStringLiteral("M2.6 16.4 L14.8 16.4 L14.8 21.6 L2.6 21.6 Z"),
            Tone::Timber),
       line(QStringLiteral("M4.8 19 L12.6 19"), Tone::Ink, 1.1F),
       line(QStringLiteral("M5.4 20.2 L13.6 6.6"), Tone::Metal, 2.4F),
       fill(QStringLiteral("M13 3 L17.6 5.6 Q22.2 9 17.6 12.4 L13 9.8 Q15.2 6.4 13 3 "
                           "Z"),
            Tone::Metal)});

  add("mine_stone",
      {pick_head(),
       pick_haft(),
       boulder_body(Tone::Stone),
       line(QStringLiteral("M7.6 21.6 L9 17.6 L13.6 16.4"), Tone::Ink, 1.1F)});

  add("mine_iron",
      {pick_head(),
       pick_haft(),
       boulder_body(Tone::Iron),
       fill(QStringLiteral("M7.4 17.8 L8.9 19.3 L7.4 20.8 L5.9 19.3 Z"), Tone::Ember),
       fill(QStringLiteral("M13.6 17.6 L15 19 L13.6 20.4 L12.2 19 Z"), Tone::Ember)});

  add("harvest_grain",
      {line(QStringLiteral("M6 21.6 L8.6 9.4"), Tone::Timber, 1.6F),
       line(QStringLiteral("M12 21.6 L12.6 8.6"), Tone::Timber, 1.6F),
       line(QStringLiteral("M18 21.6 L16.4 9.4"), Tone::Timber, 1.6F),
       fill(QStringLiteral("M8.6 9.6 L10.4 6.4 L8.6 2.6 L6.8 6.4 Z"), Tone::Ember),
       fill(QStringLiteral("M12.6 8.8 L14.4 5.6 L12.6 1.8 L10.8 5.6 Z"), Tone::Ember),
       fill(QStringLiteral("M16.4 9.6 L18.2 6.4 L16.4 2.6 L14.6 6.4 Z"), Tone::Ember),
       line(QStringLiteral("M3.4 20 L20.6 20"), Tone::Ink, 1.1F)});

  add("slaughter_sheep",
      {fill(QStringLiteral("M4.2 18.6 L6.2 11.4 L14.6 10.2 L18.8 13.6 L16.4 18.6 Z"),
            Tone::Ember),
       fill(QStringLiteral("M14.6 10.2 L17.4 5.6 L20.6 6.4 L18.8 13.6 Z"), Tone::Ember),
       line(QStringLiteral("M3.2 5.2 L11.8 13.8"), Tone::Metal, 2.4F),
       fill(QStringLiteral("M2.2 3.4 L6.4 3.2 L4.4 6.6 Z"), Tone::Metal),
       line(QStringLiteral("M6.6 18.6 L16.4 18.6"), Tone::Ink, 1.1F)});

  add("auto_gather",
      {line(QStringLiteral("M3 13 Q2 3 12 3 Q18 3 20 9"), Tone::Metal, 2.5F),
       fill(QStringLiteral("M15 10 L22 11 L22 4 Z"), Tone::Metal),
       line(QStringLiteral("M14.5 10 L7 21"), Tone::Metal, 2.6F),
       fill(QStringLiteral("M7 8.5 Q16 6 19 18 L16 15 Q13 11 7 8.5 Z"), Tone::Metal)});

  add("deliver",
      {fill(QStringLiteral("M3 9 L5 4.5 L10.1 4.5 L12 9 Z"), Tone::Ember),
       fill(QStringLiteral("M12.6 9 L12.6 3.9 L18.1 3.9 L18.1 9 Z"), Tone::Metal),
       fill(QStringLiteral("M2 9.6 L19.3 9.6 L17.4 15.2 L4 15.2 Z"), Tone::Metal),
       line(QStringLiteral("M17 14.4 L21.5 12.5"), Tone::Ember, 1.6F),
       fill(QStringLiteral("M6.8 14.5 Q9.9 14.5 9.9 17.6 Q9.9 20.7 6.8 20.7 Q3.7 20.7 "
                           "3.7 17.6 Q3.7 14.5 6.8 14.5 Z"),
            Tone::Edge),
       fill(QStringLiteral("M15.4 14.5 Q18.5 14.5 18.5 17.6 Q18.5 20.7 15.4 20.7 Q12.3 "
                           "20.7 12.3 17.6 Q12.3 14.5 15.4 14.5 Z"),
            Tone::Edge),
       line(QStringLiteral("M6.8 16.5 L6.8 18.7 M15.4 16.5 L15.4 18.7"),
            Tone::Ink,
            1.6F)});

  mark("heal",
       "M9 2 L15 2 L15 9 L22 9 L22 15 L15 15 L15 22 L9 22 "
       "L9 15 L2 15 L2 9 L9 9 Z");

  add("research",
      {fill(QStringLiteral("M5 5 Q6 3 8 3 L21 3 L21 8 L18 8 L18 19 "
                           "Q18 21 16 21 L3 21 L3 16 L5 16 Z"),
            Tone::Metal),
       line(
           QStringLiteral("M8 8 L14 8 M8 11.5 L14 11.5 M8 15 L11 15"), Tone::Ink, 1.5F),
       line(QStringLiteral("M4 19 L15 19 M18 5 L20 5"), Tone::Ember, 2.4F)});

  add("train",
      {fill(QStringLiteral("M4.4 14.6 Q4.4 4 12 4 Q19.6 4 19.6 14.6 Z"), Tone::Metal),
       fill(QStringLiteral("M2.8 14.4 L21.2 14.4 L21.2 17.4 L2.8 17.4 Z"), Tone::Metal),
       fill(QStringLiteral("M5.8 17.4 L9.8 17.4 L9.8 21.6 L5.8 21.6 Z"), Tone::Metal),
       fill(QStringLiteral("M14.2 17.4 L18.2 17.4 L18.2 21.6 L14.2 21.6 Z"),
            Tone::Metal),
       fill(QStringLiteral("M10.2 1.4 L13.8 1.4 L13.8 4.6 L10.2 4.6 Z"), Tone::Ember),
       line(QStringLiteral("M12 6.2 L12 14.2"), Tone::Ink, 1.4F)});

  add("blocked",
      {line(QStringLiteral("M8 3.8 L16 3.8 L20.2 8 L20.2 16 L16 20.2 L8 20.2 L3.8 16 "
                           "L3.8 8 Z"),
            Tone::Metal,
            2.4F),
       line(QStringLiteral("M7.2 16.8 L16.8 7.2"), Tone::Ember, 2.6F)});

  add("collect",
      {pick_head(),
       pick_haft(),
       fill(QStringLiteral("M1.8 21.6 L6 15.4 L9.4 21.6 Z"), Tone::Timber),
       fill(QStringLiteral("M9 21.6 L13.8 15 L18.8 21.6 Z"), Tone::Stone)});

  add("formation",
      {fill(QStringLiteral("M2 3 L22 3 L22 8 L2 8 Z M2 9.5 L22 9.5 L22 14.5 L2 14.5 Z "
                           "M2 16 L22 16 L22 21 L2 21 Z"),
            Tone::Metal),
       line(QStringLiteral("M8.5 3 L8.5 21 M15.5 3 L15.5 21"), Tone::Ink, 1.6F)});

  add("rally",
      {fill(QStringLiteral("M12 2 L14.4 6 L12.9 6 L12.9 22 L11.1 22 L11.1 6 L9.6 6 Z"),
            Tone::Metal),
       line(QStringLiteral("M3.3 6.8 L20.7 6.8"), Tone::Metal, 1.5F),
       fill(QStringLiteral("M5.6 7 L18.4 7 L18.4 16.1 L12 19.5 L5.6 16.1 Z"),
            Tone::Ember),
       fill(QStringLiteral("M12 8.3 L13.1 12 L17.1 9.7 L15.5 13.1 L13 13.7 L12 17.1 "
                           "L11 13.7 L8.5 13.1 L6.9 9.7 L10.9 12 Z"),
            Tone::Ink)});

  add("repeat",
      {line(QStringLiteral("M18.4 8.2 Q16.4 4 12 4 Q4 4 4 12 Q4 20 12 20 Q20 20 20 13"),
            Tone::Metal,
            2.6F),
       fill(QStringLiteral("M14.6 8.6 L21 10 L20.6 3.4 Z"), Tone::Metal)});

  add("stop",
      {fill(QStringLiteral("M3 3 L21 3 L21 21 L3 21 Z"), Tone::Metal),
       line(QStringLiteral("M8 8 L16 16 M16 8 L8 16"), Tone::Ink, 2.2F)});

  add("run",
      {fill(QStringLiteral(
                "M2 4 L12.8 6.4 L16.5 11 L9.1 11 L5 9.2 L10.4 8.6 L4.6 7.5 Z"),
            Tone::Metal),
       fill(QStringLiteral("M2 12 L16.5 12 L12.6 16 L7.2 16 L9.1 14.6 L4 14.3 Z"),
            Tone::Metal),
       fill(QStringLiteral("M6.3 17.1 L11.4 17.1 L6.7 20.2 L3.4 20.2 Z"), Tone::Edge),
       fill(QStringLiteral(
                "M12.2 3.2 L17 5.2 L22 11.8 L16.7 18.9 L11.7 20.8 L18.2 11.8 Z"),
            Tone::Ember)});

  add("aura",
      {fill(QStringLiteral("M12 1.8 L13.2 6.5 L10.8 6.5 Z M4 4.3 L8.5 7 L7 8.5 Z M20 "
                           "4.3 L17 8.5 L15.5 7 Z M1.8 11.2 L5.4 10.4 L5.4 12.5 Z "
                           "M22.2 11.2 L18.6 12.5 L18.6 10.4 Z"),
            Tone::Ember),
       fill(QStringLiteral("M6.6 15 Q6.5 8 12 8 Q17.5 8 17.4 15 L14.3 14.5 L12.7 14.7 "
                           "L12 18 L11.3 14.7 L9.7 14.5 Z"),
            Tone::Metal),
       fill(QStringLiteral("M6 16 L9.7 16.8 L10.1 21.3 L6.4 19.3 Z M18 16 L14.3 16.8 "
                           "L13.9 21.3 L17.6 19.3 Z"),
            Tone::Metal),
       line(QStringLiteral("M12 9 L12 12.5"), Tone::Ink, 1.4F)});

  add("gate",
      {fill(QStringLiteral("M2 21 L2 7 Q12 -2 22 7 L22 21 Z"), Tone::Metal),
       fill(QStringLiteral("M7 21 L7 10 Q12 6 17 10 L17 21 Z"), Tone::Ink),
       line(QStringLiteral("M12 8 L12 20"), Tone::Metal, 2.0F)});

  mark("roll_stones",
       "M2 9 L21 22 L2 22 Z M5 5 L9 2 L13 4 L13 8 L9 10 L5 8 Z "
       "M15 11 L18 9 L22 11 L21 15 L17 16 L15 14 Z");

  add("cross_raft",
      {line(QStringLiteral("M2.4 19.4 Q5.6 17.6 8.8 19.4 Q12 21.2 15.2 19.4 Q18.4 17.6 "
                           "21.6 19.4"),
            Tone::Metal,
            1.4F),
       fill(QStringLiteral("M3.6 12.4 L20.4 12.4 L20.4 16.4 L3.6 16.4 Z"),
            Tone::Timber),
       line(QStringLiteral(
                "M7.8 12.4 L7.8 16.4 M12 12.4 L12 16.4 M16.2 12.4 L16.2 16.4"),
            Tone::Ink,
            1.0F),
       line(QStringLiteral("M2.4 6.2 L21.6 6.2"), Tone::Ember, 1.2F),
       line(QStringLiteral("M12 6.2 L12 12.4"), Tone::Ember, 1.0F)});

  mark("pause", "M5 3 L10 3 L10 21 L5 21 Z M14 3 L19 3 L19 21 L14 21 Z");
  mark("play", "M5 2 L22 12 L5 22 Z");
  mark("follow",
       "M11 1.5 L13 1.5 L13 4 Q19 5 20 11 L22.5 11 L22.5 13 L20 13 "
       "Q19 19 13 20 L13 22.5 L11 22.5 L11 20 Q5 19 4 13 L1.5 13 L1.5 11 "
       "L4 11 Q5 5 11 4 Z "
       "M12 6 Q18 6 18 12 Q18 18 12 18 Q6 18 6 12 Q6 6 12 6 Z "
       "M12 8.5 L15.5 12 L12 15.5 L8.5 12 Z");
  mark("reset",
       "M2 3 L5.3 6.3 Q8 2.5 12.5 2.5 Q21.5 3 21.5 12 Q21 21.5 12 21.5 "
       "Q5 21.5 2.5 14 L6.2 14 Q8 18 12 18 Q18 18 18 12 Q18 6 12 6 "
       "Q9.5 6 7.7 8.7 L10 11 L2 11 Z");
  mark("camera",
       "M12 1 L16 6 L13.5 6 L13.5 10.5 L18 10.5 L18 8 L23 12 L18 16 "
       "L18 13.5 L13.5 13.5 L13.5 18 L16 18 L12 23 L8 18 L10.5 18 "
       "L10.5 13.5 L6 13.5 L6 16 L1 12 L6 8 L6 10.5 L10.5 10.5 L10.5 6 L8 6 Z");
  mark("help",
       "M4.5 7 Q5.5 2 12.5 2 Q19 2 19 7 Q19 10.5 15 12.5 Q13.2 13.4 13 15.5 "
       "L10 15.5 Q9.5 12 12.6 10 Q15 8.5 14.5 6.5 Q14.2 5 12 5 "
       "Q9 5 8.4 9 Z M11.5 17 L14.3 19.7 L11.5 22.5 L8.7 19.7 Z");
  mark("objective",
       "M12 2 L15 8.8 L22.5 9.5 L16.8 14.4 L18.6 22 L12 18 L5.4 22 L7.2 14.4 "
       "L1.5 9.5 L9 8.8 Z");
  mark("briefing",
       "M5 3 L21.5 3 L21.5 8 L19 8 L19 18 Q19 21 16 21 L2.5 21 L2.5 16 L5 16 Z "
       "M8 6 L16 6 L16 8 L8 8 Z M8 10 L16 10 L16 12 L8 12 Z "
       "M7 16 L16 16 L16 18 L7 18 Z");
  mark("spectator",
       "M1.5 12 Q12 -3 22.5 12 Q12 27 1.5 12 Z "
       "M12 7 Q17 7 17 12 Q17 17 12 17 Q7 17 7 12 Q7 7 12 7 Z "
       "M12 9.2 L14.8 12 L12 14.8 L9.2 12 Z");
  mark("economy",
       "M2 4 Q7 3 11 6 L11 21 Q7 18 2 19 Z M13 6 Q17 3 22 4 L22 19 "
       "Q17 18 13 21 Z M4 8 L9 9 L9 11 L4 10 Z M15 9 L20 8 L20 10 L15 11 Z");

  mark("gold",
       "M3 7 Q3 3 12 3 Q21 3 21 7 Q21 11 12 11 Q3 11 3 7 Z "
       "M8 7 L12 5 L16 7 L12 9 Z "
       "M3 10.5 Q12 15 21 10.5 L21 14 Q12 18.5 3 14 Z "
       "M3 16 Q12 20.5 21 16 L21 19.5 Q12 24 3 19.5 Z");
  mark("food",
       "M12 1 Q17 6 12 9 Q7 6 12 1 Z "
       "M4 5 Q10 5.5 11 12 Q5 11 4 5 Z M20 5 Q14 5.5 13 12 Q19 11 20 5 Z "
       "M4 12 Q10 12.5 12 17 Q14 12.5 20 12 Q19 18 13.3 19 L13.3 22 "
       "L10.7 22 L10.7 19 Q5 18 4 12 Z");
  mark("wood",
       "M2 9 L12 2 Q17 1 17.5 6 L10 11 Q7 7 2 9 Z "
       "M2 13.5 Q2 10 5.5 10 Q9 10 9 13.5 Q9 17 5.5 17 Q2 17 2 13.5 Z "
       "M4 13.5 Q4 12 5.5 12 Q7 12 7 13.5 Q7 15 5.5 15 Q4 15 4 13.5 Z "
       "M11 12.5 L19 7 Q23 7.5 22 13 L17 16.5 Q16 12.5 11 12.5 Z "
       "M8 18 Q8 14 12 14 Q16 14 16 18 Q16 22 12 22 Q8 22 8 18 Z "
       "M10.4 18 Q10.4 16.4 12 16.4 Q13.6 16.4 13.6 18 Q13.6 19.6 12 19.6 Q10.4 19.6 "
       "10.4 18 Z");
  mark("stone",
       "M2 15 L5 8 L10.5 11 L8 20 Z M6 6.5 L14 3 L20 8 L12 9.5 Z "
       "M12.5 11.5 L21 10 L22 17 L18 21 L10 21 Z");
  mark("iron",
       "M2 11 L13.5 4 L20.5 4 L10 11 Z M2.5 13 L10 13 L11 20 L1.5 20 Z "
       "M12 12.5 L21 6.5 L22.5 13 L13 19.5 Z");

  mark("population",
       "M5 9 Q5 2.5 12 2.5 Q19 2.5 19 9 Z "
       "M3 11 L21 11 L21 13.5 L19 13.5 L18 22 L13.8 19 L15 13.5 L9 13.5 "
       "L10.2 19 L6 22 L5 13.5 L3 13.5 Z");
  mark("human",
       "M7.5 7 Q7.5 2 12 2 Q16.5 2 16.5 7 Q16 13 12 13 Q8 13 7.5 7 Z "
       "M2.5 21 L3.5 16.5 L9 14 L12 17 L15 14 L20.5 16.5 L21.5 21 Z");
  mark("ai",
       "M4.5 3 L8.5 3 L8.5 6 L10.5 6 L10.5 3 L13.5 3 L13.5 6 L15.5 6 L15.5 3 "
       "L19.5 3 L19.5 8 L17 10.5 L7 10.5 L4.5 8 Z "
       "M7.5 12.5 L16.5 12.5 L18 17 L6 17 Z M4 18.5 L20 18.5 L21 21.5 L3 21.5 Z");
  mark("builder",
       "M2 19 L11.5 9.5 L14.5 12.5 L5 22 Z "
       "M7 5 L10.5 1.5 Q15 2.5 18.5 6 L22 9.5 L17 14.5 L14 11.5 "
       "L14.5 10 L11 6.5 Z");
  mark("defeated",
       "M3 10 Q3 2 12 2 Q21 2 21 10 L20.5 15 L17 17 L17 21.5 L14.8 21.5 "
       "L14.8 18.5 L13 18.5 L13 21.5 L11 21.5 L11 18.5 L9.2 18.5 L9.2 21.5 "
       "L7 21.5 L7 17 L3.5 15 Z M6 9 L10.5 10.5 Q10.5 14 7 13 Q5.5 12 6 9 Z "
       "M18 9 L13.5 10.5 Q13.5 14 17 13 Q18.5 12 18 9 Z M12 13 L14 16.5 L10 16.5 Z");

  add("difficulty_easy",
      {fill(QStringLiteral(
                "M6.4 10.6 L17.6 10.6 Q17.2 18.6 12 20.6 Q6.8 18.6 6.4 10.6 Z"),
            Tone::Edge),
       fill(QStringLiteral("M5.2 10.6 Q5.0 4.0 12 3.8 Q19.0 4.0 18.8 10.6 Z"),
            Tone::Gold),
       fill(QStringLiteral("M4.4 9.8 L19.6 9.8 L19.6 11.4 L4.4 11.4 Z"), Tone::Iron),
       fill(QStringLiteral("M5.2 11.4 L8.0 11.4 Q8.4 15.0 7.6 18.0 Q6.2 19.0 5.2 17.6 "
                           "Q4.6 14.6 5.2 11.4 Z"),
            Tone::Gold),
       fill(QStringLiteral(
                "M18.8 11.4 L16.0 11.4 Q15.6 15.0 16.4 18.0 Q17.8 19.0 18.8 17.6 "
                "Q19.4 14.6 18.8 11.4 Z"),
            Tone::Gold),
       line(QStringLiteral("M7.6 7.8 Q9.0 5.6 11.6 5.2"), Tone::Metal, 0.9F),
       fill(QStringLiteral("M11.4 9.8 L12.6 9.8 L12.4 13.4 L11.6 13.4 Z"), Tone::Metal),
       line(QStringLiteral("M4.2 19.4 Q8.2 21.4 12.0 21.4 Q15.8 21.4 19.8 19.4"),
            Tone::Ember,
            1.1F),
       fill(QStringLiteral("M5.6 19.8 Q4.2 18.4 3.4 19.6 Q4.4 20.8 5.6 19.8 Z"),
            Tone::Ember),
       fill(QStringLiteral("M18.4 19.8 Q19.8 18.4 20.6 19.6 Q19.6 20.8 18.4 19.8 Z"),
            Tone::Ember)});

  add("difficulty_normal",
      {fill(QStringLiteral(
                "M21.9 9.61 Q21.38 5.91 18.56 3.45 Q15.74 1 12 1 Q8.26 1 5.44 3.45 "
                "Q2.62 5.91 2.1 9.61 L7.05 10.3 Q7.31 8.45 8.72 7.23 Q10.13 6 12 6 "
                "Q13.87 6 15.28 7.23 Q16.69 8.45 16.95 10.3 Z"),
            Tone::Ember),
       line(QStringLiteral("M18.95 8.47 L20.74 7.82"), Tone::Ink, 0.5F),
       line(QStringLiteral("M18.13 6.86 L19.71 5.8"), Tone::Ink, 0.5F),
       line(QStringLiteral("M16.95 5.5 L18.22 4.09"), Tone::Ink, 0.5F),
       line(QStringLiteral("M15.47 4.47 L16.37 2.79"), Tone::Ink, 0.5F),
       line(QStringLiteral("M13.79 3.82 L14.25 1.98"), Tone::Ink, 0.5F),
       line(QStringLiteral("M12 3.6 L12 1.7"), Tone::Ink, 0.5F),
       line(QStringLiteral("M10.21 3.82 L9.75 1.98"), Tone::Ink, 0.5F),
       line(QStringLiteral("M8.53 4.47 L7.63 2.79"), Tone::Ink, 0.5F),
       line(QStringLiteral("M7.05 5.5 L5.78 4.09"), Tone::Ink, 0.5F),
       line(QStringLiteral("M5.87 6.86 L4.29 5.8"), Tone::Ink, 0.5F),
       line(QStringLiteral("M5.05 8.47 L3.26 7.82"), Tone::Ink, 0.5F),
       fill(QStringLiteral("M7 10.6 L17 10.6 Q17.4 18.4 12 20.4 Q6.6 18.4 7 10.6 Z"),
            Tone::Edge),
       fill(QStringLiteral("M4.2 11.8 Q4 3.4 12 3.2 Q20 3.4 19.8 11.8 Z"), Tone::Ink),
       fill(QStringLiteral("M5 11.2 Q4.8 4.2 12 4 Q19.2 4.2 19 11.2 Z"), Tone::Gold),
       line(QStringLiteral("M7.4 8 Q8.4 5.8 11 5.3"), Tone::Metal, 0.9F),
       fill(QStringLiteral("M4.2 10.2 L19.8 10.2 L19.8 11.8 L4.2 11.8 Z"), Tone::Iron),
       fill(QStringLiteral("M11.2 4.2 L12.8 4.2 L12.8 10.2 L11.2 10.2 Z"), Tone::Iron),
       fill(QStringLiteral("M4.8 11.4 L7.8 11.4 Q8.4 14.6 8 17.8 Q6.4 19.4 5.2 18 "
                           "Q4.4 14.6 4.8 11.4 Z"),
            Tone::Gold),
       fill(
           QStringLiteral("M19.2 11.4 L16.2 11.4 Q15.6 14.6 16 17.8 Q17.6 19.4 18.8 18 "
                          "Q19.6 14.6 19.2 11.4 Z"),
           Tone::Gold),
       fill(QStringLiteral(
                "M6.9 14.8 Q6.9 15.01 6.75 15.15 Q6.61 15.3 6.4 15.3 "
                "Q6.19 15.3 6.05 15.15 Q5.9 15.01 5.9 14.8 Q5.9 14.59 6.05 14.45 "
                "Q6.19 14.3 6.4 14.3 Q6.61 14.3 6.75 14.45 Q6.9 14.59 6.9 14.8 Z"),
            Tone::Ink),
       fill(QStringLiteral("M18.1 14.8 Q18.1 15.01 17.95 15.15 Q17.81 15.3 17.6 15.3 "
                           "Q17.39 15.3 17.25 15.15 Q17.1 15.01 17.1 14.8 "
                           "Q17.1 14.59 17.25 14.45 Q17.39 14.3 17.6 14.3 "
                           "Q17.81 14.3 17.95 14.45 Q18.1 14.59 18.1 14.8 Z"),
            Tone::Ink),
       line(QStringLiteral("M8.8 12.9 L11 13.1"), Tone::Ink, 1.1F),
       line(QStringLiteral("M13 12.6 Q14.2 11.9 15.4 12.5"), Tone::Ink, 1.1F),
       fill(QStringLiteral(
                "M10.75 14.6 Q10.75 14.89 10.53 15.09 Q10.31 15.3 10 15.3 "
                "Q9.69 15.3 9.47 15.09 Q9.25 14.89 9.25 14.6 Q9.25 14.31 9.47 14.11 "
                "Q9.69 13.9 10 13.9 Q10.31 13.9 10.53 14.11 Q10.75 14.31 10.75 14.6 "
                "Z"),
            Tone::Ink),
       fill(QStringLiteral(
                "M15 14.4 Q15 14.75 14.77 15 Q14.53 15.25 14.2 15.25 "
                "Q13.87 15.25 13.63 15 Q13.4 14.75 13.4 14.4 Q13.4 14.05 13.63 13.8 "
                "Q13.87 13.55 14.2 13.55 Q14.53 13.55 14.77 13.8 Q15 14.05 15 14.4 Z"),
            Tone::Ink),
       line(QStringLiteral("M10.2 17.6 Q12.4 18.4 14.4 16.9"), Tone::Ink, 1.0F)});

  add("difficulty_hard",
      {fill(QStringLiteral(
                "M6.6 7.6 Q3 6.8 2.2 3.4 Q2 2 2.8 1.4 Q3.4 4.2 6 4.8 Q7.4 5.2 8 6 Z"),
            Tone::Edge),
       fill(QStringLiteral("M17.4 7.6 Q21 6.8 21.8 3.4 Q22 2 21.2 1.4 Q20.6 4.2 18 4.8 "
                           "Q16.6 5.2 16 6 Z"),
            Tone::Edge),
       line(QStringLiteral("M3.4 4.6 L4.4 3.6"), Tone::Timber, 0.6F),
       line(QStringLiteral("M20.6 4.6 L19.6 3.6"), Tone::Timber, 0.6F),
       line(QStringLiteral("M4.8 5.8 L5.6 4.6"), Tone::Timber, 0.6F),
       line(QStringLiteral("M19.2 5.8 L18.4 4.6"), Tone::Timber, 0.6F),
       fill(QStringLiteral(
                "M5.2 12 Q4.6 4 12 3.6 Q19.4 4 18.8 12 Q19 17.2 17.2 21.2 L13.2 21.2 "
                "L13.2 17 L10.8 17 L10.8 21.2 L6.8 21.2 Q5 17.2 5.2 12 Z"),
            Tone::Iron),
       line(QStringLiteral("M7.8 7.4 Q9 5.2 11.6 4.8"), Tone::Metal, 0.9F),
       fill(QStringLiteral(
                "M6.4 11 L11.2 13 L11.2 17.4 L12.8 17.4 L12.8 13 L17.6 11 L17.4 13.8 "
                "L13.2 15 L10.8 15 L6.6 13.8 Z"),
            Tone::Ink),
       fill(QStringLiteral("M8 12.4 L10.4 13.4 L10.2 14.4 L8.2 13.8 Z"), Tone::Ember),
       fill(QStringLiteral("M16 12.4 L13.6 13.4 L13.8 14.4 L15.8 13.8 Z"), Tone::Ember),
       fill(QStringLiteral("M10.8 17 L13.2 17 L13.2 21.2 L10.8 21.2 Z"), Tone::Ink),
       line(QStringLiteral("M11.3 17.6 L11.3 20.6"), Tone::Metal, 0.45F),
       line(QStringLiteral("M12 17.6 L12 20.6"), Tone::Metal, 0.45F),
       line(QStringLiteral("M12.7 17.6 L12.7 20.6"), Tone::Metal, 0.45F),
       fill(QStringLiteral("M11.2 10.6 L12.8 10.6 L12.4 12.6 L11.6 12.6 Z"),
            Tone::Metal),
       fill(QStringLiteral(
                "M8.3 17.6 Q8.3 17.97 8.04 18.24 Q7.77 18.5 7.4 18.5 "
                "Q7.03 18.5 6.76 18.24 Q6.5 17.97 6.5 17.6 Q6.5 17.23 6.76 16.96 "
                "Q7.03 16.7 7.4 16.7 Q7.77 16.7 8.04 16.96 Q8.3 17.23 8.3 17.6 Z"),
            Tone::Gold),
       fill(QStringLiteral("M17.5 17.6 Q17.5 17.97 17.24 18.24 Q16.97 18.5 16.6 18.5 "
                           "Q16.23 18.5 15.96 18.24 Q15.7 17.97 15.7 17.6 "
                           "Q15.7 17.23 15.96 16.96 Q16.23 16.7 16.6 16.7 "
                           "Q16.97 16.7 17.24 16.96 Q17.5 17.23 17.5 17.6 Z"),
            Tone::Gold),
       fill(QStringLiteral("M11 3.8 Q12 1.2 13 3.8 Z"), Tone::Ember)});

  add("difficulty_very_hard",
      {fill(QStringLiteral("M3.4 9.0 Q2.2 5.8 3.6 2.4 Q5.0 5.4 7.4 6.6 Z"),
            Tone::Ember),
       fill(QStringLiteral("M20.6 9.0 Q21.8 5.8 20.4 2.4 Q19.0 5.4 16.6 6.6 Z"),
            Tone::Ember),
       fill(QStringLiteral("M7.4 5.2 L9.2 2.2 L10.8 4.8 L12.0 1.8 L13.2 4.8 L14.8 2.2 "
                           "L16.6 5.2 Z"),
            Tone::Gold),
       fill(QStringLiteral(
                "M5.0 12.2 Q4.6 4.8 12.0 4.4 Q19.4 4.8 19.0 12.2 Q19.2 17.6 "
                "17.0 21.4 L13.4 21.4 L13.4 17.0 L10.6 17.0 L10.6 21.4 L7.0 21.4 "
                "Q4.8 17.6 5.0 12.2 Z"),
            Tone::Iron),
       fill(QStringLiteral("M4.4 9.6 L19.6 9.6 L19.2 11.4 L4.8 11.4 Z"), Tone::Gold),
       fill(QStringLiteral("M6.2 11.4 L11.2 13.2 L11.2 17.2 L12.8 17.2 L12.8 13.2 "
                           "L17.8 11.4 L17.4 14.2 L13.2 15.4 L10.8 15.4 L6.6 14.2 Z"),
            Tone::Ink),
       fill(QStringLiteral("M7.6 12.4 L10.6 13.4 L10.4 14.6 L7.8 13.8 Z"), Tone::Ember),
       fill(QStringLiteral("M16.4 12.4 L13.4 13.4 L13.6 14.6 L16.2 13.8 Z"),
            Tone::Ember),
       fill(QStringLiteral("M10.6 17.0 L13.4 17.0 L13.4 21.4 L10.6 21.4 Z"), Tone::Ink),
       line(QStringLiteral("M11.2 17.6 L11.2 20.8"), Tone::Metal, 0.55F),
       line(QStringLiteral("M12.0 17.6 L12.0 20.8"), Tone::Metal, 0.55F),
       line(QStringLiteral("M12.8 17.6 L12.8 20.8"), Tone::Metal, 0.55F),
       line(QStringLiteral("M7.6 7.8 Q9.0 5.8 11.6 5.4"), Tone::Metal, 0.9F)});

  add("lead_commander",
      {fill(QStringLiteral("M7.0 5.4 Q12.0 2.4 17.0 5.4 L16.2 7.2 Q12.0 4.8 7.8 7.2 Z"),
            Tone::Ember),
       fill(QStringLiteral("M6.4 12.0 Q6.2 6.6 12.0 6.2 Q17.8 6.6 17.6 12.0 L16.4 19.2 "
                           "L13.4 19.2 L13.4 15.2 L10.6 15.2 L10.6 19.2 L7.6 19.2 Z"),
            Tone::Gold),
       fill(QStringLiteral("M5.6 10.6 L18.4 10.6 L18.4 12.2 L5.6 12.2 Z"), Tone::Iron),
       fill(QStringLiteral("M7.6 12.2 L11.4 13.4 L11.4 16.4 L12.6 16.4 L12.6 13.4 "
                           "L16.4 12.2 L16.0 14.2 L12.8 15.0 L11.2 15.0 L8.0 14.2 Z"),
            Tone::Ink),
       line(QStringLiteral("M4.0 20.6 L20.0 20.6"), Tone::Metal, 1.2F)});

  return catalog;
}

auto catalog() -> const std::vector<Art>& {
  static const std::vector<Art> k_catalog = build_catalog();
  return k_catalog;
}

auto index() -> const QHash<QString, const Art*>& {
  static const QHash<QString, const Art*> k_index = [] {
    QHash<QString, const Art*> map;
    for (const Art& art : catalog()) {
      map.insert(art.id, &art);
    }
    return map;
  }();
  return k_index;
}

auto aliases() -> const QHash<QString, QString>& {
  static const QHash<QString, QString> k_aliases = {
      {QStringLiteral("build"), QStringLiteral("construct")},
      {QStringLiteral("defense"), QStringLiteral("guard")},
      {QStringLiteral("cut_tree"), QStringLiteral("chop_wood")},
      {QStringLiteral("collect_stone"), QStringLiteral("mine_stone")},
      {QStringLiteral("collect_iron_ore"), QStringLiteral("mine_iron")},
      {QStringLiteral("harvest_grain"), QStringLiteral("harvest_grain")},
      {QStringLiteral("repair_structure"), QStringLiteral("repair")},
      {QStringLiteral("dismantle_structure"), QStringLiteral("dismantle")},
      {QStringLiteral("unavailable"), QStringLiteral("blocked")},
  };
  return k_aliases;
}

struct PathCursor {
  QStringView text;
  int position{0};

  auto skip_separators() -> void {
    while (position < text.size() &&
           (text.at(position).isSpace() || text.at(position) == QLatin1Char(','))) {
      ++position;
    }
  }

  auto at_end() -> bool {
    skip_separators();
    return position >= text.size();
  }

  auto next_command() -> QChar {
    skip_separators();
    if (position >= text.size()) {
      return {};
    }
    return text.at(position++);
  }

  auto next_number(bool& ok) -> qreal {
    skip_separators();
    const int start = position;
    if (position < text.size() && (text.at(position) == QLatin1Char('-') ||
                                   text.at(position) == QLatin1Char('+'))) {
      ++position;
    }
    while (position < text.size() &&
           (text.at(position).isDigit() || text.at(position) == QLatin1Char('.'))) {
      ++position;
    }
    if (position == start) {
      ok = false;
      return 0.0;
    }
    return text.mid(start, position - start).toDouble(&ok);
  }
};

} // namespace

auto Palette::color_for(Tone tone) const -> QColor {
  switch (tone) {
  case Tone::Ink:
    return ink;
  case Tone::Metal:
    return metal;
  case Tone::Edge:
    return edge;
  case Tone::Ember:
    return ember;
  case Tone::Timber:
    return timber;
  case Tone::Stone:
    return stone;
  case Tone::Iron:
    return iron;
  case Tone::Gold:
    return gold;
  }
  return metal;
}

auto tone_id(Tone tone) -> QString {
  switch (tone) {
  case Tone::Ink:
    return QStringLiteral("ink");
  case Tone::Metal:
    return QStringLiteral("metal");
  case Tone::Edge:
    return QStringLiteral("edge");
  case Tone::Ember:
    return QStringLiteral("ember");
  case Tone::Timber:
    return QStringLiteral("timber");
  case Tone::Stone:
    return QStringLiteral("stone");
  case Tone::Iron:
    return QStringLiteral("iron");
  case Tone::Gold:
    return QStringLiteral("gold");
  }
  return QStringLiteral("metal");
}

auto tone_from_id(const QString& id) -> Tone {
  if (id == QStringLiteral("ink")) {
    return Tone::Ink;
  }
  if (id == QStringLiteral("edge")) {
    return Tone::Edge;
  }
  if (id == QStringLiteral("ember")) {
    return Tone::Ember;
  }
  if (id == QStringLiteral("timber")) {
    return Tone::Timber;
  }
  if (id == QStringLiteral("stone")) {
    return Tone::Stone;
  }
  if (id == QStringLiteral("iron")) {
    return Tone::Iron;
  }
  if (id == QStringLiteral("gold")) {
    return Tone::Gold;
  }
  return Tone::Metal;
}

auto resolve_id(const QString& id) -> QString {
  const auto alias = aliases().constFind(id);
  return alias != aliases().constEnd() ? alias.value() : id;
}

auto find(const QString& id) -> const Art* {
  const auto resolved = resolve_id(id);
  const auto match = index().constFind(resolved);
  return match != index().constEnd() ? match.value() : nullptr;
}

auto ids() -> QStringList {
  QStringList result;
  result.reserve(static_cast<int>(catalog().size()));
  for (const Art& art : catalog()) {
    result.append(art.id);
  }
  return result;
}

auto build_path(const QString& path_data,
                qreal scale,
                qreal offset_x,
                qreal offset_y) -> QPainterPath {
  QPainterPath path;
  PathCursor cursor{QStringView(path_data), 0};
  const auto point = [&](qreal x, qreal y) {
    return QPointF(offset_x + x * scale, offset_y + y * scale);
  };

  while (!cursor.at_end()) {
    const QChar command = cursor.next_command();
    bool ok = true;
    if (command == QLatin1Char('M') || command == QLatin1Char('L')) {
      const qreal x = cursor.next_number(ok);
      const qreal y = cursor.next_number(ok);
      if (!ok) {
        break;
      }
      if (command == QLatin1Char('M')) {
        path.moveTo(point(x, y));
      } else {
        path.lineTo(point(x, y));
      }
    } else if (command == QLatin1Char('Q')) {
      const qreal cx = cursor.next_number(ok);
      const qreal cy = cursor.next_number(ok);
      const qreal x = cursor.next_number(ok);
      const qreal y = cursor.next_number(ok);
      if (!ok) {
        break;
      }
      path.quadTo(point(cx, cy), point(x, y));
    } else if (command == QLatin1Char('Z') || command == QLatin1Char('z')) {
      path.closeSubpath();
    } else {
      break;
    }
  }
  return path;
}

auto default_palette() -> Palette {
  Palette palette;
  palette.ink = QColor(QStringLiteral("#140f0a"));
  palette.metal = QColor(QStringLiteral("#d7cbb2"));
  palette.edge = QColor(QStringLiteral("#fff1cf"));
  palette.ember = QColor(QStringLiteral("#e0a542"));
  palette.timber = QColor(QStringLiteral("#8a5a32"));
  palette.stone = QColor(QStringLiteral("#8e8b86"));
  palette.iron = QColor(QStringLiteral("#7f8a96"));
  palette.gold = QColor(QStringLiteral("#d9a441"));
  return palette;
}

auto monochrome_palette(const QColor& tint) -> Palette {
  return {Qt::transparent, tint, tint, tint, tint, tint, tint, tint};
}

void paint(QPainter& painter,
           const QString& id,
           const QRectF& rect,
           const Palette& palette,
           qreal opacity) {
  const Art* art = find(id);
  if (art == nullptr || rect.isEmpty()) {
    return;
  }

  const qreal size = std::min(rect.width(), rect.height());
  const qreal scale = size / static_cast<qreal>(k_design_grid);
  const qreal offset_x = rect.x() + (rect.width() - size) * 0.5;
  const qreal offset_y = rect.y() + (rect.height() - size) * 0.5;

  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setOpacity(painter.opacity() * opacity);
  const auto mode = painter.compositionMode();
  for (const Stroke& stroke : art->strokes) {
    const QPainterPath path = build_path(stroke.path, scale, offset_x, offset_y);
    // A translucent pass of the same colour over a solid shape disappears.
    // Cut the engraving out instead so the surface underneath shows through.
    const bool cut = stroke.tone == Tone::Ink && palette.ink.alpha() == 0;
    painter.setCompositionMode(cut ? QPainter::CompositionMode_Clear : mode);
    const QColor color = palette.color_for(stroke.tone);
    if (stroke.filled) {
      painter.setPen(Qt::NoPen);
      painter.fillPath(path, color);
    } else {
      QPen pen(color);
      pen.setWidthF(std::max(1.0, static_cast<qreal>(stroke.width) * scale));
      pen.setCapStyle(Qt::RoundCap);
      pen.setJoinStyle(Qt::RoundJoin);
      painter.setPen(pen);
      painter.setBrush(Qt::NoBrush);
      painter.drawPath(path);
    }
  }
  painter.restore();
}

} // namespace Ui::IconArt

IconArtLibrary::IconArtLibrary(QObject* parent)
    : QObject(parent) {
}

bool IconArtLibrary::has(const QString& id) {
  return Ui::IconArt::find(id) != nullptr;
}

QStringList IconArtLibrary::ids() {
  return Ui::IconArt::ids();
}

QString IconArtLibrary::resolve(const QString& id) {
  return Ui::IconArt::resolve_id(id);
}

auto IconArtLibrary::create(QQmlEngine* engine,
                            QJSEngine* script_engine) -> IconArtLibrary* {
  Q_UNUSED(engine)
  Q_UNUSED(script_engine)

  static IconArtLibrary library;
  QQmlEngine::setObjectOwnership(&library, QQmlEngine::CppOwnership);
  return &library;
}

IconArtItem::IconArtItem(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  connect(this, &IconArtItem::icon_id_changed, this, [this]() { update(); });
  connect(this, &IconArtItem::palette_changed, this, [this]() { update(); });
}

void IconArtItem::set_icon_id(const QString& id) {
  if (m_icon_id == id) {
    return;
  }
  m_icon_id = id;
  emit icon_id_changed();
}

auto IconArtItem::available() const -> bool {
  return !m_icon_id.isEmpty() && Ui::IconArt::find(m_icon_id) != nullptr;
}

void IconArtItem::paint(QPainter* painter) {
  if (painter == nullptr) {
    return;
  }
  Ui::IconArt::Palette palette;
  if (m_monochrome) {
    palette = Ui::IconArt::monochrome_palette(m_tint);
  } else {
    palette = {m_ink, m_tint, m_edge, m_accent, m_timber, m_quarry, m_ore, m_bullion};
  }
  Ui::IconArt::paint(*painter, m_icon_id, QRectF(0.0, 0.0, width(), height()), palette);
}
