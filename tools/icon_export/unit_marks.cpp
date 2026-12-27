#include "unit_marks.h"

#include <QTransform>

#include "ui/icon_art.h"

namespace {

using Path = QPainterPath;
using Marks = QMap<QString, Path>;

auto shape(const char* data) -> Path {
  return Ui::IconArt::build_path(QString::fromLatin1(data), 1, 0, 0);
}

auto disc(qreal x, qreal y, qreal radius) -> Path {
  Path path;
  path.addEllipse(QPointF(x, y), radius, radius);
  return path;
}

auto mirror(const Path& path) -> Path {
  return QTransform(-1, 0, 0, 1, 24, 0).map(path);
}

// A small secondary device can share a tile with a weapon or a crest.
auto fit(const Path& path, qreal x, qreal y, qreal width, qreal height) -> Path {
  const QRectF box = path.boundingRect();
  QTransform transform;
  transform.translate(x, y);
  transform.scale(width / box.width(), height / box.height());
  transform.translate(-box.left(), -box.top());
  return transform.map(path);
}

void troops(Marks& marks) {
  // Weapons occupy the same side of each shield and cavalry silhouette.
  const Path sword =
      shape("M18 2 L20.5 6 L20 15 L22 15 L22 17 L19.5 17 "
            "L19.5 21.5 L16.5 21.5 L16.5 17 L14 17 L14 15 L16 15 L15.5 6 Z");
  const Path spear = shape("M18 1.5 L21.5 8 L19.2 9.5 L19.2 22 L16.8 22 "
                           "L16.8 9.5 L14.5 8 Z");
  const Path falcata =
      shape("M20 2 Q14 6 16 11 L17 15 L14 15 L14 17 L16 17 "
            "Q16 23 22 21 L20 19 L19 17 L21 17 L21 15 L19 15 Q18 11 22 8 Z");
  const Path scutum = shape("M2 5 Q7.5 2 13 5 L13 20 Q7.5 23 2 20 Z "
                            "M7.5 7 L10 12.5 L7.5 18 L5 12.5 Z");
  const Path round = disc(7.5, 13, 6.3) - disc(7.5, 13, 3.8) + disc(7.5, 13, 1.8);
  const Path oval = shape("M7 2 Q13 2 13 12 Q13 22 7 22 Q1 22 1 12 Q1 2 7 2 Z "
                          "M6 6 L8 6 L8 18 L6 18 Z");
  marks["swordsman_rome"] = scutum + sword;
  marks["swordsman_cartaghe"] = round + sword;
  marks["swordsman_gauls"] = oval + fit(sword, 14, 1, 8, 21);
  marks["swordsman_iberians"] = (oval - disc(7, 12, 3.5)) + disc(7, 12, 1.5) + falcata;
  marks["spearman_rome"] = scutum + spear;
  marks["spearman_cartaghe"] = round + spear;
  const auto darts = shape("M15 2 L17 8 L15 8.5 L12 22 L10 22 L13 8 L12 8 Z "
                           "M21 2 L23 8 L21 8.5 L18 22 L16 22 L19 8 L18 8 Z");
  marks["velites_rome"] = darts + fit(round, 1, 5, 10, 10);
  marks["velites_cartaghe"] = darts + fit(oval, 1, 4, 9.5, 14);

  const Path bow = shape("M4 1.5 Q22 12 4 22.5 L4 19 Q15 12 4 5 Z "
                         "M2 5 L3.5 6.5 L3.5 17.5 L2 19 Z");
  const Path arrow =
      shape("M2 10.8 L16 10.8 L16 7.5 L23 12 L16 16.5 L16 13.2 L2 13.2 Z");
  marks["archer_rome"] = bow + arrow;
  marks["archer_cartaghe"] =
      shape("M2 1.5 L5 2 Q6 5 10 5 Q15 6 14 12 Q15 18 10 19 Q6 19 5 22 L2 22.5 "
            "Q3 17 9 16 Q13 12 9 8 Q3 7 2 1.5 Z M3 6 L5 8 L5 16 L3 18 Z") +
      arrow;
  const Path sling = shape("M2 5 Q6 3 10 9 L21 19 L19 21 L8 11 Q2 10 2 5 Z "
                           "M5 4 Q8 1 11 4 L22 14 L20 16 L10 7 Q8 5 5 4 Z");
  marks["slinger_rome"] = sling + disc(19, 5, 3);
  marks["slinger_cartaghe"] = mirror(sling + disc(19, 5, 3));

  const Path horse = shape("M1 12 L6 6 L6 2 L9 4 L12 3 L11 6 Q15 9 13 16 L14 21 "
                           "L2 21 Q10 15 8 12 L4 15 L1 14 Z "
                           "M5 10 L8 7 L8 10 Z");
  const Path mane = shape("M1 12 L6 6 L5 2 L9 4 Q14 4 14 8 L11 7 L14 12 "
                          "L11 11 L14 16 L11 15 L13 21 L2 21 Q9 15 8 12 L4 15 L1 14 Z "
                          "M5 10 L8 7 L8 10 Z");
  const Path short_bow = fit(mirror(bow), 15, 2, 7, 20) +
                         shape("M14 12 L19 9 L19 11 L23 11 L23 13 L19 13 L19 15 Z");
  for (bool roman : {true, false}) {
    const QString suffix = roman ? "_rome" : "_cartaghe";
    const auto& mount = roman ? horse : mane;
    marks["horse_swordsman" + suffix] = mount + fit(sword, 15, 2, 8, 19.5);
    marks["horse_spearman" + suffix] = mount + fit(spear, 15, 1, 8, 21);
    marks["horse_archer" + suffix] = fit(mount, 1, 2, 12, 19) + short_bow;
  }
  marks["horse_swordsman_iberians"] = horse + fit(falcata, 15, 2, 7, 20);
  marks["horse_swordsman_gauls"] =
      mane + fit(sword, 15, 1, 8, 21) - shape("M5 20 L12 16 L12 18 L8 20 Z");

  const auto cross = shape("M9 3 L15 3 L15 9 L21 9 L21 15 L15 15 L15 21 "
                           "L9 21 L9 15 L3 15 L3 9 L9 9 Z");
  marks["healer_rome"] = cross - shape("M12 9 L15 12 L12 15 L9 12 Z");
  marks["healer_cartaghe"] = cross - disc(12, 11, 3.4) + disc(12, 10, 2);
  const auto hammer =
      shape("M2 19 L12 9 L15 12 L5 22 Z "
            "M7 5 L11 1.5 Q16 3 19 6 L22 9 L17 14 L14 11 L14.5 10 L11 6 Z");
  marks["builder_rome"] = hammer;
  marks["builder_cartaghe"] = mirror(hammer) - disc(10, 6.5, 1.5);
  const auto bust =
      shape("M7 7 Q7 3 12 3 Q17 3 17 7 Q17 12 12 14 Q7 12 7 7 Z "
            "M2 22 L3 17 L8 14 L14 22 Z M11 15.5 L16 14 L21 17 L22 22 L16.5 22 Z");
  marks["civilian_rome"] = bust;
  marks["civilian_cartaghe"] =
      mirror(bust) + disc(9, 4.5, 3.4) - shape("M6 6 L18 6 L18 7.7 L6 7.7 Z");
  const auto scroll = shape("M3 3 L14 3 Q16 3 16 6 L16 8 L13 8 L13 19 Q13 21 11 21 "
                            "L1 21 L1 17 L3 17 Z M5 7 L11 7 L11 9 L5 9 Z "
                            "M5 11 L10 11 L10 13 L5 13 Z");
  const auto quill = shape("M14.5 22 L17 10 Q17 5 22.5 2 L22 9 L19.5 11 L21.5 11 "
                           "L18 15 L16 22 Z");
  marks["philosopher_rome"] = scroll + quill;
  marks["philosopher_cartaghe"] = mirror(scroll) + fit(mirror(quill), 2, 2, 8, 20);

  const auto helm = shape("M4 12 Q4 5 12 5 Q20 5 20 12 L18 21 L14 22 L14.5 15 L17 13 "
                          "L13 14 L12 18 L11 14 L7 13 L9.5 15 L10 22 L6 21 Z");
  const auto plume = shape("M2 7 Q3 1 12 1 Q21 1 22 7 L19 6 Q12 1 5 6 Z");
  marks["roman_field_commander_rome"] = helm + plume;
  marks["roman_legion_organizer_rome"] =
      fit(helm, 2, 5, 12, 16) + shape("M18 1 L22 6 L20 6 L20 22 L17 22 L17 6 L15 6 Z "
                                      "M15 8 L22 8 L22 15 L15 15 Z");
  marks["roman_veteran_consul_rome"] =
      fit(helm, 6, 3, 12, 16) +
      shape("M1 7 L4 10 L4 15 L1 12 Z M2 15 L6 17 L8 21 L4 19 Z "
            "M23 7 L20 10 L20 15 L23 12 Z M22 15 L18 17 L16 21 L20 19 Z "
            "M8 20 L16 20 L12 23 Z");
  const auto punic =
      fit(helm, 1.5, 7, 12, 15) + shape("M2 2 Q7.5 7 13 2 Q7.5 10 2 2 Z");
  marks["carthage_bow_commander_cartaghe"] = punic + short_bow;
  marks["carthage_spear_commander_cartaghe"] = punic + spear;
  marks["carthage_sword_commander_cartaghe"] = punic + sword;
  const auto skull =
      shape("M1 10 Q1 4 7 4 Q13 4 13 10 L13 14 L11 15 L11 19 L3 19 "
            "L3 15 L1 14 Z M3 9 L6 10 L6 13 L3 12 Z M11 9 L8 10 L8 13 L11 12 Z "
            "M7 13 L8.5 16 L5.5 16 Z");
  marks["skeleton_archer"] = skull + short_bow;
  marks["skeleton_swordsman"] = skull + sword;
  marks["iron_dragon"] =
      shape("M1 11 L5 7 L5 4 L8 5 Q12 5 17 1 L14 6 L19 5 L15 9 "
            "Q20 11 20 16 L23 15 L20 19 L22 22 L6 22 Q14 18 11 14 "
            "L6 17 L3 15 L8 12 L3 14 L1 13 Z "
            "M6 9 L11 7 L9 10 Z M14 11 Q18 14 16 19 L14 20 Q16 15 14 11 Z");
  marks["grave_priest"] = shape("M3 19 Q4 5 12 1 Q20 5 21 19 L15 22 L15 17 Q19 12 12 7 "
                                "Q5 12 9 17 L9 22 Z") +
                          fit(skull, 8.5, 10, 7, 9);
}

auto elephant() -> Path {
  return shape(
      "M1.5 6 Q4 2 8 4 Q12 1 16 4 Q20 2 22.5 6 L21 15 L17 12 L18 17 L15 15 "
      "L15 10 L14 10 L14 17 Q14 20 18 18 Q18 22 14 22 Q10 22 10 17 "
      "L10 10 L9 10 L9 15 L6 17 L7 12 L3 15 Z M5 6 L8 7 L8 10 Z M19 6 L16 7 L16 10 Z");
}

void buildings(Marks& marks) {
  // Gables and square merlons for Rome, stepped crowns and arches for Carthage.
  const Path gable = shape("M1.5 9 L12 2 L22.5 9 Z M9 7 L12 5 L15 7 Z");
  const Path lintel =
      shape("M2 5 L6 5 L6 3 L18 3 L18 5 L22 5 L21 9 L3 9 Z") - disc(12, 6, 1.8);
  const Path door = shape("M4 10.5 L20 10.5 L20 21 L15 21 L15 14 L9 14 L9 21 L4 21 Z");
  const Path arch =
      shape("M4 10.5 L20 10.5 L20 21 L15 21 L15 16 Q12 11 9 16 L9 21 L4 21 Z");
  marks["house_rome"] = gable + door;
  marks["house_cartaghe"] = arch + shape("M2 6 L6 6 Q12 -2 18 6 L22 6 L22 9 L2 9 Z");

  const auto steps =
      shape("M3 17.5 L21 17.5 L21 19.5 L23 19.5 L23 22 L1 22 L1 19.5 L3 19.5 Z");
  const auto columns =
      shape("M4 10 L7 10 L7 17 L4 17 Z M10.5 10 L13.5 10 L13.5 17 L10.5 17 Z "
            "M17 10 L20 10 L20 17 L17 17 Z");
  marks["temple_rome"] = gable + columns + steps;
  marks["temple_cartaghe"] = lintel + columns + steps;
  const auto pennant = shape("M10 1.5 L19 3 L12.5 6 L12.5 9 L10 9 Z");
  const auto tent = shape("M1 21 L11 8 L13 8 L23 21 L15 21 L12 13 L9 21 Z");
  marks["mercenary_camp_cartaghe"] = pennant + tent;
  marks["barracks_rome"] =
      pennant + shape("M1 13 L7 7 L17 7 L23 13 Z "
                      "M3 14.5 L21 14.5 L21 21 L15 21 L15 16.5 L9 16.5 L9 21 L3 21 Z");
  marks["barracks_cartaghe"] =
      mirror(pennant) +
      shape("M1 12 L5 7 L19 7 L23 12 L19 14 L12 10 L5 14 Z "
            "M3 14 L7 14 L7 21 L3 21 Z M17 14 L21 14 L21 21 L17 21 Z "
            "M8.5 14 L12 12 L15.5 14 L15.5 21 L8.5 21 Z") -
      disc(12, 17, 1.7);
  const Path stall =
      shape("M4 13 L6.5 13 L6.5 16 L17.5 16 L17.5 13 L20 13 L20 21 L4 21 Z");
  const Path awning =
      shape("M4 4 L20 4 L23 10 Q20 14 17 10 Q14.5 14 12 10 Q9.5 14 7 10 Q4 14 1 10 Z "
            "M7 5.5 L9 5.5 L8 9 L6 9 Z M15 5.5 L17 5.5 L18 9 L16 9 Z");
  marks["marketplace"] = awning + stall;
  marks["marketplace_rome"] = awning + stall + shape("M4 1 L20 1 L20 2.5 L4 2.5 Z");
  marks["marketplace_cartaghe"] = stall +
                                  shape("M1 10 L4 4 Q12 7 20 4 L23 10 Q20 14 17 10 "
                                        "Q14.5 14 12 10 Q9.5 14 7 10 Q4 14 1 10 Z") -
                                  disc(12, 8, 1.7);
  const auto field =
      shape("M1 17 L6 14 L18 14 L23 17 L23 21 L19 21 L16 16 L14 16 L16.5 21 "
            "L7.5 21 L10 16 L8 16 L5 21 L1 21 Z");
  const auto shoots =
      shape("M11 13 Q4 13 3 6 Q10 7 11 13 Z M13 13 Q20 13 21 6 Q14 7 13 13 Z "
            "M12 10 Q7 5 12 1 Q17 5 12 10 Z");
  marks["farm_rome"] = shoots + field;
  marks["farm_cartaghe"] =
      field + fit(shoots, 1, 4, 10, 9) + fit(arch + lintel, 11, 2, 11, 11);
  const Path turret =
      shape("M4 3 L8 3 L8 6 L10 6 L10 3 L14 3 L14 6 L16 6 L16 3 L20 3 L20 8 "
            "L17.5 10 L6.5 10 L4 8 Z");
  const Path platform =
      shape("M3.5 6 L7 6 L7 3 L17 3 L17 6 L20.5 6 L18 10 L6 10 Z") - disc(12, 6.5, 1.9);
  const auto tower =
      shape("M7 11.5 L17 11.5 L18.5 21.5 L5.5 21.5 Z M11 13 L13 13 L13 18 L11 18 Z");
  const auto curtain =
      shape("M2 12 L22 12 L22 20 L2 20 Z M11 13 L13 13 L13 17 L11 17 Z");
  const auto gate =
      shape("M2 11 L22 11 L22 21 L15.5 21 L15.5 17 Q12 10 8.5 17 L8.5 21 L2 21 Z");
  for (bool roman : {true, false}) {
    const QString suffix = roman ? "_rome" : "_cartaghe";
    const auto& crown = roman ? turret : platform;
    marks["defense_tower" + suffix] = crown + tower;
    const auto sides =
        fit(crown + tower, 1, 3, 7, 18) + fit(crown + tower, 16, 3, 7, 18);
    marks["wall" + suffix] = sides + fit(curtain, 9, 10, 6, 11);
    marks["wall_gate" + suffix] = sides + fit(gate, 7, 8, 10, 13);
    marks["wall_segment" + suffix] = fit(crown, 2, 4, 20, 6.5) + curtain;
  }
  marks["wall"] = shape("M2 4 L8 4 L8 8 L2 8 Z M10 4 L22 4 L22 8 L10 8 Z "
                        "M2 10 L14 10 L14 14 L2 14 Z M16 10 L22 10 L22 14 L16 14 Z "
                        "M2 16 L8 16 L8 20 L2 20 Z M10 16 L22 16 L22 20 L10 20 Z");
  marks["wall_ladder"] = shape(
      "M8 2 L11 2 L10 5 L18 5 L19 2 L22 2 L16 22 L13 22 L14 19 L6 19 L5 22 L2 22 Z "
      "M9.5 7 L17.5 7 L16.5 11 L8.5 11 Z M8 13 L16 13 L15 17 L7 17 Z");
  marks["castra_rome"] =
      fit(turret, 1.5, 3, 21, 6) + fit(door, 3, 10, 18, 12) -
      shape("M5 12 L7 12 L7 17 L5 17 Z M17 12 L19 12 L19 17 L17 17 Z");
  marks["fabrica_rome"] =
      shape("M1 10 L23 10 Q22 14 16 15 L15 18 L19 19 L19 22 L5 22 L5 19 "
            "L9 18 L8 15 L4 15 Z M9 8 Q6 5 11 1 L12 5 L16 2 L15 8 Z");
  marks["elephant_stables_cartaghe"] =
      fit(elephant(), 6, 7, 12, 15) +
      shape("M1 5 L5 2 L19 2 L23 5 L22 7 L22 21 L19 21 L19 6 L5 6 L5 21 L2 21 L2 7 Z");
  marks["magic_shrine_iron_sepulcher"] =
      steps +
      shape("M4 16 L4 9 Q5 4 12 1 Q19 4 20 9 L20 16 L16 16 L16 10 Q12 3 8 10 L8 16 Z "
            "M12 8 L15 12.5 L12 16.5 L9 12.5 Z");
}

void siege(Marks& marks) {
  const auto wheel = disc(6, 18, 3.8) - disc(6, 18, 1.6);
  const auto wheels = wheel + mirror(wheel);
  const auto chassis = wheels + shape("M2 12 L22 12 L22 15 L2 15 Z");
  const auto catapult = chassis +
                        shape("M5 12 L8 8 L11 12 Z M7 3 L9 1 L20 12 L16 12 Z") +
                        disc(5, 5, 3.5);
  const auto ballista =
      chassis + shape("M4 2 Q12 14 20 2 Q21 9 14 10 L14 12 L10 12 L10 10 Q3 9 4 2 Z "
                      "M10.5 8 L10.5 5 L8 5 L12 1 L16 5 L13.5 5 L13.5 8 Z");
  const auto ram = chassis + shape("M2 6 L16 6 L16 3 L23 7.5 L16 12 L16 9 L2 9 Z");
  const auto body = shape("M6 17 L8 9 L16 9 L18 17 Z M11 10 L13 10 L13 15 L11 15 Z");
  const auto siege_tower = fit(wheels, 4, 16, 16, 6) + body;
  marks["catapult_rome"] = catapult;
  marks["catapult_cartaghe"] = mirror(catapult) - disc(19, 5, 1.5);
  marks["ballista_rome"] = ballista;
  marks["ballista_cartaghe"] = ballista - shape("M8 13 L16 13 L16 14.5 L8 14.5 Z") +
                               shape("M2 6 L6 10 L2 10 Z M22 6 L18 10 L22 10 Z");
  marks["ram_rome"] =
      ram + shape("M5 2 L7 2 L7 13 L5 13 Z M12 2 L14 2 L14 13 L12 13 Z");
  marks["ram_cartaghe"] =
      mirror(ram) + shape("M10 12 L15 1 L20 12 L17 12 L15 7 L13 12 Z");
  marks["siege_tower_rome"] =
      siege_tower +
      shape("M4 2 L8 2 L8 5 L10 5 L10 2 L14 2 L14 5 L16 5 L16 2 L20 2 L20 8 L4 8 Z");
  marks["siege_tower_cartaghe"] =
      siege_tower + shape("M3 8 L4 5 L9 5 L9 2 L15 2 L15 5 L20 5 L21 8 Z");
}

} // namespace

auto unit_marks() -> QMap<QString, QPainterPath> {
  Marks marks;
  troops(marks);
  buildings(marks);
  siege(marks);
  marks["elephant_cartaghe"] = elephant();
  marks["wolf"] =
      shape("M2 2 L9 6 L15 6 L22 2 L20 12 L22 15 L17 16 L14 22 L10 22 L7 16 "
            "L2 15 L4 12 Z M6 9 L11 11 L10 14 L7 12 Z M18 9 L13 11 L14 14 L17 12 Z "
            "M9 17 L15 17 L12 20 Z");
  // A macaque's face: round ears, heavy brow, long lip.
  marks["monkey"] = disc(3.8, 10.5, 3.2) + disc(20.2, 10.5, 3.2) +
                    shape("M12 2 L18 4 L20 10 L19 16 L16 21 L12 22 L8 21 L5 16 L4 10 "
                          "L6 4 Z") -
                    disc(9, 10.5, 1.7) - disc(15, 10.5, 1.7) -
                    shape("M10 14.5 L11.2 14.5 L11 16 L10 16 Z M14 14.5 L12.8 14.5 "
                          "L13 16 L14 16 Z M8.5 18 L15.5 18 L14.5 19.2 L9.5 19.2 Z");
  marks["sheep"] = disc(6.5, 8.5, 4.5) + disc(11.5, 6.5, 4) + disc(15.5, 10, 4.5) +
                   disc(6, 13, 4.5) + disc(11, 14, 4.2) +
                   shape("M3 16 L6 16 L6 21 L3 21 Z M12 16 L15 16 L15 21 L12 21 Z "
                         "M16 5 L20 5 L23 11 L20 14 L16 10 Z") -
                   shape("M15 7 L17 7 L17 10 L20 13 L17 14 L15 10 Z");
  return marks;
}
