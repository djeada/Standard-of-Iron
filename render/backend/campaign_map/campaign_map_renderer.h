#pragma once

#include <QHash>
#include <QImage>
#include <QMatrix4x4>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtGlobal>

#include <array>
#include <cstddef>
#include <future>
#include <memory>
#include <vector>

#include "render/geom/campaign_map/campaign_map_film.h"
#include "render/geom/campaign_map/campaign_map_view_state.h"
#include "render/geom/campaign_map/campaign_route_path.h"
#include "render/gl/gl_handle.h"

// The campaign map: a textured, height-draped map of the Mediterranean with
// province fills, borders, coasts, rivers, Hannibal's route, symbols, labels and
// a mission badge, plus the film mode the campaign trailer tool drives. It owns
// every GL object it draws with through self-freeing handles; the Qt Quick item
// that shows it (ui/campaign_map_view) only hands it a CampaignMapViewState and
// a framebuffer to draw into.
namespace Render::GL::CampaignMap {

struct LineSpan {
  int start = 0;
  int count = 0;
};

struct LineLayer {
  VertexArrayHandle vao;
  BufferHandle vbo;
  std::vector<LineSpan> spans;
  QVector4D color = QVector4D(1.0F, 1.0F, 1.0F, 1.0F);
  float width = 1.0F;
  bool ready = false;

  bool double_stroke = false;
  QVector4D outer_color = QVector4D(0.12F, 0.10F, 0.08F, 0.95F);
  QVector4D inner_color = QVector4D(0.55F, 0.50F, 0.42F, 0.75F);
  float outer_width_ratio = 1.8F;
  float inner_width_ratio = 1.0F;

  bool clip_to_land = false;
};

struct StrokeMesh {
  VertexArrayHandle vao;
  BufferHandle vbo;
  int vertex_count = 0;
  float width = 0.0F;
  bool ready = false;
};

struct PathLine {
  std::vector<QVector2D> points;
  StrokeMesh border;
  StrokeMesh highlight;
  StrokeMesh core;
};

struct PathLayer {
  std::vector<PathLine> lines;
  bool ready = false;
};

struct ProvinceSpan {
  int start = 0;
  int count = 0;
  QVector4D color = QVector4D(0.0F, 0.0F, 0.0F, 0.0F);
  QVector4D base_color = QVector4D(0.0F, 0.0F, 0.0F, 0.0F);
  QString id;
};

struct ProvinceLayer {
  VertexArrayHandle vao;
  BufferHandle vbo;
  std::vector<ProvinceSpan> spans;
  bool ready = false;
};

struct MissionBadge {
  VertexArrayHandle vao;
  BufferHandle vbo;
  int vertex_count = 0;
  QVector2D position;
  bool ready = false;

  int style = 3;
  QVector4D primary_color = QVector4D(0.75F, 0.18F, 0.12F, 1.0F);
  QVector4D secondary_color = QVector4D(0.95F, 0.85F, 0.45F, 1.0F);
  QVector4D border_color = QVector4D(0.15F, 0.10F, 0.08F, 1.0F);
  QVector4D shadow_color = QVector4D(0.0F, 0.0F, 0.0F, 0.4F);
  float size = 0.025F;
  float border_width = 2.0F;
  bool show_shadow = true;
};

struct CartographicSymbolInstance {
  QVector2D position;
  int symbol_type;
  float size;
  int importance;
};

struct CartographicSymbolLayer {
  VertexArrayHandle vao;
  BufferHandle vbo;
  std::vector<CartographicSymbolInstance> symbols;
  std::vector<LineSpan> spans;
  int total_vertices = 0;
  bool ready = false;

  QVector4D fill_color = QVector4D(0.35F, 0.30F, 0.25F, 0.85F);
  QVector4D stroke_color = QVector4D(0.18F, 0.15F, 0.12F, 0.95F);
  QVector4D shadow_color = QVector4D(0.0F, 0.0F, 0.0F, 0.35F);
  float stroke_width = 1.5F;
  bool show_shadow = true;
};

struct TerrainMesh {
  VertexArrayHandle vao;
  BufferHandle vbo;
  int vertex_count = 0;
  bool ready = false;

  float height_scale = 0.05F;
  float z_base = 0.0F;
};

struct HillshadeLayer {
  TextureHandle texture_id;
  int width = 0;
  int height = 0;
  bool ready = false;

  QVector3D light_direction{0.35F, 0.85F, 0.40F};
  float ambient = 0.25F;
  float intensity = 1.0F;
};

struct HeightmapData {
  std::vector<float> samples;
  int width = 0;
  int height = 0;
  float min_m = 0.0F;
  float max_m = 0.0F;
  bool ready = false;
};

struct ProvinceLabel {
  QString text;
  QVector2D position;
  int importance;
  bool is_sea = false;
};

struct LabelLayer {
  VertexArrayHandle vao;
  BufferHandle vbo;
  std::vector<ProvinceLabel> labels;
  int total_vertices = 0;
  bool ready = false;

  TextureHandle font_texture;
};

struct FilmPolyline {
  std::vector<QVector2D> uv;
  std::vector<float> height;
};

class CampaignMapRenderer : protected QOpenGLFunctions_3_3_Core {
public:
  CampaignMapRenderer();
  ~CampaignMapRenderer();
  CampaignMapRenderer(const CampaignMapRenderer&) = delete;
  auto operator=(const CampaignMapRenderer&) -> CampaignMapRenderer& = delete;
  CampaignMapRenderer(CampaignMapRenderer&&) = delete;
  auto operator=(CampaignMapRenderer&&) -> CampaignMapRenderer& = delete;

  // The framebuffer the next frames draw into.
  void set_target_size(const QSize& size) { m_size = size; }
  // Draws one frame into the bound framebuffer. Returns true when the map is
  // animating (a hovered province pulses) and wants another frame soon.
  auto render() -> bool;
  void synchronize(const CampaignMapViewState& view);

private:
  static constexpr int k_outline_steps = 12;

  auto ensure_initialized() -> bool;
  void ensure_film_layers();
  auto init_shaders() -> bool;
  auto ensure_pixel_program() -> bool;
  void init_asset_shader(QOpenGLShaderProgram& program, const QString& name);
  void
  build_quad(VertexArrayHandle& vao, BufferHandle& vbo, float min_uv, float max_uv);
  void init_quad();
  void init_land_mesh();
  void init_line_layer(LineLayer& layer,
                       const QString& resource_path,
                       const QVector4D& color,
                       float width);
  void init_province_layer(ProvinceLayer& layer, const QString& resource_path);
  void init_borders_layer(LineLayer& layer,
                          const QString& resource_path,
                          const QVector4D& color,
                          float width);
  void init_path_layer(PathLayer& layer, const QString& resource_path);
  void init_symbol_layer(CartographicSymbolLayer& layer, const QString& resource_path);
  void build_symbol_geometry(CartographicSymbolLayer& layer);
  void draw_symbol_layer(const CartographicSymbolLayer& layer,
                         const QMatrix4x4& mvp,
                         float z_offset);
  void init_terrain_mesh(TerrainMesh& mesh, int resolution);
  void init_hillshade_layer(HillshadeLayer& layer, int width, int height);
  auto load_heightmap_data(const QString& image_path,
                           const QString& meta_path) -> HeightmapData;
  void init_label_layer(LabelLayer& layer, const QString& resource_path);
  void build_label_geometry(LabelLayer& layer);
  void draw_label_layer(const LabelLayer& layer, const QMatrix4x4& mvp, float z_offset);
  void compute_mvp(QMatrix4x4& out_mvp) const;
  using GroundPictures = std::array<std::future<QImage>, 4>;
  auto upload_ground_picture(const QImage& image, bool numbers) -> TextureHandle;
  static auto read_ground_pictures() -> GroundPictures;
  void init_ground(GroundPictures pictures);
  void init_march();
  void bind_ground_pictures(bool bound);
  void draw_ground(const QMatrix4x4& mvp);
  void draw_quiet_places(const QMatrix4x4& mvp);
  void draw_march(const QMatrix4x4& mvp);
  void draw_textured_layer(QOpenGLTexture* texture,
                           BorrowedGlName vao,
                           int vertex_count,
                           const QMatrix4x4& mvp,
                           float alpha,
                           float z_offset);
  void draw_terrain_layer(const TerrainMesh& mesh, const QMatrix4x4& mvp);
  void draw_line_layer(const LineLayer& layer, const QMatrix4x4& mvp, float z_offset);
  static auto safe_normalized(const QVector2D& v) -> QVector2D;
  static auto perp(const QVector2D& v) -> QVector2D;
  void build_path_strip(const std::vector<QVector2D>& input,
                        float half_width,
                        std::vector<QVector2D>& out) const;
  void
  update_path_mesh(StrokeMesh& mesh, const std::vector<QVector2D>& points, float width);
  auto uv_width_for_pixels(float px) const -> float;
  void draw_path_mesh(const StrokeMesh& mesh);
  void
  draw_progressive_path_layers(PathLayer& layer, const QMatrix4x4& mvp, float z_offset);
  void update_mission_badge_position(MissionBadge& badge,
                                     const PathLayer& path_layer,
                                     int mission_index);
  void build_badge_geometry(MissionBadge& badge);
  void draw_mission_badge(MissionBadge& badge, const QMatrix4x4& mvp, float z_offset);
  void apply_province_overrides(const QHash<QString, ProvinceVisual>& overrides);
  void draw_province_layer(const ProvinceLayer& layer,
                           const QMatrix4x4& mvp,
                           float z_offset);
  [[nodiscard]] auto province_fill_color(const ProvinceSpan& span) const -> QVector4D;
  void draw_focused_province(QOpenGLShaderProgram& program,
                             const ProvinceSpan& span,
                             bool can_outline,
                             bool hovered);
  void draw_province_outline(QOpenGLShaderProgram& program,
                             const ProvinceSpan& span,
                             float radius_px,
                             const QVector4D& color);
  void render_film();
  [[nodiscard]] auto film_height(const QVector2D& uv) const -> float;
  [[nodiscard]] auto film_pixel_scale() const -> float;
  auto upload_film_regions() -> std::vector<int>;
  void draw_film_region_pieces(std::size_t index, const std::vector<int>& offsets);
  auto bind_film_region_program(const QMatrix4x4& mvp) -> QOpenGLShaderProgram*;
  void release_film_region_program(QOpenGLShaderProgram* program);
  void draw_film_region_fills(const QMatrix4x4& mvp, const std::vector<int>& offsets);
  void draw_film_region_rims(const QMatrix4x4& mvp, const std::vector<int>& offsets);
  void draw_pixel_geometry(const std::vector<QVector2D>& verts,
                           GLenum mode,
                           const QVector4D& color);
  [[nodiscard]] auto film_to_pixels(const QMatrix4x4& mvp,
                                    const std::vector<QVector2D>& uv_points) const
      -> std::vector<QVector2D>;
  void draw_film_stroke(const std::vector<QVector2D>& pixels,
                        float width,
                        const QVector4D& color,
                        const QVector2D& offset = QVector2D());
  static auto load_film_polylines(const QString& resource) -> std::vector<FilmPolyline>;
  void ensure_film_lines();
  static void append_strip_as_triangles(const std::vector<QVector2D>& strip,
                                        std::vector<QVector2D>& out);
  void draw_film_polyline_set(const QMatrix4x4& mvp,
                              const std::vector<FilmPolyline>& lines,
                              float width,
                              const QVector4D& color);
  void draw_film_lines(const QMatrix4x4& mvp);
  void draw_film_disc(const QVector2D& center, float radius, const QVector4D& color);
  void draw_film_route(const QMatrix4x4& mvp);

  QSize m_size;
  bool m_initialized = false;
  bool m_film_layers_ready = false;
  QOpenGLShaderProgram m_texture_program;
  QOpenGLShaderProgram m_line_program;
  QOpenGLShaderProgram m_terrain_program;
  QOpenGLShaderProgram m_province_program;
  QOpenGLShaderProgram m_ground_program;
  QOpenGLShaderProgram m_march_program;
  std::array<TextureHandle, 4> m_ground_pictures;
  VertexArrayHandle m_march_vao;
  BufferHandle m_march_vbo;
  int m_march_vertices = 0;
  VertexArrayHandle m_quiet_vao;
  BufferHandle m_quiet_vbo;
  std::vector<QRectF> m_quiet_places;
  int m_march_missions = 0;
  int m_reached_mission = 0;
  VertexArrayHandle m_quad_vao;
  BufferHandle m_quad_vbo;
  VertexArrayHandle m_ocean_vao;
  BufferHandle m_ocean_vbo;
  VertexArrayHandle m_land_vao;
  BufferHandle m_land_vbo;
  int m_land_vertex_count = 0;
  std::unique_ptr<QOpenGLTexture> m_base_texture;
  std::unique_ptr<QOpenGLTexture> m_water_texture;
  LineLayer m_coast_layer;
  LineLayer m_river_layer;
  PathLayer m_path_layer;
  LineLayer m_province_border_layer;
  ProvinceLayer m_province_layer;
  MissionBadge m_mission_badge;
  CartographicSymbolLayer m_symbol_layer;
  TerrainMesh m_terrain_mesh;
  HillshadeLayer m_hillshade;
  LabelLayer m_label_layer;
  float m_orbit_yaw = 185.0F;
  float m_orbit_pitch = 52.0F;
  float m_orbit_distance = 1.35F;
  float m_pan_u = 0.0F;
  float m_pan_v = 0.0F;
  QString m_hover_province_id;
  QString m_selected_province_id;
  int m_province_state_version = 0;
  int m_current_mission = 7;
  float m_terrain_height_scale = 0.15F;
  bool m_show_province_fills = true;
  qint64 m_hover_start_time = 0;
  qint64 m_last_update_time = 0;
  float m_province_fill_alpha = 1.0F;
  CampaignMapFilm::FrameState m_film;
  CampaignMapFilm::RoutePath m_film_route;
  int m_film_route_version = 0;
  CampaignMapFilm::TerrainHeightField m_film_heights;
  bool m_film_heights_tried = false;
  QOpenGLShaderProgram m_pixel_program;
  VertexArrayHandle m_pixel_vao;
  BufferHandle m_pixel_vbo;
  VertexArrayHandle m_region_vao;
  BufferHandle m_region_vbo;
  bool m_film_lines_loaded = false;
  float m_film_lines_drape = -1.0F;
  std::vector<FilmPolyline> m_film_coast;
  std::vector<FilmPolyline> m_film_rivers;
  bool m_wants_update = false;
};

} // namespace Render::GL::CampaignMap
