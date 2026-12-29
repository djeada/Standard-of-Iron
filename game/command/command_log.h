#pragma once

#include <QByteArray>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <variant>
#include <vector>

#include "../session/world_digest.h"
#include "command.h"
#include "commander_input.h"

namespace Game::Command {

struct ClockChange {
  std::optional<bool> paused;
  std::optional<double> speed;
  // Ending preparation changes the mission clock. An omitted value leaves
  // preparation alone, false starts a standard assault and true an endless one.
  std::optional<bool> start_assault_endless;
};

struct Checkpoint {
  QByteArray snapshot;
};

struct TickComplete {};
struct MatchEnd {};

using LogPayload = std::variant<Payload,
                                CommanderInputFrame,
                                CommanderActionRecord,
                                ClockChange,
                                Game::Session::SubsystemDigests,
                                Checkpoint,
                                TickComplete,
                                MatchEnd>;

struct LogEntry {
  std::uint64_t tick;
  std::uint64_t seq;
  int owner;
  Source source;
  LogPayload payload;
};

class CommandLog {
public:
  using Entries = std::vector<std::shared_ptr<const LogEntry>>;
  using Writer = std::function<void(const LogEntry&)>;
  using Flusher = std::function<void()>;
  using Forwarder = std::function<void(int owner, const Payload& order)>;

  auto submit(Source source, int owner, LogPayload payload) -> bool;
  void append(std::uint64_t tick, Source source, int owner, LogPayload payload);
  auto append_replicated(const LogEntry& entry) -> bool;

  [[nodiscard]] auto entries_at(std::uint64_t tick) const -> Entries;
  auto seal_inputs(std::uint64_t tick) -> Entries;

  auto take_unsealed_inputs() -> Entries;
  void complete_tick(std::uint64_t tick);
  void finish_match();

  void set_input_delay(std::uint32_t ticks);
  void set_follower(bool follower);
  [[nodiscard]] auto follower() const -> bool;
  [[nodiscard]] auto available_tick() const -> std::uint64_t;
  [[nodiscard]] auto pending_commands() const -> std::size_t;
  [[nodiscard]] auto dropped_inputs() const -> std::uint64_t;
  void reset(std::uint64_t completed_tick = 0);

  void attach_writer(Writer write, Flusher flush);
  void detach_writer();
  void flush();

  // Mirrors every record from now on, after handing over the records already
  // queued for ticks beyond `after_tick`. A sink runs under the log's lock: it
  // may queue the record, never call back into the log.
  auto add_sink(std::uint64_t after_tick, Writer sink) -> int;
  void remove_sink(int id);
  void clear_sinks();
  // True while a recorder or a peer holds records that must not be withdrawn.
  [[nodiscard]] auto mirrored() const -> bool;

  // A follower with a forwarder is playing live: the local player's orders go to
  // the authority and come back as replicated records.
  void set_forwarder(Forwarder forward);
  [[nodiscard]] auto forwarding() const -> bool;

private:
  void append_locked(LogEntry entry);
  void flush_locked();
  [[nodiscard]] auto records_after_locked(std::uint64_t tick) const -> Entries;

  mutable std::mutex m_mutex;
  std::map<std::uint64_t, Entries> m_ticks;
  std::uint64_t m_next_input_tick = 1;
  std::uint64_t m_next_seq = 1;
  std::uint64_t m_completed_tick = 0;
  std::uint64_t m_replicated_through = 0;
  std::uint64_t m_dropped_inputs = 0;
  std::uint32_t m_input_delay = 0;
  bool m_follower = false;
  bool m_ended = false;
  Writer m_write;
  Flusher m_flush;
  std::map<int, Writer> m_sinks;
  int m_next_sink = 1;
  Forwarder m_forward;
};

} // namespace Game::Command
