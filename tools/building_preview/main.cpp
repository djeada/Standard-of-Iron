

#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPainter>
#include <QString>
#include <QSurfaceFormat>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "game/core/component_economy.h"
#include "game/core/entity.h"
#include "game/session/session_context.h"
#include "game/systems/nation_id.h"
#include "game/units/building_spawn_setup.h"
#include "game/visuals/town_layout.h"
#include "render/backend/backend.h"
#include "render/cache/static_building_batch.h"
#include "render/cache/static_mesh_pack.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_geometry_audit.h"
#include "render/entity/building_state.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/home_yard.h"
#include "render/entity/market_lot.h"
#include "render/entity/registry.h"
#include "render/entity/tenement_layout.h"
#include "render/frame/draw_queue.h"
#include "render/frame/draw_resources.h"
#include "render/frame/material_classification.h"
#include "render/frame/render_archetype.h"
#include "render/frame/submitter.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"
#include "render/gl/resources.h"
#include "render/software/software_rasterizer.h"
#include "scene/camera.h"
#include "scene/environment_lighting.h"

namespace {

using Render::GL::DrawContext;
using Render::GL::EntityRendererRegistry;
using Render::GL::ISubmitter;
using Render::GL::Mesh;
using Render::Software::ColoredTriangle;
using Render::Software::RasterSettings;
using Render::Software::SoftwareRasterizer;

struct Capture {
  Mesh* mesh{nullptr};
  QMatrix4x4 model;
  QVector3D color{1.0F, 1.0F, 1.0F};
  float alpha{1.0F};
};

class CapturingSubmitter : public ISubmitter {
public:
  std::vector<Capture> captures;

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Render::GL::Texture* = nullptr,
            float alpha = 1.0F,
            int = 0) override {
    if (mesh != nullptr) {
      captures.push_back(Capture{mesh, model, color, alpha});
    }
  }

  void cylinder(const QVector3D& start,
                const QVector3D& end,
                float radius,
                const QVector3D& color,
                float alpha = 1.0F) override {
    Mesh* cyl = Render::GL::get_unit_cylinder();
    if (cyl != nullptr) {
      captures.push_back(Capture{
          cyl, Render::GL::cylinder_local_model(start, end, radius), color, alpha});
    }
  }

  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

struct Bounds {
  QVector3D min{1e9F, 1e9F, 1e9F};
  QVector3D max{-1e9F, -1e9F, -1e9F};
  void include(const QVector3D& p) {
    min.setX(std::min(min.x(), p.x()));
    min.setY(std::min(min.y(), p.y()));
    min.setZ(std::min(min.z(), p.z()));
    max.setX(std::max(max.x(), p.x()));
    max.setY(std::max(max.y(), p.y()));
    max.setZ(std::max(max.z(), p.z()));
  }
  [[nodiscard]] auto center() const -> QVector3D { return (min + max) * 0.5F; }
  [[nodiscard]] auto span() const -> QVector3D { return max - min; }
  [[nodiscard]] auto valid() const -> bool { return max.x() >= min.x(); }
};

auto replay_to_triangles(const std::vector<Capture>& captures,
                         Bounds& bounds) -> std::vector<ColoredTriangle> {
  std::vector<ColoredTriangle> tris;
  for (const auto& cap : captures) {
    const auto& verts = cap.mesh->get_vertices();
    const auto& idx = cap.mesh->get_indices();
    for (std::size_t i = 0; i + 2 < idx.size(); i += 3) {
      const auto& va = verts[idx[i]].position;
      const auto& vb = verts[idx[i + 1]].position;
      const auto& vc = verts[idx[i + 2]].position;
      QVector3D const p0 = cap.model.map(QVector3D(va[0], va[1], va[2]));
      QVector3D const p1 = cap.model.map(QVector3D(vb[0], vb[1], vb[2]));
      QVector3D const p2 = cap.model.map(QVector3D(vc[0], vc[1], vc[2]));
      bounds.include(p0);
      bounds.include(p1);
      bounds.include(p2);
      tris.push_back(ColoredTriangle{p0, p1, p2, cap.color, cap.alpha});
    }
  }
  return tris;
}

float g_zoom = 1.0F;
QVector3D g_focus{0.0F, 0.0F, 0.0F};
bool g_has_focus = false;
int g_parts = 0;

auto make_view_projection(const Bounds& bounds,
                          const std::vector<ColoredTriangle>& tris,
                          const QVector3D& eye_dir,
                          int width,
                          int height,
                          Render::GL::Camera* camera) -> QMatrix4x4 {
  QVector3D const center = bounds.center();
  QVector3D const span = bounds.span();
  float const radius = std::max({span.x(), span.y(), span.z(), 1.0F});
  QVector3D const dir = eye_dir.normalized();

  QMatrix4x4 view_mat;
  view_mat.lookAt(center + dir * (radius * 5.0F), center, QVector3D(0, 1, 0));

  Bounds cam;
  for (const auto& t : tris) {
    cam.include((view_mat * QVector4D(t.v0, 1.0F)).toVector3D());
    cam.include((view_mat * QVector4D(t.v1, 1.0F)).toVector3D());
    cam.include((view_mat * QVector4D(t.v2, 1.0F)).toVector3D());
  }
  float const x_pad = std::max(cam.span().x() * 0.10F, 0.1F);
  float const y_pad = std::max(cam.span().y() * 0.10F, 0.1F);
  float const depth_pad = std::max(cam.span().z() * 0.10F, 1.0F);
  float const view_w = cam.span().x() + x_pad * 2.0F;
  float const view_h = cam.span().y() + y_pad * 2.0F;
  float const aspect =
      height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0F;
  float ortho_h = std::max(view_h, view_w / std::max(aspect, 1e-6F));
  float ortho_w = ortho_h * aspect;
  if (ortho_w < view_w) {
    ortho_w = view_w;
    ortho_h = ortho_w / std::max(aspect, 1e-6F);
  }
  QVector3D cc = cam.center();
  if (g_has_focus) {
    cc = (view_mat * QVector4D(g_focus, 1.0F)).toVector3D();
  }
  ortho_w /= g_zoom;
  ortho_h /= g_zoom;
  QMatrix4x4 proj;
  float const near_plane = std::max(0.1F, -cam.max.z() - depth_pad);
  float const far_plane = std::max(near_plane + 1.0F, -cam.min.z() + depth_pad);
  float const left = cc.x() - ortho_w * 0.5F;
  float const right = cc.x() + ortho_w * 0.5F;
  float const bottom = cc.y() - ortho_h * 0.5F;
  float const top = cc.y() + ortho_h * 0.5F;
  proj.ortho(left, right, bottom, top, near_plane, far_plane);
  if (camera != nullptr) {
    camera->place(center + dir * (radius * 5.0F), center);
    camera->set_orthographic(left, right, bottom, top, near_plane, far_plane);
  }
  return proj * view_mat;
}

float g_farm_growth = 1.0F;
float g_at_x = 0.0F;
float g_at_z = 0.0F;
float g_animation_time = 0.0F;
float g_gate_open = 0.0F;
int g_tenement_variant = -1;
int g_tile = 460;

// Keep the packed per-part materials, palette and damage tier on the game's
// static path. The regular queue handles moving parts, banners and lights.
class PreviewSubmitter final : public Render::GL::QueueSubmitter {
public:
  PreviewSubmitter(Render::GL::DrawQueue& queue, Render::GL::StaticBuildingBatch& batch)
      : QueueSubmitter(&queue)
      , m_batch(batch) {}

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D& color,
            Render::GL::Texture* texture,
            float alpha,
            int material_id) override {
    int const resolved = Render::resolve_material_id(material_id, color);
    QueueSubmitter::mesh(mesh, model, color, texture, alpha, resolved);
  }

  void render_instance(const Render::GL::RenderInstance& instance) override {
    if (!m_batch.place(instance)) {
      ISubmitter::render_instance(instance);
    }
  }

private:
  Render::GL::StaticBuildingBatch& m_batch;
};

auto shaded_tile(Render::GL::Backend& backend,
                 const Render::GL::RenderFunc& draw,
                 DrawContext& ctx,
                 const Render::GL::Camera& camera,
                 const QVector3D& light_dir,
                 int width,
                 int height) -> QImage {
  QOpenGLFramebufferObject target(width, height, QOpenGLFramebufferObject::Depth);
  if (!target.isValid() || !target.bind()) {
    std::cerr << "Cannot bind the preview framebuffer\n";
    return {};
  }

  Render::EnvironmentLightingState sun;
  sun.primary_direction = -light_dir;
  sun.cloud_time = g_animation_time;
  backend.set_environment_lighting(sun);
  backend.set_animation_time(g_animation_time);
  backend.set_clear_color(0.145F, 0.162F, 0.169F, 1.0F);
  backend.set_viewport(width, height);
  backend.reset_local_lights();
  backend.begin_frame();

  Render::GL::DrawQueue queue;
  Render::GL::StaticBuildingBatch buildings;
  buildings.begin_frame();
  PreviewSubmitter submitter(queue, buildings);
  ctx.resources = backend.draw_resources();
  ctx.camera = &camera;
  ctx.environment_lighting = backend.lighting_state();
  draw(ctx, submitter);
  buildings.finish_frame();
  queue.set_static_batch(&buildings);
  queue.sort_for_batching();
  backend.execute(queue, camera);
  if (!buildings.draws().empty() &&
      backend.last_playback_stats().static_batch_draws == 0) {
    std::cerr << "No static building draws reached the shader\n";
    return {};
  }
  return target.toImage();
}

auto render_building(EntityRendererRegistry& registry,
                     const Render::GL::DrawResources* resources,
                     const std::string& nation,
                     const std::string& type,
                     const std::string& key_suffix,
                     int preview_owner_id,
                     const QVector3D& eye_dir,
                     const QVector3D& light_dir,
                     float health_ratio,
                     int width,
                     int height,
                     Render::GL::Backend* backend,
                     Bounds* out_bounds = nullptr) -> QImage {
  g_parts = 0;
  const bool masonry = type.starts_with("masonry_");
  Render::GL::RenderFunc const func =
      registry.get("troops/" + nation + (masonry ? "_masonry/" : "/") + key_suffix);
  QImage img(width, height, QImage::Format_ARGB32);
  img.fill(QColor(60, 70, 50));
  if (!func) {
    return img;
  }

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  entity.add_component<Engine::Core::RenderableComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position.x = g_at_x;
  transform->position.z = g_at_z;
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();

  unit->owner_id = preview_owner_id;
  unit->health = static_cast<int>(static_cast<float>(unit->max_health) * health_ratio);
  unit->nation_id = (nation == "carthage") ? Game::Systems::NationID::Carthage
                                           : Game::Systems::NationID::RomanRepublic;
  if (type == "barracks") {
    auto* stockpile = entity.add_component<Engine::Core::StockpileComponent>();
    stockpile->wood_fill = 0.75F;
    stockpile->stone_fill = 0.6F;
    stockpile->iron_fill = 0.85F;
    stockpile->food_fill = 0.5F;
  }
  if (type == "farm") {
    auto* farm = entity.add_component<Engine::Core::FarmComponent>();
    farm->growth = g_farm_growth;
  }

  if (type == "gate" || type == "masonry_gate") {
    entity.registry()
        ->emplace<Engine::Core::GateComponent>(entity.get_id())
        ->open_amount = g_gate_open;
  }

  DrawContext ctx;
  ctx.animation_time = g_animation_time;
  ctx.entity = &entity;
  ctx.resources = resources;
  ctx.model = QMatrix4x4{};
  if (type == "tenement" || type == "portico" || type == "basilica" || type == "dock" ||
      type == "stalls" || type == "fountain" || type == "stable") {

    const bool home = type == "tenement";
    const auto variant_at = [&](float x, float z) {
      if (home) {
        return Render::GL::tenement_visual_variant(x, z);
      }
      if (type == "stalls") {
        return Game::Visuals::Town::StallsLot::visual_variant(x, z);
      }
      return type == "portico" ? Render::GL::portico_visual_variant(x, z)
                               : Render::GL::dock_visual_variant(x, z);
    };
    QVector3D at(g_at_x, 0.0F, g_at_z);
    if (g_tenement_variant >= 0 && type != "basilica" && type != "fountain" &&
        type != "stable") {
      const float pitch = home ? 4.3F : 5.5F;
      for (int step = 0; step < 4000; ++step) {
        const float x = pitch * static_cast<float>(step % 64);
        const float z = pitch * static_cast<float>(step / 64);
        if (variant_at(x, z) == g_tenement_variant) {
          at = QVector3D(x, 0.0F, z);
          break;
        }
      }
    }
    ctx.model.translate(at);
    const float horizontal = home ? 1.8F : 1.95F;
    ctx.model.scale(horizontal, home ? 1.5F : 2.0F, horizontal);
  }
  if (out_bounds == nullptr) {
    // Pictures show a building as the game stretches it; bounds stay in the
    // units it is authored in.
    const bool gate = type == "gate" || type == "masonry_gate";
    const QVector3D scale =
        Game::Units::building_transform_scale(gate ? "wall_gate" : type);
    if (scale != QVector3D(1.0F, 1.0F, 1.0F)) {
      ctx.model.scale(scale);
    }
  }
  if (type == "home" && g_tenement_variant >= 0) {
    // Homes pick their variant from where they stand.
    for (int step = 0; step < 4000; ++step) {
      const float x = 5.0F * static_cast<float>(step % 64);
      const float z = 5.0F * static_cast<float>(step / 64);
      if (Render::GL::home_visual_variant(Render::GL::home_placement_seed(x, z, 1U)) ==
          g_tenement_variant) {
        ctx.model.translate(x, 0.0F, z);
        break;
      }
    }
  }
  ctx.distance_sq = 0.0F;

  CapturingSubmitter sub;
  func(ctx, sub);
  g_parts = static_cast<int>(sub.captures.size());

  Bounds bounds;
  std::vector<ColoredTriangle> const tris = replay_to_triangles(sub.captures, bounds);
  if (out_bounds != nullptr) {
    *out_bounds = bounds;
  }
  if (!bounds.valid() || tris.empty()) {
    g_parts = 0;
    return img;
  }

  Render::GL::Camera camera;
  auto const vp = make_view_projection(
      bounds, tris, eye_dir, width, height, backend != nullptr ? &camera : nullptr);
  if (backend != nullptr) {
    return shaded_tile(*backend, func, ctx, camera, light_dir, width, height);
  }
  RasterSettings settings;
  settings.width = width;
  settings.height = height;
  settings.clear_color = QColor(60, 70, 50);
  settings.light_dir = light_dir;
  SoftwareRasterizer raster(settings);
  raster.set_view_projection(vp);
  for (const auto& t : tris) {
    raster.submit(t);
  }
  return raster.render();
}

} // namespace

auto main(int argc, char** argv) -> int {
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
  }
  QSurfaceFormat format;
  format.setVersion(3, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  QSurfaceFormat::setDefaultFormat(format);
  QGuiApplication const app(argc, argv);

  Game::Session::SessionContext session;
  Game::Session::ScopedSession const active_session(session);

  QOpenGLContext gl;
  gl.setFormat(format);
  if (!gl.create()) {
    std::cerr << "Failed to create GL context\n";
    return 2;
  }
  QOffscreenSurface surface;
  surface.setFormat(gl.format());
  surface.create();
  if (!gl.makeCurrent(&surface)) {
    std::cerr << "Failed to make GL context current\n";
    return 3;
  }

  std::string out_dir = "build/building_preview";
  std::string filter;
  bool show_states = false;
  bool report_bounds = false;
  bool audit = false;
  bool unbaked = false;
  bool shaders = false;
  QVector3D eye;
  QVector3D sun;
  for (int i = 1; i < argc; ++i) {
    std::string const arg = argv[i];
    if (arg == "--only" && i + 1 < argc) {
      filter = argv[++i];
    } else if (arg == "--states") {
      show_states = true;
    } else if (arg == "--bounds") {
      report_bounds = true;
    } else if (arg == "--zoom" && i + 1 < argc) {
      g_zoom = QString::fromLatin1(argv[++i]).toFloat();
      if (!std::isfinite(g_zoom) || g_zoom <= 0.0F) {
        std::cerr << "Zoom must be positive\n";
        return 1;
      }
    } else if ((arg == "--eye" || arg == "--sun") && i + 3 < argc) {
      float const x = QString::fromLatin1(argv[++i]).toFloat();
      float const y = QString::fromLatin1(argv[++i]).toFloat();
      float const z = QString::fromLatin1(argv[++i]).toFloat();
      QVector3D const direction(x, y, z);
      if (!std::isfinite(direction.lengthSquared()) || direction.isNull() ||
          (arg == "--eye" && x == 0.F && z == 0.F)) {
        std::cerr << "Invalid direction for " << arg << "\n";
        return 1;
      }
      (arg == "--eye" ? eye : sun) = direction.normalized();
    } else if (arg == "--focus" && i + 3 < argc) {
      float const fx = QString::fromLatin1(argv[++i]).toFloat();
      float const fy = QString::fromLatin1(argv[++i]).toFloat();
      float const fz = QString::fromLatin1(argv[++i]).toFloat();
      g_focus = QVector3D(fx, fy, fz);
      g_has_focus = true;
    } else if (arg == "--time" && i + 1 < argc) {
      g_animation_time = QString::fromLatin1(argv[++i]).toFloat();
    } else if (arg == "--gate-open" && i + 1 < argc) {
      g_gate_open = std::clamp(QString::fromLatin1(argv[++i]).toFloat(), 0.0F, 1.0F);
    } else if (arg == "--at" && i + 2 < argc) {
      g_at_x = QString::fromLatin1(argv[++i]).toFloat();
      g_at_z = QString::fromLatin1(argv[++i]).toFloat();
    } else if (arg == "--audit") {
      audit = true;
    } else if (arg == "--shaders") {
      shaders = true;
    } else if (arg == "--unbaked") {
      unbaked = true;
    } else if (arg == "--variant" && i + 1 < argc) {
      g_tenement_variant = QString::fromLatin1(argv[++i]).toInt();
    } else if (arg == "--tile" && i + 1 < argc) {
      g_tile = std::clamp(QString::fromLatin1(argv[++i]).toInt(), 64, 2048);
    } else if (arg == "--growth" && i + 1 < argc) {
      g_farm_growth = QString::fromLatin1(argv[++i]).toFloat();
    } else if (arg.starts_with("--")) {
      std::cerr << "Unknown option " << arg << "\n";
      return 1;
    } else {
      out_dir = arg;
    }
  }
  if (audit) {

    std::size_t ties = 0;
    for (const auto& entry : Render::GL::building_archetype_catalog()) {
      if (!filter.empty() && entry.name.find(filter) == std::string::npos) {
        continue;
      }
      for (const auto state : {Render::GL::BuildingState::Normal,
                               Render::GL::BuildingState::Damaged,
                               Render::GL::BuildingState::Destroyed}) {
        const auto result = Render::GL::audit_building_desc(entry.build(state), state);
        for (const auto& conflict : result.conflicts) {
          std::cout << "TIE " << Render::GL::describe_facade_conflict(conflict) << "\n";
        }
        ties += result.conflicts.size();
        std::cout << entry.name << " state=" << static_cast<int>(state)
                  << " parts=" << result.analyzed_parts
                  << " skipped=" << result.skipped_parts
                  << " ties=" << result.conflicts.size()
                  << " same_colour=" << result.benign.size()
                  << " buried=" << result.buried.size() << "\n";
      }
    }
    return ties == 0 ? 0 : 5;
  }

  std::filesystem::create_directories(out_dir);

  // Shader review is always of the current sources, even with an older pack
  // next to the executable. Bounds and audit modes need no GL backend.
  std::unique_ptr<Render::GL::Backend> backend;
  if (shaders && !report_bounds) {
    backend = std::make_unique<Render::GL::Backend>();
    if (!backend->initialize() || !backend->supports_static_batch()) {
      std::cerr << "Cannot initialize the game's building shaders\n";
      return 4;
    }
  }
  if (unbaked || shaders) {
    // As its parts are written now, before the asset baker has seen them.
    for (auto& mesh : Render::GL::bake_building_meshes()) {
      auto name = mesh.name;
      Render::GL::StaticMeshLibrary::instance().add(std::move(name), std::move(mesh));
    }
  }

  EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  Render::GL::ResourceManager resources;
  if (!backend && !resources.initialize()) {
    std::cerr << "Failed to initialize building preview resources\n";
    return 4;
  }
  auto const* stock = backend ? backend->resources() : &resources;
  const Render::GL::DrawResources draw_resources(
      Render::GL::DrawResources::Parts{.quad = stock->quad(),
                                       .ground = stock->ground(),
                                       .unit = stock->unit(),
                                       .white = stock->white(),
                                       .wear_volume = stock->wear_volume()});

  std::vector<std::string> types = {
      "home",         "tenement",       "portico",
      "basilica",     "dock",           "stalls",
      "fountain",     "stable",         "farm",
      "barracks",     "defense_tower",  "marketplace",
      "temple",       "wall",           "gate",
      "masonry_wall", "masonry_gate",   "castra",
      "fabrica",      "mercenary_camp", "elephant_stables"};
  std::vector<std::string> keys = {"home",
                                   "home_tenement",
                                   "marketplace_portico",
                                   "marketplace_basilica",
                                   "marketplace_dock",
                                   "marketplace_stalls",
                                   "marketplace_fountain",
                                   "marketplace_stable",
                                   "farm",
                                   "barracks",
                                   "defense_tower",
                                   "marketplace",
                                   "temple",
                                   "wall_segment_straight",
                                   "wall_gate",
                                   "wall_segment_straight",
                                   "wall_gate",
                                   "castra",
                                   "fabrica",
                                   "mercenary_camp",
                                   "elephant_stables"};
  if (!filter.empty()) {
    std::vector<std::string> f_types;
    std::vector<std::string> f_keys;
    for (std::size_t i = 0; i < types.size(); ++i) {
      if (types[i].find(filter) != std::string::npos) {
        f_types.push_back(types[i]);
        f_keys.push_back(keys[i]);
      }
    }
    if (f_types.empty()) {
      std::cerr << "No buildings match " << filter << "\n";
      return 1;
    }
    types = f_types;
    keys = f_keys;
  }
  const std::vector<std::string> nations = {"roman", "carthage"};
  constexpr int k_preview_owner_id = 1;

  struct View {
    const char* name;
    QVector3D dir;
    QVector3D light;
    float health{1.0F};
  };

  const QVector3D game_sun(-0.35F, -0.85F, -0.42F);
  const QVector3D facade_sun(0.35F, -0.85F, -0.42F);

  constexpr float k_cam_elev = 0.7071F;
  constexpr float k_cam_horiz = 0.7071F;
  std::vector<View> views = {{"iso", QVector3D(0.82F, 0.62F, 0.78F), game_sun}};
  if (!filter.empty()) {
    views = {{"front", QVector3D(-k_cam_horiz, k_cam_elev, 0.0F), facade_sun},
             {"front3q",
              QVector3D(-k_cam_horiz * 0.707F, k_cam_elev, k_cam_horiz * 0.707F),
              facade_sun},
             {"side", QVector3D(0.0F, k_cam_elev, k_cam_horiz), game_sun},
             {"rear3q",
              QVector3D(k_cam_horiz * 0.707F, k_cam_elev, k_cam_horiz * 0.707F),
              game_sun}};
  }
  if (show_states) {
    const QVector3D three_quarter(
        -k_cam_horiz * 0.707F, k_cam_elev, k_cam_horiz * 0.707F);
    views = {{"intact", three_quarter, facade_sun, 1.0F},
             {"damaged", three_quarter, facade_sun, 0.45F},
             {"destroyed", three_quarter, facade_sun, 0.10F}};
  }

  if (!eye.isNull() && !show_states) {
    views = {{"custom", eye, game_sun}};
  }
  for (auto& view : views) {
    if (!eye.isNull()) {
      view.dir = eye;
    }
    if (!sun.isNull()) {
      // The software rasterizer takes the direction the light travels in.
      view.light = -sun;
    }
  }

  if (report_bounds) {
    std::cout
        << "nation,type,min_x,max_x,min_y,max_y,min_z,max_z,span_x,span_z,parts\n";
    for (const auto& nation : nations) {
      for (std::size_t i = 0; i < types.size(); ++i) {
        Bounds bounds;
        (void)render_building(registry,
                              &draw_resources,
                              nation,
                              types[i],
                              keys[i],
                              k_preview_owner_id,
                              QVector3D(0.0F, 1.0F, 0.0F),
                              game_sun,
                              1.0F,
                              8,
                              8,
                              nullptr,
                              &bounds);
        if (!bounds.valid()) {
          continue;
        }
        std::cout << nation << "," << types[i] << "," << bounds.min.x() << ","
                  << bounds.max.x() << "," << bounds.min.y() << "," << bounds.max.y()
                  << "," << bounds.min.z() << "," << bounds.max.z() << ","
                  << bounds.span().x() << "," << bounds.span().z() << "," << g_parts
                  << "\n";
      }
    }
    return 0;
  }

  const int tile_w = g_tile;
  const int tile_h = g_tile;
  const int label_h = 26;
  const int cols = static_cast<int>(nations.size() * views.size());
  const int rows = static_cast<int>(types.size());

  int saved = 0;
  QImage sheet(tile_w * cols, (tile_h + label_h) * rows, QImage::Format_ARGB32);
  if (sheet.isNull()) {
    std::cerr << "Contact sheet too large. Reduce --tile or filter with --only.\n";
    return 4;
  }
  sheet.fill(QColor(232, 228, 218));
  QPainter painter(&sheet);
  painter.setPen(QColor(20, 16, 12));
  painter.setFont(QFont("Sans", 12));

  for (int r = 0; r < rows; ++r) {
    for (int c = 0; c < cols; ++c) {
      const std::string& nation = nations[c / static_cast<int>(views.size())];
      const View& view = views[c % static_cast<int>(views.size())];
      QImage const tile = render_building(registry,
                                          &draw_resources,
                                          nation,
                                          types[r],
                                          keys[r],
                                          k_preview_owner_id,
                                          view.dir,
                                          view.light,
                                          view.health,
                                          tile_w,
                                          tile_h,
                                          backend.get());
      if (tile.isNull()) {
        std::cerr << "Failed to render " << nation << "/" << types[r] << "\n";
        return 4;
      }
      int const x = c * tile_w;
      int const y = r * (tile_h + label_h);
      painter.drawText(
          x + 8,
          y + 18,
          QString::fromStdString(nation + " / " + types[r] + " / " + view.name));
      if (shaders && g_parts == 0) {
        painter.drawText(x + 8, y + label_h + 18, QStringLiteral("Unavailable"));
        continue;
      }
      painter.drawImage(x, y + label_h, tile);

      std::string const stem = nation + "_" + types[r] +
                               (views.size() > 1 ? std::string("_") + view.name : "");
      if (!tile.save(QString::fromStdString(out_dir + "/" + stem + ".png"))) {
        std::cerr << "Failed to save " << stem << "\n";
        return 4;
      }
      ++saved;
    }
  }
  painter.end();
  if (saved == 0) {
    std::cerr << "No building geometry was captured\n";
    return 4;
  }

  std::string const sheet_path = out_dir + "/contact_sheet.png";
  if (!sheet.save(QString::fromStdString(sheet_path))) {
    std::cerr << "Failed to save " << sheet_path << "\n";
    return 4;
  }
  std::cout << "Wrote " << sheet_path << "\n";
  return 0;
}
