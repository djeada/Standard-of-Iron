#include <QFile>

#include <algorithm>
#include <ranges>
#include <utility>

#include "command_queue.h"
#include "replay.h"

namespace Game::Command {

namespace {

auto digest_at(const ReplayFile& file,
               std::uint64_t tick) -> const Game::Session::SubsystemDigests* {
  for (const auto& entry : file.entries_at(tick)) {
    if (const auto* digest =
            std::get_if<Game::Session::SubsystemDigests>(&entry->payload)) {
      return digest;
    }
  }
  return nullptr;
}

} // namespace

ReplayRecorder::ReplayRecorder() = default;

ReplayRecorder::~ReplayRecorder() {
  finish();
}

void ReplayRecorder::finish() {
  if (m_log != nullptr) {
    m_log->finish_match();
    m_log->detach_writer();
    m_log = nullptr;
  }
  m_file.reset();
  m_capture_checkpoint = {};
}

auto ReplayRecorder::recording() const -> bool {
  return m_file != nullptr && !m_failed;
}

auto ReplayRecorder::digest_due(std::uint64_t tick) const -> bool {
  return recording() && m_digest_interval != 0 && tick % m_digest_interval == 0;
}

auto ReplayRecorder::checkpoint_at(std::uint64_t tick) const
    -> std::optional<Checkpoint> {
  if (!recording() || m_checkpoint_interval == 0 || tick % m_checkpoint_interval != 0) {
    return std::nullopt;
  }
  auto snapshot = m_capture_checkpoint();
  if (snapshot.isEmpty()) {
    return std::nullopt;
  }
  return Checkpoint{std::move(snapshot)};
}

auto ReplayFile::entries_at(std::uint64_t tick) const
    -> std::span<const CommandLog::Entries::value_type> {
  const auto entries = std::ranges::equal_range(
      records, tick, {}, [](const auto& entry) { return entry->tick; });
  return {entries.begin(), entries.end()};
}

ReplayPlayer::ReplayPlayer(ReplayFile file)
    : m_file(std::move(file)) {
}

auto ReplayPlayer::digest_due(std::uint64_t tick) const -> bool {
  return digest_at(m_file, tick) != nullptr;
}

auto ReplayPlayer::check(std::uint64_t tick,
                         const Game::Session::SubsystemDigests& digests) -> bool {
  const auto* recorded = digest_at(m_file, tick);
  if (recorded == nullptr) {
    return true;
  }
  ++m_checked;
  const char* subsystem = Game::Session::name_of_first_difference(*recorded, digests);
  if (subsystem == nullptr) {
    return true;
  }
  if (!m_divergence) {
    m_divergence = ReplayDivergence{.tick = tick,
                                    .recorded = recorded->root,
                                    .observed = digests.root,
                                    .subsystem = subsystem};
  }
  return false;
}

void ReplayPlayer::feed(std::uint64_t tick, CommandQueue& queue) {
  while (m_next < m_file.records.size() && m_file.records[m_next]->tick <= tick) {
    const auto& entry = *m_file.records[m_next++];
    if (entry.tick == tick && queue.log().append_replicated(entry) &&
        std::holds_alternative<Payload>(entry.payload)) {
      ++m_fed;
    }
  }
}

void ReplayPlayer::resume_after(std::uint64_t tick) {
  const auto next = std::ranges::upper_bound(
      m_file.records, tick, {}, [](const auto& entry) { return entry->tick; });
  m_next = static_cast<std::size_t>(next - m_file.records.begin());
  m_fed = 0;
  m_checked = 0;
  m_divergence.reset();
}

} // namespace Game::Command
