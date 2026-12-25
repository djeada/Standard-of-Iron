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

  Q_PROPERTY(QColor bg READ bg CONSTANT)
  Q_PROPERTY(QColor bgShade READ bgShade CONSTANT)
  Q_PROPERTY(QColor dim READ dim CONSTANT)

  Q_PROPERTY(QColor panelBase READ panelBase CONSTANT)
  Q_PROPERTY(QColor panelBr READ panelBr CONSTANT)
  Q_PROPERTY(QColor panelBorder READ panelBorder CONSTANT)

  Q_PROPERTY(QColor cardBase READ cardBase CONSTANT)
  Q_PROPERTY(QColor cardBaseA READ cardBaseA CONSTANT)
  Q_PROPERTY(QColor cardBaseB READ cardBaseB CONSTANT)
  Q_PROPERTY(QColor cardBorder READ cardBorder CONSTANT)

  Q_PROPERTY(QColor hover READ hover CONSTANT)
  Q_PROPERTY(QColor hoverBg READ hoverBg CONSTANT)
  Q_PROPERTY(QColor selected READ selected CONSTANT)
  Q_PROPERTY(QColor selectedBg READ selectedBg CONSTANT)
  Q_PROPERTY(QColor selectedBr READ selectedBr CONSTANT)

  Q_PROPERTY(QColor thumbBr READ thumbBr CONSTANT)
  Q_PROPERTY(QColor border READ border CONSTANT)

  Q_PROPERTY(QColor textMain READ textMain CONSTANT)
  Q_PROPERTY(QColor textBright READ textBright CONSTANT)
  Q_PROPERTY(QColor textSub READ textSub CONSTANT)
  Q_PROPERTY(QColor textSubLite READ textSubLite CONSTANT)
  Q_PROPERTY(QColor textDim READ textDim CONSTANT)
  Q_PROPERTY(QColor textHint READ textHint CONSTANT)

  Q_PROPERTY(QColor accent READ accent CONSTANT)
  Q_PROPERTY(QColor accentBright READ accentBright CONSTANT)
  Q_PROPERTY(QColor accentBr READ accentBr CONSTANT)

  Q_PROPERTY(QColor addColor READ addColor CONSTANT)
  Q_PROPERTY(QColor removeColor READ removeColor CONSTANT)

  Q_PROPERTY(QColor dangerBg READ dangerBg CONSTANT)
  Q_PROPERTY(QColor dangerBr READ dangerBr CONSTANT)

  Q_PROPERTY(QColor successBg READ successBg CONSTANT)
  Q_PROPERTY(QColor successBr READ successBr CONSTANT)
  Q_PROPERTY(QColor successText READ successText CONSTANT)
  Q_PROPERTY(QColor disabledBg READ disabledBg CONSTANT)

  Q_PROPERTY(QColor infoBg READ infoBg CONSTANT)
  Q_PROPERTY(QColor infoBr READ infoBr CONSTANT)
  Q_PROPERTY(QColor infoText READ infoText CONSTANT)

  Q_PROPERTY(QColor warningText READ warningText CONSTANT)

  Q_PROPERTY(QColor backgroundDeep READ backgroundDeep CONSTANT)
  Q_PROPERTY(QColor backgroundRaised READ backgroundRaised CONSTANT)
  Q_PROPERTY(QColor panelIron READ panelIron CONSTANT)
  Q_PROPERTY(QColor panelLeather READ panelLeather CONSTANT)
  Q_PROPERTY(QColor parchment READ parchment CONSTANT)
  Q_PROPERTY(QColor ink READ ink CONSTANT)
  Q_PROPERTY(QColor inkMuted READ inkMuted CONSTANT)
  Q_PROPERTY(QColor limewash READ limewash CONSTANT)
  Q_PROPERTY(QColor limewashEdge READ limewashEdge CONSTANT)
  Q_PROPERTY(QColor rubric READ rubric CONSTANT)

  Q_PROPERTY(QString textFamily READ textFamily CONSTANT)
  Q_PROPERTY(QColor textPrimary READ textPrimary CONSTANT)
  Q_PROPERTY(QColor textSecondary READ textSecondary CONSTANT)
  Q_PROPERTY(QColor textDisabled READ textDisabled CONSTANT)
  Q_PROPERTY(QColor borderSubtle READ borderSubtle CONSTANT)
  Q_PROPERTY(QColor borderStrong READ borderStrong CONSTANT)
  Q_PROPERTY(QColor warning READ warning CONSTANT)
  Q_PROPERTY(QColor danger READ danger CONSTANT)
  Q_PROPERTY(QColor success READ success CONSTANT)
  Q_PROPERTY(QColor selection READ selection CONSTANT)

  Q_PROPERTY(int spacingTiny READ spacingTiny NOTIFY metrics_changed)
  Q_PROPERTY(int spacingSmall READ spacingSmall NOTIFY metrics_changed)
  Q_PROPERTY(int spacingMedium READ spacingMedium NOTIFY metrics_changed)
  Q_PROPERTY(int spacingLarge READ spacingLarge NOTIFY metrics_changed)
  Q_PROPERTY(int spacingXLarge READ spacingXLarge NOTIFY metrics_changed)

  Q_PROPERTY(int radiusSmall READ radiusSmall CONSTANT)
  Q_PROPERTY(int radiusMedium READ radiusMedium CONSTANT)
  Q_PROPERTY(int radiusLarge READ radiusLarge CONSTANT)
  Q_PROPERTY(int radiusPanel READ radiusPanel CONSTANT)

  Q_PROPERTY(int animFast READ animFast CONSTANT)
  Q_PROPERTY(int animNormal READ animNormal CONSTANT)
  Q_PROPERTY(int animSlow READ animSlow CONSTANT)

  Q_PROPERTY(QVariantList playerColors READ playerColors NOTIFY player_colors_changed)
  Q_PROPERTY(QVariantList teamIcons READ teamIcons CONSTANT)
  Q_PROPERTY(QVariantMap unitIcons READ unitIcons CONSTANT)
  Q_PROPERTY(QVariantMap nationEmblems READ nationEmblems CONSTANT)

public:
  static auto instance() -> Theme*;
  static auto create(QQmlEngine* engine, QJSEngine* scriptEngine) -> Theme*;

  // The palette. The semantic tokens below hold the values; the older names
  // further down are kept for the screens that still use them and resolve to
  // the same colours, so there is one place to change a colour.
  //
  // Night sky, charcoal, limestone lettering and red standards. Map ink and
  // rubric share the same pigments on parchment.
  [[nodiscard]] static auto backgroundDeep() -> QColor;
  [[nodiscard]] static auto backgroundRaised() -> QColor { return {"#191A1E"}; }
  [[nodiscard]] static auto panelIron() -> QColor { return {"#232429"}; }
  [[nodiscard]] static auto panelLeather() -> QColor { return {"#392A24"}; }
  [[nodiscard]] static auto parchment() -> QColor { return {"#E4CA96"}; }
  [[nodiscard]] static auto ink() -> QColor { return {"#271B13"}; }
  [[nodiscard]] static auto inkMuted() -> QColor { return {"#56412A"}; }
  // Words over the open field, and the dark line that sets them off from it.
  [[nodiscard]] static auto limewash() -> QColor { return {"#FBF4E2"}; }
  [[nodiscard]] static auto limewashEdge() -> QColor { return {"#C02A1810"}; }
  [[nodiscard]] static auto rubric() -> QColor { return {"#841C19"}; }

  // The face everything is read in. main() makes it the application font, so
  // text that names no family gets it too.
  [[nodiscard]] static auto textFamily() -> QString {
    return QStringLiteral("Alegreya Sans");
  }

  [[nodiscard]] static auto textPrimary() -> QColor { return {"#FFF3D8"}; }
  [[nodiscard]] static auto textSecondary() -> QColor { return {"#D7CBB4"}; }
  [[nodiscard]] static auto textDisabled() -> QColor { return {"#9D998E"}; }
  [[nodiscard]] static auto borderSubtle() -> QColor { return {"#49453E"}; }
  [[nodiscard]] static auto borderStrong() -> QColor { return {"#8E7651"}; }
  [[nodiscard]] static auto accent() -> QColor;
  [[nodiscard]] static auto accentBright() -> QColor;
  [[nodiscard]] static auto selection() -> QColor { return {"#852B28"}; }
  [[nodiscard]] static auto disabledBg() -> QColor { return {"#202126"}; }
  [[nodiscard]] static auto warning() -> QColor { return {"#FFA955"}; }
  [[nodiscard]] static auto danger() -> QColor { return {"#FF8674"}; }
  [[nodiscard]] static auto success() -> QColor { return {"#9DDAAB"}; }
  [[nodiscard]] static auto dim() -> QColor { return {0, 0, 0, 150}; }

  [[nodiscard]] static auto bg() -> QColor { return backgroundRaised(); }
  [[nodiscard]] static auto bgShade() -> QColor { return backgroundDeep(); }

  [[nodiscard]] static auto panelBase() -> QColor { return panelLeather(); }
  [[nodiscard]] static auto panelBr() -> QColor { return borderStrong(); }
  [[nodiscard]] static auto panelBorder() -> QColor { return borderStrong(); }

  [[nodiscard]] static auto cardBase() -> QColor { return panelIron(); }
  [[nodiscard]] static auto cardBaseA() -> QColor {
    QColor c = panelLeather();
    c.setAlpha(204);
    return c;
  }
  [[nodiscard]] static auto cardBaseB() -> QColor { return panelIron(); }
  [[nodiscard]] static auto cardBorder() -> QColor { return borderStrong(); }

  [[nodiscard]] static auto hover() -> QColor { return {"#37353A"}; }
  [[nodiscard]] static auto hoverBg() -> QColor { return hover(); }
  [[nodiscard]] static auto selected() -> QColor { return selection(); }
  [[nodiscard]] static auto selectedBg() -> QColor { return selection(); }
  [[nodiscard]] static auto selectedBr() -> QColor { return selection(); }

  [[nodiscard]] static auto thumbBr() -> QColor { return borderStrong(); }
  [[nodiscard]] static auto border() -> QColor { return borderSubtle(); }

  [[nodiscard]] static auto textMain() -> QColor { return textPrimary(); }
  [[nodiscard]] static auto textBright() -> QColor { return textPrimary(); }
  [[nodiscard]] static auto textSub() -> QColor { return {"#BFB29B"}; }
  [[nodiscard]] static auto textSubLite() -> QColor { return textSecondary(); }
  [[nodiscard]] static auto textDim() -> QColor { return textDisabled(); }
  [[nodiscard]] static auto textHint() -> QColor { return {"#A29A87"}; }

  [[nodiscard]] static auto accentBr() -> QColor { return {"#B88B43"}; }

  [[nodiscard]] static auto addColor() -> QColor { return {"#3A9CA8"}; }
  [[nodiscard]] static auto removeColor() -> QColor { return danger(); }

  [[nodiscard]] static auto dangerBg() -> QColor { return {"#4a1e1e"}; }
  [[nodiscard]] static auto dangerBr() -> QColor { return {"#6b2d2d"}; }

  [[nodiscard]] static auto successBg() -> QColor { return {"#1e4a2c"}; }
  [[nodiscard]] static auto successBr() -> QColor { return {"#2d6b3f"}; }
  [[nodiscard]] static auto successText() -> QColor { return success(); }

  [[nodiscard]] static auto infoBg() -> QColor { return {"#30291F"}; }
  [[nodiscard]] static auto infoBr() -> QColor { return borderStrong(); }
  [[nodiscard]] static auto infoText() -> QColor { return {"#F5D394"}; }

  [[nodiscard]] static auto warningText() -> QColor { return warning(); }

  [[nodiscard]] static auto scaled(int base) -> int;

  [[nodiscard]] static auto spacingTiny() -> int { return scaled(4); }
  [[nodiscard]] static auto spacingSmall() -> int { return scaled(8); }
  [[nodiscard]] static auto spacingMedium() -> int { return scaled(12); }
  [[nodiscard]] static auto spacingLarge() -> int { return scaled(16); }
  [[nodiscard]] static auto spacingXLarge() -> int { return scaled(20); }

  // Worked metal has crisp edges: corners are cut (Design.Metrics chamfers),
  // and the radii only take the pixel edge off small controls.
  [[nodiscard]] static auto radiusSmall() -> int { return 0; }
  [[nodiscard]] static auto radiusMedium() -> int { return 0; }
  [[nodiscard]] static auto radiusLarge() -> int { return 0; }
  [[nodiscard]] static auto radiusPanel() -> int { return 0; }

  [[nodiscard]] static auto animFast() -> int { return 120; }
  [[nodiscard]] static auto animNormal() -> int { return 160; }
  [[nodiscard]] static auto animSlow() -> int { return 200; }

  [[nodiscard]] static auto playerColors() -> QVariantList;
  Q_INVOKABLE QString playerColorHex(int index) const;
  Q_INVOKABLE int preferredPlayerColor(const QString& nation,
                                       const QVariantList& used) const;
  [[nodiscard]] static auto teamIcons() -> QVariantList;
  Q_INVOKABLE QColor factionAccent(const QString& nation, bool deep) const;
  [[nodiscard]] static auto unitIcons() -> QVariantMap;
  [[nodiscard]] static auto nationEmblems() -> QVariantMap;

  [[nodiscard]] static auto widgetStyleSheet() -> QString;

signals:
  void metrics_changed();

  void player_colors_changed();

private:
  explicit Theme(QObject* parent = nullptr);
  static Theme* m_instance;
};

#endif
