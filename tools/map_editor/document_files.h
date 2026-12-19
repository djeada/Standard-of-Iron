#pragma once

#include <QString>

#include <optional>

namespace MapEditor::EditorFiles {

enum class DocumentKind {
  Battlefield,
  Mission
};

// Source assets shipped beside the editor and validated exports open as
// templates. An ordinary Save must never change either in place.
[[nodiscard]] auto protected_target(const QString& path) -> bool;
[[nodiscard]] auto draft_directory() -> QString;

// Inspect the envelope before choosing which model will attempt to open it.
[[nodiscard]] auto document_kind(const QString& path,
                                 QString& error) -> std::optional<DocumentKind>;

// Resolve a mission link exactly as the editor opens, validates and launches it.
[[nodiscard]] auto resolve_authored_path(const QString& authored_path,
                                         const QString& root,
                                         const QString& mission_path) -> QString;

} // namespace MapEditor::EditorFiles
