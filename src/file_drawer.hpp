#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace ponpon {

enum class FileDrawerCategory : uint8_t {
  File = 0,
  Document,
  Image,
  Code,
  Archive,
  Pdf,
  Spreadsheet,
  Video,
  Audio
};

struct FileDrawerEntry {
  std::string name;
  std::string pathUtf8;
  std::string extension;
  FileDrawerCategory category = FileDrawerCategory::File;
  uint64_t sizeBytes = 0;
  int64_t addedAtMs = 0;
  bool available = true;
};

enum class DrawerAddStatus : uint8_t {
  Added = 0,
  Duplicate,
  Rejected,
  Full
};

enum class DrawerRepositionPhase : uint8_t {
  Idle = 0,
  FadingOut,
  FadingIn
};

struct DrawerVisualState {
  bool visible = false;
  float x = 480.0f;
  float y = 692.0f;
  float facing = 1.0f; // +1 = sits left of pet facing right, -1 = sits right of pet facing left
  float opacity = 0.0f;
  float open = 0.0f;
  float hover = 0.0f;
  float bounce = 0.0f;
  float tilt = 0.0f;
  float paperPop = 0.0f;
  float fileCount = 0.0f;
  bool manualMoved = false;
  DrawerRepositionPhase repositionPhase = DrawerRepositionPhase::Idle;
};

class FileDrawerController {
 public:
  static constexpr size_t kMaxEntries = 64;
  static constexpr size_t kMaxPathBytes = 1024;
  static constexpr size_t kMaxNameBytes = 256;

  FileDrawerController() = default;

  // Stash management (portable UTF-8, bounded fixed-size storage)
  DrawerAddStatus addEntry(
      const std::string& pathUtf8,
      const std::string& displayNameUtf8,
      uint64_t sizeBytes,
      int64_t nowMs);
  bool removeAt(size_t index);
  size_t clearMissing();
  void refreshAvailability();
  void clearAll();

  size_t count() const { return count_; }
  const FileDrawerEntry* entryAt(size_t index) const;
  void setEntryAvailable(size_t index, bool available);

  // Safe text persistence (tab-separated UTF-8, rejects control chars)
  std::string serializeToText() const;
  void loadFromText(const std::string& text);

  // Layout, visibility, interaction & animation
  void initialize(
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible);
  void setVisible(
      bool visible,
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible,
      bool immediate = false);
  void resetLayout(
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible);
  void setManualPosition(
      float nextX,
      float nextY,
      float width,
      float height,
      float floorY,
      float effScale);
  void setHovered(bool hovered) { hovered_ = hovered; }
  void setPanelOpen(bool open) { panelOpen_ = open; }
  bool isPanelOpen() const { return panelOpen_; }
  void togglePanelOpen() { panelOpen_ = !panelOpen_; }
  void triggerDropFeedback(int addedCount);
  void triggerBounce(float strength = 0.85f);

  // Authoritative manual pet pickup-and-drop hook (deduplicated by sessionId)
  bool onManualPetDropCommitted(
      uint32_t sessionId,
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible);

  void step(
      float rawDt,
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible);

  bool isDesiredVisible() const { return desiredVisible_; }
  bool visible() const { return state_.visible; }
  const DrawerVisualState& state() const { return state_; }
  float x() const { return state_.x; }
  float y() const { return state_.y; }
  float targetX() const { return hasPendingTarget_ ? pendingTarget_.x : state_.x; }
  bool manualMoved() const { return state_.manualMoved; }

  static FileDrawerCategory classifyExtension(const std::string& extLower);
  static const char* categoryTag(FileDrawerCategory cat);
  static std::string formatSize(uint64_t bytes);

 private:
  struct PlacementResult {
    float x = 480.0f;
    float y = 692.0f;
    float facing = 1.0f;
  };

  static PlacementResult chooseLayout(
      float petX,
      float floorY,
      float width,
      float height,
      float effScale,
      float houseX,
      bool houseVisible);
  void clampToWorkArea(float width, float height, float floorY, float effScale);
  void applyPendingTarget();

  std::array<FileDrawerEntry, kMaxEntries> entries_{};
  size_t count_ = 0;

  DrawerVisualState state_{};
  bool initialized_ = false;
  bool desiredVisible_ = false;
  float visOpacity_ = 0.0f;
  float repoOpacity_ = 1.0f;
  bool hovered_ = false;
  bool panelOpen_ = false;
  float dropOpenTimer_ = 0.0f;
  float bounceVel_ = 0.0f;
  float tiltVel_ = 0.0f;

  uint32_t lastDropSessionId_ = 0;
  bool hasPendingTarget_ = false;
  PlacementResult pendingTarget_{};
  float phaseElapsed_ = 0.0f;
  float fadeStartOpacity_ = 1.0f;
};

} // namespace ponpon
