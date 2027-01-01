#ifndef THEME_H
#define THEME_H

#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class Theme : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON

  Q_PROPERTY(QColor backgroundDeep READ backgroundDeep CONSTANT)
  Q_PROPERTY(QColor parchment READ parchment CONSTANT)
  Q_PROPERTY(QColor ink READ ink CONSTANT)
  Q_PROPERTY(QColor inkMuted READ inkMuted CONSTANT)
  Q_PROPERTY(QColor limewash READ limewash CONSTANT)
  Q_PROPERTY(QColor limewashEdge READ limewashEdge CONSTANT)
  Q_PROPERTY(QColor rubric READ rubric CONSTANT)

  Q_PROPERTY(QString textFamily READ textFamily CONSTANT)
  Q_PROPERTY(QColor selection READ selection CONSTANT)

  Q_PROPERTY(int spacingTiny READ spacingTiny NOTIFY metrics_changed)
  Q_PROPERTY(int spacingSmall READ spacingSmall NOTIFY metrics_changed)
  Q_PROPERTY(int spacingMedium READ spacingMedium NOTIFY metrics_changed)
  Q_PROPERTY(int spacingLarge READ spacingLarge NOTIFY metrics_changed)
  Q_PROPERTY(int spacingXLarge READ spacingXLarge NOTIFY metrics_changed)

  Q_PROPERTY(QVariantList playerColors READ playerColors NOTIFY player_colors_changed)
  Q_PROPERTY(QVariantList teamIcons READ teamIcons CONSTANT)
  Q_PROPERTY(QVariantMap nationEmblems READ nationEmblems CONSTANT)

public:
  static auto instance() -> Theme*;
  static auto create(QQmlEngine* engine, QJSEngine* scriptEngine) -> Theme*;

  // Everything the game writes is ink on limewash or parchment
  // (ui/qml/design/Theme.qml). Dark tones remain behind the battlefield.
  [[nodiscard]] static auto backgroundDeep() -> QColor;
  [[nodiscard]] static auto backgroundRaised() -> QColor { return {"#191A1E"}; }
  [[nodiscard]] static auto panelIron() -> QColor { return {"#232429"}; }
  [[nodiscard]] static auto panelLeather() -> QColor { return {"#392A24"}; }
  [[nodiscard]] static auto parchment() -> QColor { return {"#CBB88F"}; }
  [[nodiscard]] static auto ink() -> QColor { return {"#271B13"}; }
  [[nodiscard]] static auto inkMuted() -> QColor { return {"#4A3722"}; }
  // Words over the open field, and the dark line that sets them off from it.
  [[nodiscard]] static auto limewash() -> QColor { return {"#F3E8CF"}; }
  [[nodiscard]] static auto limewashEdge() -> QColor { return {"#C02A1810"}; }
  [[nodiscard]] static auto rubric() -> QColor { return {"#7A1715"}; }

  // The face everything is read in. main() makes it the application font, so
  // text that names no family gets it too.
  [[nodiscard]] static auto textFamily() -> QString {
    return QStringLiteral("Alegreya Sans");
  }

  [[nodiscard]] static auto textPrimary() -> QColor { return {"#FFF3D8"}; }
  [[nodiscard]] static auto textSecondary() -> QColor { return {"#D7CBB4"}; }
  [[nodiscard]] static auto textDisabled() -> QColor { return {"#9D998E"}; }
  [[nodiscard]] static auto borderSubtle() -> QColor { return {"#49453E"}; }
  [[nodiscard]] static auto accent() -> QColor;
  [[nodiscard]] static auto accentBright() -> QColor;
  [[nodiscard]] static auto selection() -> QColor { return {"#852B28"}; }
  [[nodiscard]] static auto disabledBg() -> QColor { return {"#202126"}; }
  [[nodiscard]] static auto warning() -> QColor { return {"#FFA955"}; }
  [[nodiscard]] static auto danger() -> QColor { return {"#FF8674"}; }
  [[nodiscard]] static auto success() -> QColor { return {"#9DDAAB"}; }

  [[nodiscard]] static auto hover() -> QColor { return {"#37353A"}; }

  [[nodiscard]] static auto infoBg() -> QColor { return {"#30291F"}; }

  [[nodiscard]] static auto scaled(int base) -> int;

  [[nodiscard]] static auto spacingTiny() -> int { return scaled(4); }
  [[nodiscard]] static auto spacingSmall() -> int { return scaled(8); }
  [[nodiscard]] static auto spacingMedium() -> int { return scaled(12); }
  [[nodiscard]] static auto spacingLarge() -> int { return scaled(16); }
  [[nodiscard]] static auto spacingXLarge() -> int { return scaled(20); }

  [[nodiscard]] static auto playerColors() -> QVariantList;
  Q_INVOKABLE QString playerColorHex(int index) const;
  Q_INVOKABLE int preferredPlayerColor(const QString& nation,
                                       const QVariantList& used) const;
  [[nodiscard]] static auto teamIcons() -> QVariantList;
  Q_INVOKABLE QColor factionAccent(const QString& nation) const;
  [[nodiscard]] static auto nationEmblems() -> QVariantMap;

  // The same colours for Qt Widgets, rich text and hand-painted tool HUDs.
  struct ToolPalette {
    QColor paper;
    QColor ink;
    QColor muted;
    QColor rubric;
    QColor pigment;
    QColor good;
    QColor warning;
    QColor danger;
    bool high_contrast;
  };

  [[nodiscard]] static auto toolPalette() -> ToolPalette;
  [[nodiscard]] static auto widgetStyleSheet() -> QString;

signals:
  void metrics_changed();

  void player_colors_changed();

private:
  explicit Theme(QObject* parent = nullptr);
  static Theme* m_instance;
};

#endif
