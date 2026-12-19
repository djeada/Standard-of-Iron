#include "environment_panel.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/map/environment_lighting.h"
#include "game/map/map_definition.h"
#include "map_data.h"
#include "map_json_keys.h"

namespace MapEditor {

auto create_environment_panel(MapData* map_data, QWidget* parent) -> QWidget* {
  auto* panel = new QWidget(parent);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(10, 10, 10, 10);
  layout->setSpacing(10);

  auto* title = new QLabel("Environment Lighting", panel);
  title->setObjectName("panelTitle");
  layout->addWidget(title);

  auto* description =
      new QLabel("Author the battle clock, lighting profile, atmosphere, and weather. "
                 "Named legacy times are imported as exact clock values.",
                 panel);
  description->setObjectName("panelIntro");
  description->setWordWrap(true);
  layout->addWidget(description);

  auto* form_group = new QGroupBox("Time and profile", panel);
  auto* form = new QFormLayout(form_group);

  auto* time = new QDoubleSpinBox(form_group);
  time->setKeyboardTracking(false);
  time->setRange(0.0, 23.99);
  time->setDecimals(2);
  time->setSingleStep(0.25);
  time->setSuffix(" h");
  form->addRow("Start time", time);

  auto* mode = new QComboBox(form_group);
  mode->addItem("Locked", "locked");
  mode->addItem("Scripted", "scripted");
  mode->addItem("Continuous", "continuous");
  form->addRow("Time mode", mode);

  auto* day_length = new QDoubleSpinBox(form_group);
  day_length->setKeyboardTracking(false);
  day_length->setRange(1.0, 86400.0);
  day_length->setDecimals(0);
  day_length->setSingleStep(60.0);
  day_length->setSuffix(" s");
  form->addRow("Day length", day_length);

  auto* profile = new QComboBox(form_group);
  profile->setEditable(true);
  profile->addItems({"mediterranean_summer",
                     "delta_haze",
                     "canyon_dry",
                     "pine_overcast",
                     "alpine_clear",
                     "river_mist",
                     "iberian_high_sun",
                     "arena_neutral",
                     "iron_sepulcher"});
  form->addRow("Lighting profile", profile);

  auto* fog = new QDoubleSpinBox(form_group);
  fog->setKeyboardTracking(false);
  fog->setRange(-1.0, 0.10);
  fog->setDecimals(4);
  fog->setSingleStep(0.001);
  fog->setSpecialValueText("Profile");
  form->addRow("Fog density", fog);

  auto* exposure = new QDoubleSpinBox(form_group);
  exposure->setKeyboardTracking(false);
  exposure->setRange(-1.0, 2.5);
  exposure->setDecimals(2);
  exposure->setSingleStep(0.05);
  exposure->setSpecialValueText("Profile");
  form->addRow("Exposure", exposure);
  layout->addWidget(form_group);

  auto* weather_group = new QGroupBox("Weather preview", panel);
  auto* weather_form = new QFormLayout(weather_group);
  auto* weather = new QComboBox(weather_group);
  weather->addItem("Off", "off");
  weather->addItem("Rain", "rain");
  weather->addItem("Snow", "snow");
  weather_form->addRow("Weather", weather);
  auto* weather_intensity = new QDoubleSpinBox(weather_group);
  weather_intensity->setRange(0.0, 1.0);
  weather_intensity->setDecimals(2);
  weather_intensity->setSingleStep(0.05);
  weather_form->addRow("Intensity", weather_intensity);
  auto* wind_strength = new QDoubleSpinBox(weather_group);
  wind_strength->setRange(0.0, 3.0);
  wind_strength->setDecimals(2);
  wind_strength->setSingleStep(0.05);
  weather_form->addRow("Wind strength", wind_strength);
  auto* wind_direction = new QDoubleSpinBox(weather_group);
  wind_direction->setRange(0.0, 359.0);
  wind_direction->setDecimals(0);
  wind_direction->setSingleStep(15.0);
  wind_direction->setSuffix("°");
  wind_direction->setToolTip(
      "Compass bearing the wind blows towards; drives both particles and drift.");
  weather_form->addRow("Wind direction", wind_direction);
  auto* shadow_quality = new QComboBox(weather_group);
  shadow_quality->addItems({"Low", "Medium", "High", "Ultra"});
  shadow_quality->setCurrentText("High");
  shadow_quality->setToolTip(
      "Preview choice for Arena; runtime quality remains a player graphics setting.");
  weather_form->addRow("Shadow preview", shadow_quality);
  layout->addWidget(weather_group);

  auto* sun = new QLabel(panel);
  sun->setObjectName("panelHint");
  sun->setWordWrap(true);
  layout->addWidget(sun);
  layout->addStretch(1);

  auto refresh = [=,
                  last_environment = QJsonObject(),
                  last_rain = QJsonObject(),
                  initialized = false]() mutable {
    const QJsonObject environment = map_data->environment();
    const QJsonObject rain = map_data->rain();
    if (initialized && environment == last_environment && rain == last_rain) {
      return;
    }
    initialized = true;
    last_environment = environment;
    last_rain = rain;
    const QSignalBlocker block_time(time);
    const QSignalBlocker block_mode(mode);
    const QSignalBlocker block_day_length(day_length);
    const QSignalBlocker block_profile(profile);
    const QSignalBlocker block_fog(fog);
    const QSignalBlocker block_exposure(exposure);
    const QSignalBlocker block_weather(weather);
    const QSignalBlocker block_weather_intensity(weather_intensity);

    const QSignalBlocker block_wind_strength(wind_strength);
    const QSignalBlocker block_wind_direction(wind_direction);

    const double hour = environment.value(MapJsonKeys::start_time).toDouble(13.0);
    time->setValue(hour);
    const QString mode_value =
        environment.value(MapJsonKeys::time_mode).toString("locked");
    mode->setCurrentIndex(std::max(0, mode->findData(mode_value)));
    day_length->setValue(
        environment.value(MapJsonKeys::day_length_seconds).toDouble(1800.0));
    profile->setCurrentText(environment.value(MapJsonKeys::lighting_profile)
                                .toString("mediterranean_summer"));
    fog->setValue(environment.contains(MapJsonKeys::fog_density)
                      ? environment.value(MapJsonKeys::fog_density).toDouble()
                      : -1.0);
    exposure->setValue(environment.contains(MapJsonKeys::exposure)
                           ? environment.value(MapJsonKeys::exposure).toDouble()
                           : -1.0);

    const bool enabled = rain.value("enabled").toBool(false);
    const QString weather_value =
        enabled ? rain.value("type").toString("rain") : QStringLiteral("off");
    weather->setCurrentIndex(std::max(0, weather->findData(weather_value)));
    const QJsonValue intensity_value = rain.value("intensity");
    weather_intensity->setValue(
        intensity_value.isString()
            ? static_cast<double>(
                  Game::Map::parse_weather_intensity(intensity_value.toString(), 0.5F))
            : intensity_value.toDouble(0.5));
    weather_intensity->setEnabled(enabled);
    wind_strength->setValue(rain.value("wind_strength").toDouble(0.0));
    wind_strength->setEnabled(enabled);
    wind_direction->setValue(rain.value("wind_direction").toDouble(45.0));
    wind_direction->setEnabled(enabled);

    const auto lighting =
        Game::Map::lighting_for_hour(static_cast<float>(hour), profile->currentText());
    const QVector3D direction = lighting.primary_direction.normalized();
    const double elevation_degrees =
        qRadiansToDegrees(std::asin(std::clamp(direction.y(), -1.0F, 1.0F)));
    const double azimuth_degrees =
        qRadiansToDegrees(std::atan2(direction.x(), direction.z()));
    const QString phase =
        elevation_degrees <= 0.0
            ? QStringLiteral("moonlight / below horizon")
            : (elevation_degrees < 20.0 ? QStringLiteral("low-angle light")
                                        : QStringLiteral("high sun"));
    sun->setText(QString("Sun-direction preview: %1 — %2° elevation, %3° azimuth "
                         "(profile \"%4\"). Team colors and selection markers retain a "
                         "readability floor in every profile.")
                     .arg(phase)
                     .arg(elevation_degrees, 0, 'f', 0)
                     .arg(azimuth_degrees, 0, 'f', 0)
                     .arg(profile->currentText()));
  };

  const auto write_environment = [=]() {
    QJsonObject environment = map_data->environment();
    environment[MapJsonKeys::start_time] = time->value();
    environment[MapJsonKeys::time_mode] = mode->currentData().toString();
    environment[MapJsonKeys::day_length_seconds] = day_length->value();
    environment[MapJsonKeys::lighting_profile] = profile->currentText();
    if (fog->value() < 0.0) {
      environment.remove(MapJsonKeys::fog_density);
    } else {
      environment[MapJsonKeys::fog_density] = fog->value();
    }
    if (exposure->value() < 0.0) {
      environment.remove(MapJsonKeys::exposure);
    } else {
      environment[MapJsonKeys::exposure] = exposure->value();
    }
    map_data->set_environment(environment);
  };

  QObject::connect(time,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_environment(); });
  QObject::connect(mode,
                   qOverload<int>(&QComboBox::currentIndexChanged),
                   panel,
                   [=](int) { write_environment(); });
  QObject::connect(day_length,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_environment(); });
  QObject::connect(
      profile->lineEdit(), &QLineEdit::editingFinished, panel, write_environment);
  QObject::connect(fog,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_environment(); });
  QObject::connect(exposure,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_environment(); });

  const auto write_weather = [=]() {
    QJsonObject rain = map_data->rain();
    const QString selected = weather->currentData().toString();
    rain["enabled"] = selected != QStringLiteral("off");
    rain["type"] = selected == QStringLiteral("snow") ? "snow" : "rain";
    rain["intensity"] = weather_intensity->value();
    rain["wind_strength"] = wind_strength->value();
    rain["wind_direction"] = wind_direction->value();
    map_data->set_rain(rain);
  };
  QObject::connect(weather,
                   qOverload<int>(&QComboBox::currentIndexChanged),
                   panel,
                   [=](int) { write_weather(); });
  QObject::connect(weather_intensity,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_weather(); });
  QObject::connect(wind_strength,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_weather(); });
  QObject::connect(wind_direction,
                   qOverload<double>(&QDoubleSpinBox::valueChanged),
                   panel,
                   [=](double) { write_weather(); });
  refresh();
  QObject::connect(map_data, &MapData::data_changed, panel, std::move(refresh));
  return panel;
}

} // namespace MapEditor
