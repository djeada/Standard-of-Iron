#pragma once

#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <source_location>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../systems/resource_types.h"
#include "../units/spawn_type.h"
#include "entity.h"
#include "local_audience.h"

namespace Engine::Core {

class Event {
public:
  Event() = default;
  Event(const Event&) = default;
  Event(Event&&) = default;
  auto operator=(const Event&) -> Event& = default;
  auto operator=(Event&&) -> Event& = default;
  virtual ~Event() = default;
  [[nodiscard]] virtual auto get_type_name() const -> const char* { return "Event"; }
};

template <typename T>
using EventHandler = std::function<void(const T&)>;

using SubscriptionHandle = std::size_t;

struct EventStats {
  size_t publish_count = 0;
  size_t subscriber_count = 0;
};

class EventManager {
public:
  static auto instance() -> EventManager&;

  static auto process_bus() -> EventManager&;

  template <typename T>
  auto subscribe(EventHandler<T> handler) -> SubscriptionHandle {
    static_assert(std::is_base_of_v<Event, T>, "T must inherit from Event");
    std::lock_guard<std::mutex> const lock(m_mutex);

    SubscriptionHandle const handle = m_next_handle++;
    auto wrapper = [handler](const void* event) {
      handler(*static_cast<const T*>(event));
    };
    HandlerEntry const entry{handle, wrapper};
    m_handlers[std::type_index(typeid(T))].push_back(entry);

    m_stats[std::type_index(typeid(T))].subscriber_count++;

    return handle;
  }

  template <typename T>
  void unsubscribe(SubscriptionHandle handle) {
    static_assert(std::is_base_of_v<Event, T>, "T must inherit from Event");
    std::lock_guard<std::mutex> const lock(m_mutex);

    auto it = m_handlers.find(std::type_index(typeid(T)));
    if (it != m_handlers.end()) {
      auto& handlers = it->second;
      auto size_before = handlers.size();
      handlers.erase(std::remove_if(handlers.begin(),
                                    handlers.end(),
                                    [handle](const HandlerEntry& e) {
                                      return e.handle == handle;
                                    }),
                     handlers.end());

      if (handlers.size() < size_before) {
        m_stats[std::type_index(typeid(T))].subscriber_count--;
      }
    }
  }

  template <typename T>
  void publish(const T& event) {
    static_assert(std::is_base_of_v<Event, T>, "T must inherit from Event");
    std::vector<HandlerEntry> handlers_copy;

    {
      std::lock_guard<std::mutex> const lock(m_mutex);
      auto it = m_handlers.find(std::type_index(typeid(T)));
      if (it != m_handlers.end()) {
        handlers_copy = it->second;
        m_stats[std::type_index(typeid(T))].publish_count++;
      }
    }

    for (const auto& entry : handlers_copy) {
      entry.handler(&event);
    }
  }

  auto get_stats(const std::type_index& event_type) const -> EventStats {
    std::lock_guard<std::mutex> const lock(m_mutex);
    auto it = m_stats.find(event_type);
    if (it != m_stats.end()) {
      return it->second;
    }
    return EventStats{};
  }

  auto get_subscriber_count(const std::type_index& event_type) const -> size_t {
    std::lock_guard<std::mutex> const lock(m_mutex);
    auto it = m_handlers.find(event_type);
    if (it != m_handlers.end()) {
      return it->second.size();
    }
    return 0;
  }

  void clear_all_subscriptions() {
    std::lock_guard<std::mutex> const lock(m_mutex);
    m_handlers.clear();
    m_stats.clear();
  }

private:
  struct HandlerEntry {
    SubscriptionHandle handle;
    std::function<void(const void*)> handler;
  };

  mutable std::mutex m_mutex;
  std::unordered_map<std::type_index, std::vector<HandlerEntry>> m_handlers;
  std::unordered_map<std::type_index, EventStats> m_stats;
  SubscriptionHandle m_next_handle = 1;
};

template <typename T>
class ScopedEventSubscription {
public:
  ScopedEventSubscription()
      : m_handle(0) {}

  ScopedEventSubscription(EventHandler<T> handler)
      : m_bus(&EventManager::instance())
      , m_handle(m_bus->subscribe<T>(handler)) {}

  ~ScopedEventSubscription() { unsubscribe(); }

  ScopedEventSubscription(const ScopedEventSubscription&) = delete;
  auto operator=(const ScopedEventSubscription&) -> ScopedEventSubscription& = delete;

  ScopedEventSubscription(ScopedEventSubscription&& other) noexcept
      : m_bus(other.m_bus)
      , m_handle(other.m_handle) {
    other.m_bus = nullptr;
    other.m_handle = 0;
  }

  auto operator=(ScopedEventSubscription&& other) noexcept -> ScopedEventSubscription& {
    if (this != &other) {
      unsubscribe();
      m_bus = other.m_bus;
      m_handle = other.m_handle;
      other.m_bus = nullptr;
      other.m_handle = 0;
    }
    return *this;
  }

  void unsubscribe() {
    if (m_handle != 0 && m_bus != nullptr) {
      m_bus->unsubscribe<T>(m_handle);
    }
    m_bus = nullptr;
    m_handle = 0;
  }

private:
  EventManager* m_bus = nullptr;
  SubscriptionHandle m_handle;
};

class UnitSelectedEvent : public Event {
public:
  UnitSelectedEvent(EntityID unit_id)
      : unit_id(unit_id) {}
  EntityID unit_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "UNIT_SELECTED";
  }
};

class InvalidCellEjectedEvent : public Event {
public:
  InvalidCellEjectedEvent(EntityID id, const QVector3D& origin, const QVector3D& exit)
      : unit_id(id)
      , from(origin)
      , to(exit) {}

  EntityID unit_id;
  QVector3D from;
  QVector3D to;

  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "INVALID_CELL_EJECTED";
  }
};

class UnitDiedEvent : public Event {
public:
  UnitDiedEvent(EntityID unit_id,
                int owner_id,
                Game::Units::SpawnType spawn_type,
                EntityID killer_id = 0,
                int killer_owner_id = 0,
                bool disbanded = false)
      : unit_id(unit_id)
      , owner_id(owner_id)
      , spawn_type(spawn_type)
      , killer_id(killer_id)
      , killer_owner_id(killer_owner_id)
      , disbanded(disbanded) {}
  EntityID unit_id;
  int owner_id;
  Game::Units::SpawnType spawn_type;
  EntityID killer_id;
  int killer_owner_id;

  bool disbanded;
};

class UnitSpawnedEvent : public Event {
public:
  UnitSpawnedEvent(EntityID unit_id,
                   int owner_id,
                   Game::Units::SpawnType spawn_type,
                   bool is_initial_spawn = true)
      : unit_id(unit_id)
      , owner_id(owner_id)
      , spawn_type(spawn_type)
      , is_initial_spawn(is_initial_spawn) {}
  EntityID unit_id;
  int owner_id;
  Game::Units::SpawnType spawn_type;
  bool is_initial_spawn;
};

class UnitRecruitedEvent : public Event {
public:
  UnitRecruitedEvent(EntityID unit_id, int owner_id, Game::Units::SpawnType spawn_type)
      : unit_id(unit_id)
      , owner_id(owner_id)
      , spawn_type(spawn_type) {}
  EntityID unit_id;
  int owner_id;
  Game::Units::SpawnType spawn_type;
};

class BuildingAttackedEvent : public Event {
public:
  BuildingAttackedEvent(EntityID building_id,
                        int owner_id,
                        Game::Units::SpawnType building_type,
                        EntityID attacker_id = 0,
                        int attacker_owner_id = 0,
                        int damage = 0)
      : building_id(building_id)
      , owner_id(owner_id)
      , building_type(building_type)
      , attacker_id(attacker_id)
      , attacker_owner_id(attacker_owner_id)
      , damage(damage) {}
  EntityID building_id;
  int owner_id;
  Game::Units::SpawnType building_type;
  EntityID attacker_id;
  int attacker_owner_id;
  int damage;
};

class BarrackCapturedEvent : public Event {
public:
  BarrackCapturedEvent(EntityID barrack_id,
                       int previous_owner_id,
                       int new_owner_id,
                       bool gold_vein = false)
      : barrack_id(barrack_id)
      , previous_owner_id(previous_owner_id)
      , new_owner_id(new_owner_id)
      , gold_vein(gold_vein) {}
  EntityID barrack_id;
  int previous_owner_id;
  int new_owner_id;
  // Taken in the same way, but it brings no camp and no reserve.
  bool gold_vein;
};

class ContextActionsChangedEvent : public Event {
public:
  ContextActionsChangedEvent() = default;
};

class UndeadZoneAwakenedEvent : public Event {
public:
  UndeadZoneAwakenedEvent(QString zone_id,
                          float world_x,
                          float world_z,
                          int zone_owner_id,
                          int woken_by_owner_id)
      : zone_id(std::move(zone_id))
      , world_x(world_x)
      , world_z(world_z)
      , zone_owner_id(zone_owner_id)
      , woken_by_owner_id(woken_by_owner_id) {}
  QString zone_id;
  float world_x;
  float world_z;
  int zone_owner_id;
  int woken_by_owner_id;
};

enum class UndeadZonePhase : std::uint8_t {
  Stirring,
  Cleared
};

class UndeadZonePhaseEvent : public Event {
public:
  UndeadZonePhaseEvent(QString zone_id,
                       UndeadZonePhase phase,
                       int zone_owner_id,
                       float seconds_until_wave = 0.0F)
      : zone_id(std::move(zone_id))
      , phase(phase)
      , zone_owner_id(zone_owner_id)
      , seconds_until_wave(seconds_until_wave) {}
  QString zone_id;
  UndeadZonePhase phase;
  int zone_owner_id;
  float seconds_until_wave;
};

class AiAttackLaunchedEvent : public Event {
public:
  AiAttackLaunchedEvent(int attacker_owner_id, int target_owner_id, EntityID target_id)
      : attacker_owner_id(attacker_owner_id)
      , target_owner_id(target_owner_id)
      , target_id(target_id) {}
  int attacker_owner_id;
  int target_owner_id;
  EntityID target_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "AI_ATTACK_LAUNCHED";
  }
};

class OwnerUnderAttackEvent : public Event {
public:
  OwnerUnderAttackEvent(int owner_id, int attacker_owner_id)
      : owner_id(owner_id)
      , attacker_owner_id(attacker_owner_id) {}
  int owner_id;
  int attacker_owner_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "OWNER_UNDER_ATTACK";
  }
};

class OwnersFirstContactEvent : public Event {
public:
  OwnersFirstContactEvent(int owner_id, int other_owner_id)
      : owner_id(owner_id)
      , other_owner_id(other_owner_id) {}
  int owner_id;
  int other_owner_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "OWNERS_FIRST_CONTACT";
  }
};

class OwnerHeavyLossesEvent : public Event {
public:
  OwnerHeavyLossesEvent(int owner_id, int killer_owner_id, int losses)
      : owner_id(owner_id)
      , killer_owner_id(killer_owner_id)
      , losses(losses) {}
  int owner_id;
  int killer_owner_id;
  int losses;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "OWNER_HEAVY_LOSSES";
  }
};

class OwnerNearDefeatEvent : public Event {
public:
  explicit OwnerNearDefeatEvent(int owner_id)
      : owner_id(owner_id) {}
  int owner_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "OWNER_NEAR_DEFEAT";
  }
};

class OwnerEliminatedEvent : public Event {
public:
  OwnerEliminatedEvent(int owner_id, int by_owner_id)
      : owner_id(owner_id)
      , by_owner_id(by_owner_id) {}
  int owner_id;
  int by_owner_id;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "OWNER_ELIMINATED";
  }
};

class MissionWaveIncomingEvent : public Event {
public:
  MissionWaveIncomingEvent(int owner_id,
                           int phase_index,
                           int phase_count,
                           bool final_wave)
      : owner_id(owner_id)
      , phase_index(phase_index)
      , phase_count(phase_count)
      , final_wave(final_wave) {}
  int owner_id;
  int phase_index;
  int phase_count;
  bool final_wave;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "MISSION_WAVE_INCOMING";
  }
};

class MissionWaveClearedEvent : public Event {
public:
  MissionWaveClearedEvent(int owner_id,
                          int phase_index,
                          int phase_count,
                          bool final_wave)
      : owner_id(owner_id)
      , phase_index(phase_index)
      , phase_count(phase_count)
      , final_wave(final_wave) {}
  int owner_id;
  int phase_index;
  int phase_count;
  bool final_wave;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "MISSION_WAVE_CLEARED";
  }
};

enum class AmbientState {
  PEACEFUL,
  TENSE,
  COMBAT,
  VICTORY,
  DEFEAT
};

class AmbientStateChangedEvent : public Event {
public:
  AmbientStateChangedEvent(AmbientState new_state, AmbientState previous_state)
      : new_state(new_state)
      , previous_state(previous_state) {}
  AmbientState new_state;
  AmbientState previous_state;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "AMBIENT_STATE_CHANGED";
  }
};

class AudioTriggerEvent : public Event {
public:
  AudioTriggerEvent(std::string sound_id,
                    float volume = 1.0F,
                    bool loop = false,
                    int priority = 0,
                    int owner_id = k_owner_everyone)
      : sound_id(std::move(sound_id))
      , volume(volume)
      , loop(loop)
      , priority(priority)
      , owner_id(owner_id) {}
  std::string sound_id;
  float volume;
  bool loop;
  int priority;

  int owner_id;
};

class AudioCueEvent : public Event {
public:
  explicit AudioCueEvent(
      std::string cue_id,
      float volume_scale = 1.0F,
      int owner_id = k_owner_everyone,
      const std::source_location& location = std::source_location::current())
      : cue_id(std::move(cue_id))
      , volume_scale(volume_scale)
      , owner_id(owner_id)
      , source_file(location.file_name())
      , source_line(location.line()) {}

  static auto for_owner(int owner_id,
                        std::string cue_id,
                        float volume_scale = 1.0F,
                        const std::source_location& location =
                            std::source_location::current()) -> AudioCueEvent {
    return AudioCueEvent(std::move(cue_id), volume_scale, owner_id, location);
  }

  void at(float world_x, float world_y, float world_z) {
    x = world_x;
    y = world_y;
    z = world_z;
    positioned = true;
  }

  std::string cue_id;
  float volume_scale;

  int owner_id;
  const char* source_file;
  unsigned source_line;
  float x{0.0F};
  float y{0.0F};
  float z{0.0F};
  bool positioned{false};
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "AUDIO_CUE";
  }
};

class MissionAnnouncementEvent : public Event {
public:
  explicit MissionAnnouncementEvent(QString text, int owner_id = k_owner_everyone)
      : text(std::move(text))
      , owner_id(owner_id) {}

  static auto for_owner(int owner_id, QString text) -> MissionAnnouncementEvent {
    return MissionAnnouncementEvent(std::move(text), owner_id);
  }

  QString text;

  int owner_id;
  int personal_owner_id = k_owner_everyone;
  QString personal_text;
  // News that must not wait behind the announcements already queued.
  bool headline = false;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "MISSION_ANNOUNCEMENT";
  }
};

class MusicTriggerEvent : public Event {
public:
  MusicTriggerEvent(std::string music_id,
                    float volume = 1.0F,
                    bool crossfade = true,
                    int owner_id = k_owner_everyone)
      : music_id(std::move(music_id))
      , volume(volume)
      , crossfade(crossfade)
      , owner_id(owner_id) {}
  std::string music_id;
  float volume;
  bool crossfade;
  int owner_id;
};

class MusicStopEvent : public Event {
public:
  explicit MusicStopEvent(int owner_id = k_owner_everyone)
      : owner_id(owner_id) {}

  int owner_id;
};

// How the defender's unit layout changed the damage of this particular hit.
enum class LayoutImpact : std::uint8_t {
  Neutral,
  Shielded,
  Exposed
};

class CombatHitEvent : public Event {
public:
  CombatHitEvent(EntityID attacker_id,
                 EntityID target_id,
                 int damage,
                 Game::Units::SpawnType attacker_type,
                 bool is_killing_blow,
                 int attacker_owner_id = 0,
                 int target_owner_id = 0,
                 bool target_is_structure = false,
                 int men_felled = 0,
                 bool on_shield = false,
                 std::optional<QVector3D> contact_point = std::nullopt,
                 LayoutImpact layout_impact = LayoutImpact::Neutral,
                 bool over_time = false,
                 bool trampled = false)
      : attacker_id(attacker_id)
      , target_id(target_id)
      , damage(damage)
      , attacker_type(attacker_type)
      , is_killing_blow(is_killing_blow)
      , attacker_owner_id(attacker_owner_id)
      , target_owner_id(target_owner_id)
      , target_is_structure(target_is_structure)
      , men_felled(men_felled)
      , on_shield(on_shield)
      , contact_point(contact_point)
      , layout_impact(layout_impact)
      , over_time(over_time)
      , trampled(trampled) {}
  EntityID attacker_id;
  EntityID target_id;
  int damage;
  Game::Units::SpawnType attacker_type;
  bool is_killing_blow;
  int attacker_owner_id;
  int target_owner_id;
  bool target_is_structure;
  // Men of a squad this blow struck down (0 for a structure).
  int men_felled;
  // A shield took the blow and only part of it got through.
  bool on_shield;
  // Where the weapon met the body, when the blow was traced to one.
  std::optional<QVector3D> contact_point;
  LayoutImpact layout_impact;
  // Health lost to a burn: nothing struck, so nothing rings.
  bool over_time;
  // He went under the animal the attacker rides.
  bool trampled;
  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "COMBAT_HIT";
  }
};

enum class WorldFeedbackKind : std::uint8_t {
  Resource = 0,
  Reserve,
  Heal,
};

class WorldFeedbackEvent : public Event {
public:
  static auto make_resource(int owner_id,
                            EntityID anchor_id,
                            Game::Systems::ResourceType type,
                            int amount) -> WorldFeedbackEvent {
    WorldFeedbackEvent event;
    event.owner_id = owner_id;
    event.anchor_id = anchor_id;
    event.kind = WorldFeedbackKind::Resource;
    event.resource = static_cast<int>(Game::Systems::resource_type_index(type));
    event.amount = amount;
    return event;
  }

  static auto make_trade(int owner_id,
                         EntityID anchor_id,
                         Game::Systems::ResourceType spent_type,
                         int spent_amount,
                         Game::Systems::ResourceType gained_type,
                         int gained_amount) -> WorldFeedbackEvent {
    WorldFeedbackEvent event =
        make_resource(owner_id, anchor_id, spent_type, -std::abs(spent_amount));
    event.paired_resource =
        static_cast<int>(Game::Systems::resource_type_index(gained_type));
    event.paired_amount = std::abs(gained_amount);
    return event;
  }

  static auto
  make_reserve(int owner_id, EntityID anchor_id, int amount) -> WorldFeedbackEvent {
    WorldFeedbackEvent event;
    event.owner_id = owner_id;
    event.anchor_id = anchor_id;
    event.kind = WorldFeedbackKind::Reserve;
    event.amount = amount;
    return event;
  }

  static auto make_heal(int owner_id,
                        EntityID anchor_id,
                        int amount,
                        float severity) -> WorldFeedbackEvent {
    WorldFeedbackEvent event;
    event.owner_id = owner_id;
    event.anchor_id = anchor_id;
    event.kind = WorldFeedbackKind::Heal;
    event.amount = std::abs(amount);
    event.severity = severity;
    return event;
  }

  auto at(float world_x, float world_y, float world_z) -> WorldFeedbackEvent& {
    x = world_x;
    y = world_y;
    z = world_z;
    has_position = true;
    return *this;
  }

  int owner_id = 0;
  EntityID anchor_id = 0;
  WorldFeedbackKind kind = WorldFeedbackKind::Resource;
  int resource = -1;
  int amount = 0;
  int paired_resource = -1;
  int paired_amount = 0;
  float severity = 0.0F;
  float x = 0.0F;
  float y = 0.0F;
  float z = 0.0F;
  bool has_position = false;

  [[nodiscard]] auto get_type_name() const -> const char* override {
    return "WORLD_FEEDBACK";
  }
};

} // namespace Engine::Core
