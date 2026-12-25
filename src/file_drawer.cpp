#include "file_drawer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <system_error>

namespace ponpon {
namespace {

constexpr float kFadeOutSec = 0.28f;
constexpr float kFadeInSec = 0.30f;
constexpr float kVisFadeInSpeed = 5.4f;
constexpr float kVisFadeOutSpeed = 3.2f;

float clampfLocal(float v, float lo, float hi) {
  return std::max(lo, std::min(hi, v));
}

float smoothEaseOut(float u) {
  const float t = clampfLocal(u, 0.0f, 1.0f);
  return 1.0f - std::pow(1.0f - t, 2.35f);
}

bool hasControlOrTab(const std::string& s) {
  for (unsigned char ch : s) {
    if (ch < 0x20u || ch == 0x7Fu) {
      return true;
    }
  }
  return false;
}

std::string toLowerAscii(std::string s) {
  for (char& ch : s) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return s;
}

bool pathsEqualCaseInsensitive(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    unsigned char ca = static_cast<unsigned char>(a[i]);
    unsigned char cb = static_cast<unsigned char>(b[i]);
    if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
    if (ca == '/') ca = '\\';
    if (cb == '/') cb = '\\';
    if (ca != cb) return false;
  }
  return true;
}

std::string extractExtensionLower(const std::string& nameOrPath) {
  const size_t slash = nameOrPath.find_last_of("\\/");
  const size_t dot = nameOrPath.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
    return {};
  }
  return toLowerAscii(nameOrPath.substr(dot));
}

std::string extractBaseName(const std::string& pathUtf8) {
  const size_t slash = pathUtf8.find_last_of("\\/");
  if (slash == std::string::npos) return pathUtf8;
  return pathUtf8.substr(slash + 1);
}

std::string sanitizeDisplayName(const std::string& raw, size_t maxBytes) {
  std::string out;
  out.reserve(std::min(raw.size(), maxBytes));
  for (unsigned char ch : raw) {
    if (ch < 0x20u || ch == 0x7Fu) continue;
    if (out.size() >= maxBytes) break;
    out.push_back(static_cast<char>(ch));
  }
  return out;
}

} // namespace

FileDrawerCategory FileDrawerController::classifyExtension(const std::string& extLower) {
  if (extLower == ".pdf") return FileDrawerCategory::Pdf;
  if (extLower == ".png" || extLower == ".jpg" || extLower == ".jpeg" ||
      extLower == ".webp" || extLower == ".gif" || extLower == ".bmp" ||
      extLower == ".svg" || extLower == ".ico") {
    return FileDrawerCategory::Image;
  }
  if (extLower == ".doc" || extLower == ".docx" || extLower == ".txt" ||
      extLower == ".md" || extLower == ".rtf" || extLower == ".odt") {
    return FileDrawerCategory::Document;
  }
  if (extLower == ".csv" || extLower == ".tsv" || extLower == ".xls" ||
      extLower == ".xlsx" || extLower == ".ods") {
    return FileDrawerCategory::Spreadsheet;
  }
  if (extLower == ".zip" || extLower == ".rar" || extLower == ".7z" ||
      extLower == ".tar" || extLower == ".gz") {
    return FileDrawerCategory::Archive;
  }
  if (extLower == ".mp4" || extLower == ".mov" || extLower == ".mkv" ||
      extLower == ".avi" || extLower == ".webm") {
    return FileDrawerCategory::Video;
  }
  if (extLower == ".mp3" || extLower == ".wav" || extLower == ".flac" ||
      extLower == ".ogg" || extLower == ".m4a") {
    return FileDrawerCategory::Audio;
  }
  if (extLower == ".c" || extLower == ".cc" || extLower == ".cpp" ||
      extLower == ".h" || extLower == ".hpp" || extLower == ".hlsl" ||
      extLower == ".glsl" || extLower == ".ts" || extLower == ".tsx" ||
      extLower == ".js" || extLower == ".jsx" || extLower == ".py" ||
      extLower == ".rs" || extLower == ".go" || extLower == ".json" ||
      extLower == ".xml" || extLower == ".yaml" || extLower == ".yml" ||
      extLower == ".toml" || extLower == ".ini" || extLower == ".ps1" ||
      extLower == ".sh" || extLower == ".css" || extLower == ".html") {
    return FileDrawerCategory::Code;
  }
  return FileDrawerCategory::File;
}

const char* FileDrawerController::categoryTag(FileDrawerCategory cat) {
  switch (cat) {
    case FileDrawerCategory::Document: return "DOC";
    case FileDrawerCategory::Image: return "IMG";
    case FileDrawerCategory::Code: return "CODE";
    case FileDrawerCategory::Archive: return "ZIP";
    case FileDrawerCategory::Pdf: return "PDF";
    case FileDrawerCategory::Spreadsheet: return "XLS";
    case FileDrawerCategory::Video: return "VID";
    case FileDrawerCategory::Audio: return "AUD";
    case FileDrawerCategory::File:
    default: return "FILE";
  }
}

std::string FileDrawerController::formatSize(uint64_t bytes) {
  char buf[32] = {};
  if (bytes == 0) return "Folder";
  if (bytes < 1024ull) {
    std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
  } else if (bytes < 1024ull * 1024ull) {
    std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
  } else if (bytes < 1024ull * 1024ull * 1024ull) {
    std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else {
    std::snprintf(buf, sizeof(buf), "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
  }
  return buf;
}

DrawerAddStatus FileDrawerController::addEntry(
    const std::string& pathUtf8,
    const std::string& displayNameUtf8,
    uint64_t sizeBytes,
    int64_t nowMs) {
  if (pathUtf8.empty() || pathUtf8.size() > kMaxPathBytes || hasControlOrTab(pathUtf8)) {
    return DrawerAddStatus::Rejected;
  }
  for (size_t i = 0; i < count_; ++i) {
    if (pathsEqualCaseInsensitive(entries_[i].pathUtf8, pathUtf8)) {
      entries_[i].available = true;
      return DrawerAddStatus::Duplicate;
    }
  }
  if (count_ >= kMaxEntries) {
    return DrawerAddStatus::Full;
  }

  std::string name = sanitizeDisplayName(
      displayNameUtf8.empty() ? extractBaseName(pathUtf8) : displayNameUtf8,
      kMaxNameBytes);
  if (name.empty()) {
    name = "File";
  }
  const std::string ext = extractExtensionLower(name.empty() ? pathUtf8 : name);

  FileDrawerEntry entry{};
  entry.name = std::move(name);
  entry.pathUtf8 = pathUtf8;
  entry.extension = ext;
  entry.category = classifyExtension(ext);
  entry.sizeBytes = sizeBytes;
  entry.addedAtMs = nowMs;
  entry.available = true;

  entries_[count_++] = std::move(entry);
  state_.fileCount = static_cast<float>(count_);
  return DrawerAddStatus::Added;
}

bool FileDrawerController::removeAt(size_t index) {
  if (index >= count_) return false;
  for (size_t i = index + 1; i < count_; ++i) {
    entries_[i - 1] = std::move(entries_[i]);
  }
  entries_[count_ - 1] = FileDrawerEntry{};
  --count_;
  state_.fileCount = static_cast<float>(count_);
  return true;
}

size_t FileDrawerController::clearMissing() {
  size_t writeIdx = 0;
  size_t removed = 0;
  for (size_t i = 0; i < count_; ++i) {
    if (entries_[i].available) {
      if (writeIdx != i) {
        entries_[writeIdx] = std::move(entries_[i]);
      }
      ++writeIdx;
    } else {
      ++removed;
    }
  }
  for (size_t i = writeIdx; i < count_; ++i) {
    entries_[i] = FileDrawerEntry{};
  }
  count_ = writeIdx;
  state_.fileCount = static_cast<float>(count_);
  return removed;
}

void FileDrawerController::refreshAvailability() {
  for (size_t i = 0; i < count_; ++i) {
    std::error_code ec;
    const std::filesystem::path p(
        std::u8string_view(
            reinterpret_cast<const char8_t*>(entries_[i].pathUtf8.data()),
            entries_[i].pathUtf8.size()));
    const bool exists = std::filesystem::exists(p, ec);
    entries_[i].available = (!ec && exists);
  }
}

void FileDrawerController::clearAll() {
  for (size_t i = 0; i < count_; ++i) {
    entries_[i] = FileDrawerEntry{};
  }
  count_ = 0;
  state_.fileCount = 0.0f;
}

const FileDrawerEntry* FileDrawerController::entryAt(size_t index) const {
  if (index >= count_) return nullptr;
  return &entries_[index];
}

void FileDrawerController::setEntryAvailable(size_t index, bool available) {
  if (index >= count_) return;
  entries_[index].available = available;
}

std::string FileDrawerController::serializeToText() const {
  std::ostringstream oss;
  oss << "PONPON_DRAWER_V1\n";
  for (size_t i = 0; i < count_; ++i) {
    const FileDrawerEntry& e = entries_[i];
    if (e.pathUtf8.empty() || hasControlOrTab(e.pathUtf8)) continue;
    const std::string cleanName = sanitizeDisplayName(e.name, kMaxNameBytes);
    oss << e.sizeBytes << '\t'
        << e.addedAtMs << '\t'
        << cleanName << '\t'
        << e.pathUtf8 << '\n';
  }
  return oss.str();
}

void FileDrawerController::loadFromText(const std::string& text) {
  clearAll();
  if (text.empty()) return;

  std::istringstream iss(text);
  std::string line;
  bool headerSeen = false;
  while (std::getline(iss, line)) {
    while (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) continue;
    if (!headerSeen) {
      headerSeen = true;
      if (line == "PONPON_DRAWER_V1") continue;
      return;
    }

    const size_t t1 = line.find('\t');
    if (t1 == std::string::npos) continue;
    const size_t t2 = line.find('\t', t1 + 1);
    if (t2 == std::string::npos) continue;
    const size_t t3 = line.find('\t', t2 + 1);
    if (t3 == std::string::npos) continue;

    const std::string sizeStr = line.substr(0, t1);
    const std::string addedStr = line.substr(t1 + 1, t2 - t1 - 1);
    const std::string nameStr = line.substr(t2 + 1, t3 - t2 - 1);
    const std::string pathStr = line.substr(t3 + 1);
    if (pathStr.empty() || pathStr.size() > kMaxPathBytes) continue;

    char* endSize = nullptr;
    const unsigned long long sizeVal = std::strtoull(sizeStr.c_str(), &endSize, 10);
    char* endAdded = nullptr;
    const long long addedVal = std::strtoll(addedStr.c_str(), &endAdded, 10);
    if (endSize == sizeStr.c_str() || endAdded == addedStr.c_str()) continue;

    addEntry(
        pathStr,
        nameStr,
        static_cast<uint64_t>(sizeVal),
        static_cast<int64_t>(addedVal));
  }
}

FileDrawerController::PlacementResult FileDrawerController::chooseLayout(
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible) {
  const float s = clampfLocal(effScale, 0.65f, 2.5f);
  const float offset = 88.0f * s;
  const float margin = 40.0f * s;
  const float minY = std::min(floorY, std::max(64.0f * s, 60.0f));
  const float maxY = std::max(minY, std::min(height - 12.0f, floorY));
  const float safeFloorY = clampfLocal(floorY, minY, maxY);

  auto scoreSide = [&](float candX, bool isLeft) -> float {
    float penalty = 0.0f;
    const float clampedX = clampfLocal(candX, margin, std::max(margin, width - margin));
    if (candX < margin || candX > width - margin) {
      penalty += 10000.0f;
    }
    if (std::abs(clampedX - petX) < 68.0f * s) {
      penalty += 8000.0f;
    }
    const float edgeClear = isLeft ? (candX - margin) : (width - margin - candX);
    if (edgeClear < 52.0f * s) {
      penalty += (52.0f * s - edgeClear) * 14.0f;
    }
    if (houseVisible && std::abs(clampedX - houseX) < 76.0f * s) {
      penalty += 650.0f;
    }
    if (!isLeft) {
      penalty += 25.0f;
    }
    return penalty;
  };

  const float leftX = petX - offset;
  const float rightX = petX + offset;
  const bool chooseLeft = scoreSide(leftX, true) <= scoreSide(rightX, false);
  const float chosenRawX = chooseLeft ? leftX : rightX;

  PlacementResult out{};
  out.x = clampfLocal(chosenRawX, margin, std::max(margin, width - margin));
  out.y = safeFloorY;
  out.facing = chooseLeft ? 1.0f : -1.0f;
  return out;
}

void FileDrawerController::clampToWorkArea(
    float width,
    float height,
    float floorY,
    float effScale) {
  const float s = clampfLocal(effScale, 0.65f, 2.5f);
  const float marginX = 40.0f * s;
  const float minY = std::min(floorY, std::max(64.0f * s, 60.0f));
  const float maxY = std::max(minY, std::min(height - 12.0f, floorY));
  state_.x = clampfLocal(state_.x, marginX, std::max(marginX, width - marginX));
  state_.y = clampfLocal(floorY, minY, maxY);
}

void FileDrawerController::initialize(
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible) {
  const PlacementResult p = chooseLayout(petX, floorY, width, height, effScale, houseX, houseVisible);
  state_.x = p.x;
  state_.y = p.y;
  state_.facing = p.facing;
  desiredVisible_ = (count_ > 0);
  visOpacity_ = desiredVisible_ ? 1.0f : 0.0f;
  repoOpacity_ = 1.0f;
  state_.opacity = visOpacity_;
  state_.visible = desiredVisible_;
  state_.repositionPhase = DrawerRepositionPhase::Idle;
  state_.manualMoved = false;
  state_.fileCount = static_cast<float>(count_);
  hasPendingTarget_ = false;
  phaseElapsed_ = 0.0f;
  initialized_ = true;
}

void FileDrawerController::setVisible(
    bool visible,
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible,
    bool immediate) {
  const bool wasDesired = desiredVisible_;
  desiredVisible_ = visible;

  if (!visible) {
    hovered_ = false;
    panelOpen_ = false;
    dropOpenTimer_ = 0.0f;
    state_.repositionPhase = DrawerRepositionPhase::Idle;
    hasPendingTarget_ = false;
    repoOpacity_ = 1.0f;
    if (immediate) {
      visOpacity_ = 0.0f;
      state_.opacity = 0.0f;
      state_.visible = false;
    } else if (visOpacity_ > 0.005f) {
      state_.visible = true; // remain rendered while smoothly fading out
    }
    return;
  }

  if (!wasDesired) {
    if (!initialized_ || !state_.manualMoved) {
      const PlacementResult p = chooseLayout(petX, floorY, width, height, effScale, houseX, houseVisible);
      state_.x = p.x;
      state_.y = p.y;
      state_.facing = p.facing;
      initialized_ = true;
    } else {
      clampToWorkArea(width, height, floorY, effScale);
    }
    state_.repositionPhase = DrawerRepositionPhase::Idle;
    hasPendingTarget_ = false;
    repoOpacity_ = 1.0f;
    state_.visible = true;
    if (immediate) {
      visOpacity_ = 1.0f;
      state_.opacity = 1.0f;
    } else {
      triggerBounce(0.60f);
    }
  }
}

void FileDrawerController::resetLayout(
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible) {
  state_.manualMoved = false;
  const PlacementResult p = chooseLayout(petX, floorY, width, height, effScale, houseX, houseVisible);
  state_.x = p.x;
  state_.y = p.y;
  state_.facing = p.facing;
  repoOpacity_ = 1.0f;
  state_.repositionPhase = DrawerRepositionPhase::Idle;
  hasPendingTarget_ = false;
  initialized_ = true;
  if (desiredVisible_) {
    state_.visible = true;
    triggerBounce(0.55f);
  }
}

void FileDrawerController::setManualPosition(
    float nextX,
    float /*nextY*/,
    float width,
    float height,
    float floorY,
    float effScale) {
  state_.repositionPhase = DrawerRepositionPhase::Idle;
  hasPendingTarget_ = false;
  repoOpacity_ = 1.0f;
  phaseElapsed_ = 0.0f;
  state_.manualMoved = true;
  state_.x = nextX;
  state_.y = floorY;
  initialized_ = true;
  clampToWorkArea(width, height, floorY, effScale);
}

void FileDrawerController::triggerBounce(float strength) {
  const float s = clampfLocal(strength, 0.1f, 1.4f);
  state_.bounce = std::max(state_.bounce, s * 0.45f);
  bounceVel_ += s * 3.8f;
  tiltVel_ += (state_.facing > 0.0f ? 1.0f : -1.0f) * s * 0.85f;
}

void FileDrawerController::triggerDropFeedback(int addedCount) {
  if (addedCount > 0) {
    state_.paperPop = 1.0f;
    dropOpenTimer_ = 2.4f;
    triggerBounce(1.0f);
  } else {
    triggerBounce(0.45f);
  }
}

void FileDrawerController::applyPendingTarget() {
  if (hasPendingTarget_) {
    state_.x = pendingTarget_.x;
    state_.y = pendingTarget_.y;
    state_.facing = pendingTarget_.facing;
    hasPendingTarget_ = false;
  }
  state_.repositionPhase = DrawerRepositionPhase::FadingIn;
  repoOpacity_ = 0.0f;
  phaseElapsed_ = 0.0f;
  triggerBounce(0.6f);
}

bool FileDrawerController::onManualPetDropCommitted(
    uint32_t sessionId,
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible) {
  if (sessionId == 0 || sessionId <= lastDropSessionId_) {
    return false;
  }
  lastDropSessionId_ = sessionId;

  // Do not reveal or move when drawer is closed/hidden
  if (!desiredVisible_) {
    return false;
  }

  const float s = clampfLocal(effScale, 0.65f, 2.5f);
  const float marginX = 40.0f * s;
  const float dxFromPet = std::abs(state_.x - petX);
  const float dyFromFloor = std::abs(state_.y - floorY);
  const bool inBounds =
      state_.x >= marginX &&
      state_.x <= width - marginX &&
      state_.y >= 64.0f * s &&
      state_.y <= std::min(height - 12.0f, floorY + 2.0f);

  // Already comfortably beside Ponpon -> avoid unnecessary jump
  if (dxFromPet >= 64.0f * s && dxFromPet <= 128.0f * s && dyFromFloor <= 28.0f * s && inBounds) {
    return false;
  }

  const PlacementResult layout = chooseLayout(petX, floorY, width, height, s, houseX, houseVisible);
  const float moveDist = std::hypot(layout.x - state_.x, layout.y - state_.y);
  if (moveDist < 20.0f * s && dxFromPet >= 64.0f * s && inBounds) {
    return false;
  }

  state_.manualMoved = false;
  pendingTarget_ = layout;
  hasPendingTarget_ = true;
  if (repoOpacity_ > 0.04f) {
    state_.repositionPhase = DrawerRepositionPhase::FadingOut;
    fadeStartOpacity_ = repoOpacity_;
    phaseElapsed_ = 0.0f;
  } else {
    applyPendingTarget();
  }
  return true;
}

void FileDrawerController::step(
    float rawDt,
    float petX,
    float floorY,
    float width,
    float height,
    float effScale,
    float houseX,
    bool houseVisible) {
  const float dt = clampfLocal(rawDt, 0.0001f, 0.05f);
  if (!initialized_) {
    initialize(petX, floorY, width, height, effScale, houseX, houseVisible);
  } else {
    clampToWorkArea(width, height, floorY, effScale);
  }

  state_.fileCount = static_cast<float>(count_);

  if (dropOpenTimer_ > 0.0f) {
    dropOpenTimer_ = std::max(0.0f, dropOpenTimer_ - dt);
  }

  // Smooth visibility fade (show / empty auto-hide / manual hide)
  if (desiredVisible_) {
    state_.visible = true;
    visOpacity_ = clampfLocal(visOpacity_ + dt * kVisFadeInSpeed, 0.0f, 1.0f);
  } else {
    visOpacity_ = clampfLocal(visOpacity_ - dt * kVisFadeOutSpeed, 0.0f, 1.0f);
    if (visOpacity_ <= 0.005f) {
      visOpacity_ = 0.0f;
      state_.visible = false;
    }
  }

  // Smooth reposition fade (disappear at old spot -> appear beside Ponpon)
  if (state_.repositionPhase == DrawerRepositionPhase::FadingOut) {
    phaseElapsed_ += dt;
    const float u = clampfLocal(phaseElapsed_ / kFadeOutSec, 0.0f, 1.0f);
    repoOpacity_ = fadeStartOpacity_ * (1.0f - smoothEaseOut(u));
    if (u >= 1.0f || repoOpacity_ <= 0.005f) {
      applyPendingTarget();
    }
  } else if (state_.repositionPhase == DrawerRepositionPhase::FadingIn) {
    phaseElapsed_ += dt;
    const float u = clampfLocal(phaseElapsed_ / kFadeInSec, 0.0f, 1.0f);
    repoOpacity_ = smoothEaseOut(u);
    if (u >= 1.0f) {
      repoOpacity_ = 1.0f;
      state_.repositionPhase = DrawerRepositionPhase::Idle;
      phaseElapsed_ = 0.0f;
    }
  } else {
    repoOpacity_ = 1.0f;
  }

  state_.opacity = visOpacity_ * repoOpacity_;

  const float targetOpen = (panelOpen_ || dropOpenTimer_ > 0.0f)
      ? 1.0f
      : (hovered_ ? 0.55f : 0.0f);
  const float openRate = 1.0f - std::exp(-10.5f * dt);
  state_.open = clampfLocal(state_.open + (targetOpen - state_.open) * openRate, 0.0f, 1.15f);

  const float targetHover = (hovered_ || panelOpen_) ? 1.0f : 0.0f;
  const float hoverRate = 1.0f - std::exp(-12.0f * dt);
  state_.hover = clampfLocal(state_.hover + (targetHover - state_.hover) * hoverRate, 0.0f, 1.0f);

  const float popRate = 1.0f - std::exp(-6.5f * dt);
  const float targetPop = (count_ > 0 && state_.open > 0.25f) ? 0.42f : 0.0f;
  state_.paperPop = clampfLocal(state_.paperPop + (targetPop - state_.paperPop) * popRate, 0.0f, 1.0f);

  // Damped spring for bounce and gentle tilt
  const float bounceAccel = -140.0f * state_.bounce - 14.0f * bounceVel_;
  bounceVel_ += bounceAccel * dt;
  state_.bounce = clampfLocal(state_.bounce + bounceVel_ * dt, -0.35f, 1.0f);
  if (std::abs(state_.bounce) < 0.001f && std::abs(bounceVel_) < 0.005f) {
    state_.bounce = 0.0f;
    bounceVel_ = 0.0f;
  }

  const float tiltAccel = -95.0f * state_.tilt - 11.0f * tiltVel_;
  tiltVel_ += tiltAccel * dt;
  state_.tilt = clampfLocal(state_.tilt + tiltVel_ * dt, -0.22f, 0.22f);
  if (std::abs(state_.tilt) < 0.001f && std::abs(tiltVel_) < 0.005f) {
    state_.tilt = 0.0f;
    tiltVel_ = 0.0f;
  }
}

} // namespace ponpon
