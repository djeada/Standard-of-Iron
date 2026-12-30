#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>

#include <gtest/gtest.h>
#include <vector>

#include "game/systems/nation_registry.h"
#include "tools/arena/building_panel.h"
#include "tools/arena/unit_panel.h"

namespace {

class ArenaPanelPopulationTest : public ::testing::Test {
protected:
  void SetUp() override { Game::Systems::NationRegistry::instance().clear(); }

  void TearDown() override { Game::Systems::NationRegistry::instance().clear(); }
};

void expect_all_combo_boxes_populated(QWidget& panel) {
  std::vector<QComboBox*> combo_boxes;
  for (QComboBox* combo_box : panel.findChildren<QComboBox*>()) {
    if (combo_box != nullptr) {
      combo_boxes.push_back(combo_box);
    }
  }

  ASSERT_FALSE(combo_boxes.empty());
  for (QComboBox* combo_box : combo_boxes) {
    EXPECT_GT(combo_box->count(), 0);
  }
}

} // namespace

TEST_F(ArenaPanelPopulationTest,
       UnitPanelPopulatesComboBoxesWithoutPreinitializedNationRegistry) {
  UnitPanel panel(Game::Systems::NationRegistry::instance());

  expect_all_combo_boxes_populated(panel);
  EXPECT_FALSE(panel.selected_nation_id().isEmpty());
  EXPECT_FALSE(panel.selected_unit_type_id().isEmpty());
}

TEST_F(ArenaPanelPopulationTest,
       BuildingPanelPopulatesComboBoxesWithoutPreinitializedNationRegistry) {
  BuildingPanel panel(Game::Systems::NationRegistry::instance());

  expect_all_combo_boxes_populated(panel);
  EXPECT_FALSE(panel.selected_nation_id().isEmpty());
  EXPECT_FALSE(panel.selected_building_type_id().isEmpty());
}

TEST_F(ArenaPanelPopulationTest, SpeedControlsSendOneUpdatePerEdit) {
  UnitPanel panel(Game::Systems::NationRegistry::instance());
  auto* slider = panel.findChild<QSlider*>(QStringLiteral("movementSpeedSlider"));
  auto* spin = panel.findChild<QDoubleSpinBox*>(QStringLiteral("movementSpeedSpin"));
  ASSERT_NE(slider, nullptr);
  ASSERT_NE(spin, nullptr);
  std::vector<float> updates;
  QObject::connect(&panel,
                   &UnitPanel::movement_speed_changed,
                   &panel,
                   [&](float speed) { updates.push_back(speed); });

  slider->setValue(35);
  EXPECT_DOUBLE_EQ(spin->value(), 3.5);
  ASSERT_EQ(updates.size(), 1U);
  EXPECT_FLOAT_EQ(updates.back(), 3.5F);

  spin->setValue(2.89);
  EXPECT_EQ(slider->value(), 29);
  ASSERT_EQ(updates.size(), 2U);
  EXPECT_FLOAT_EQ(updates.back(), 2.89F);
}

TEST_F(ArenaPanelPopulationTest, ScenarioSearchKeepsIdsAndRejectsEmptyResults) {
  UnitPanel panel(Game::Systems::NationRegistry::instance());
  auto* filter = panel.findChild<QLineEdit*>(QStringLiteral("scenarioSearch"));
  auto* choices = panel.findChild<QComboBox*>(QStringLiteral("scenarioChoices"));
  auto* load = panel.findChild<QPushButton*>(QStringLiteral("loadScenario"));
  ASSERT_NE(filter, nullptr);
  ASSERT_NE(choices, nullptr);
  ASSERT_NE(load, nullptr);
  int const count = choices->count();
  const QString id = QStringLiteral("spear_walk_contact");
  ASSERT_GE(choices->findData(id), 0);
  QString requested;
  QObject::connect(&panel,
                   &UnitPanel::load_scenario_requested,
                   &panel,
                   [&](const QString& value) { requested = value; });

  filter->setText(QStringLiteral("  SPEAR_WALK_CONTACT "));
  EXPECT_LT(choices->count(), count);
  EXPECT_EQ(choices->currentData().toString(), id);
  EXPECT_TRUE(requested.isEmpty());
  filter->clear();
  EXPECT_EQ(choices->count(), count);
  EXPECT_EQ(choices->currentData().toString(), id);
  load->click();
  EXPECT_EQ(requested, id);

  requested.clear();
  filter->setText(QStringLiteral("no such scenario [.*]"));
  EXPECT_EQ(choices->count(), 0);
  EXPECT_FALSE(load->isEnabled());
  load->click();
  EXPECT_TRUE(requested.isEmpty());
  filter->clear();
  EXPECT_TRUE(load->isEnabled());
  EXPECT_GE(choices->currentIndex(), 0);
}
