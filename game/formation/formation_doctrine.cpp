#include "formation_doctrine.h"

#include <QCoreApplication>

#include <algorithm>
#include <utility>

#include "formation_data_loader.h"
#include "game/util/asset_text.h"

namespace Game::Formation {

auto DoctrineLineRule::matches(RoleTagSet troop_roles) const -> bool {
  if (exclude != 0U && has_any_role(troop_roles, exclude)) {
    return false;
  }
  if (match_all != 0U && !has_all_roles(troop_roles, match_all)) {
    return false;
  }
  if (match_any != 0U) {
    return has_any_role(troop_roles, match_any);
  }
  return true;
}

auto FormationDoctrine::find_template(ArmyFormationIntent intent) const
    -> const DoctrineIntentTemplate* {
  auto it = intents.find(static_cast<int>(intent));
  return it == intents.end() ? nullptr : &it->second;
}

auto FormationDoctrine::resolve_template(ArmyFormationIntent intent) const
    -> const DoctrineIntentTemplate* {
  if (intent == ArmyFormationIntent::FactionDefault) {
    if (const auto* direct = find_template(ArmyFormationIntent::FactionDefault)) {
      return direct;
    }
    return find_template(default_intent);
  }
  if (const auto* direct = find_template(intent)) {
    return direct;
  }
  if (const auto* fallback = find_template(ArmyFormationIntent::FactionDefault)) {
    return fallback;
  }
  return find_template(default_intent);
}

auto FormationDoctrine::supports(ArmyFormationIntent intent) const -> bool {
  if (intent == ArmyFormationIntent::FactionDefault) {
    return true;
  }
  return find_template(intent) != nullptr;
}

auto DoctrineRegistry::instance() -> DoctrineRegistry& {
  static DoctrineRegistry registry;
  // The shipped doctrines load on first use. Loading registers through this
  // same accessor, so the flag goes up before it starts.
  if (!registry.m_loaded) {
    registry.m_loaded = true;
    registry.reset_to_defaults();
  }
  return registry;
}

void DoctrineRegistry::reset_to_defaults() {
  m_doctrines.clear();
  FormationDataLoader::load_doctrines();
}

void DoctrineRegistry::clear() {
  m_doctrines.clear();
}

void DoctrineRegistry::register_doctrine(FormationDoctrine doctrine) {
  auto const id = doctrine.id;
  m_doctrines[id] = std::move(doctrine);
}

auto DoctrineRegistry::find(const FormationDoctrineId& id) const
    -> const FormationDoctrine* {
  auto it = m_doctrines.find(id);
  return it == m_doctrines.end() ? nullptr : &it->second;
}

auto DoctrineRegistry::get_or_neutral(const FormationDoctrineId& id) const
    -> const FormationDoctrine& {
  if (const auto* found = find(id)) {
    return *found;
  }
  if (const auto* neutral = find(k_neutral_doctrine)) {
    return *neutral;
  }
  // No doctrine is loaded at all: one with no templates, which plans nothing.
  static const FormationDoctrine k_none;
  return k_none;
}

auto DoctrineRegistry::ids() const -> std::vector<FormationDoctrineId> {
  std::vector<FormationDoctrineId> out;
  out.reserve(m_doctrines.size());
  for (const auto& entry : m_doctrines) {
    out.push_back(entry.first);
  }
  std::sort(out.begin(), out.end());
  return out;
}

auto DoctrineRegistry::availability_reason(const FormationDoctrineId& doctrine_id,
                                           ArmyFormationIntent intent,
                                           RoleTagSet available_roles,
                                           int member_count) const -> std::string {

  if (member_count <= 0) {
    return QCoreApplication::translate("Formation", "No units selected.").toStdString();
  }
  const auto& doctrine = get_or_neutral(doctrine_id);
  if (is_battle_order_intent(intent) && doctrine.find_template(intent) == nullptr) {
    return QCoreApplication::translate("Formation", "%1 does not fight in this order.")
        .arg(Util::tr_asset(Util::k_formations_context, doctrine.display_name))
        .toStdString();
  }
  const auto* tmpl = doctrine.resolve_template(intent);
  if (tmpl == nullptr) {
    return QCoreApplication::translate("Formation",
                                       "%1 has no template for this intent.")
        .arg(Util::tr_asset(Util::k_formations_context, doctrine.display_name))
        .toStdString();
  }
  if (tmpl->required_roles != 0U &&
      !has_any_role(available_roles, tmpl->required_roles)) {
    return tmpl->requirement_hint.empty()
               ? QCoreApplication::translate(
                     "Formation",
                     "The selection lacks the troop types this formation needs.")
                     .toStdString()
               : Util::tr_asset_std(Util::k_formations_context, tmpl->requirement_hint);
  }
  if ((intent == ArmyFormationIntent::TriplexAcies ||
       intent == ArmyFormationIntent::ConvexCrescent) &&
      member_count < 3) {
    return QCoreApplication::translate("Formation",
                                       "This battle order needs at least three units.")
        .toStdString();
  }
  if (intent == ArmyFormationIntent::Encirclement && member_count < 3) {
    return QCoreApplication::translate("Formation",
                                       "Encirclement needs at least three units.")
        .toStdString();
  }
  return {};
}

} // namespace Game::Formation
