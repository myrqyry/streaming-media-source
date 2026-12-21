#pragma once
#include <QByteArray>
#include <cstdint>
#include <optional>

struct GifAdmission {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t frames = 0;
  uint64_t memory = 0;
};

inline std::optional<GifAdmission> inspectGif(const QByteArray &data) {
  qsizetype position = 0;
  auto takeByte = [&](uint8_t &value) {
    if (position >= data.size())
      return false;
    value = static_cast<uint8_t>(data[position++]);
    return true;
  };
  auto take16 = [&](uint16_t &value) {
    uint8_t low = 0, high = 0;
    if (!takeByte(low) || !takeByte(high))
      return false;
    value = static_cast<uint16_t>(low | (uint16_t(high) << 8));
    return true;
  };
  auto skip = [&](uint64_t bytes) {
    if (bytes > uint64_t(data.size() - position))
      return false;
    position += qsizetype(bytes);
    return true;
  };
  auto colorTable = [&](uint8_t packed) {
    return !(packed & 0x80) ||
           skip(3ull * (1ull << ((packed & 0x07) + 1)));
  };
  auto subBlocks = [&]() {
    for (;;) {
      uint8_t size = 0;
      if (!takeByte(size))
        return false;
      if (!size)
        return true;
      if (!skip(size))
        return false;
    }
  };

  if (data.size() < 13 ||
      (data.left(6) != "GIF87a" && data.left(6) != "GIF89a"))
    return std::nullopt;
  position = 6;
  uint16_t width = 0, height = 0;
  uint8_t packed = 0;
  if (!take16(width) || !take16(height) || !takeByte(packed) || !skip(2) ||
      !colorTable(packed))
    return std::nullopt;

  GifAdmission result{width, height, 0, 0};
  for (;;) {
    uint8_t introducer = 0;
    if (!takeByte(introducer))
      return std::nullopt;
    if (introducer == 0x3b) {
      if (!result.frames)
        return std::nullopt;
      break;
    }
    if (introducer == 0x21) {
      uint8_t label = 0;
      if (!takeByte(label) || !subBlocks())
        return std::nullopt;
      continue;
    }
    if (introducer != 0x2c || !skip(8))
      return std::nullopt;
    if (!takeByte(packed) || !colorTable(packed) || !skip(1) || !subBlocks())
      return std::nullopt;
    ++result.frames;
  }

  const uint64_t pixels = uint64_t(result.width) * result.height;
  if (!result.width || !result.height || result.width > 8192 ||
      result.height > 8192 || pixels > 16ull * 1024 * 1024)
    return std::nullopt;
  const uint64_t frameBytes = pixels * 4;
  uint64_t memory = data.size();
  auto add = [&](uint64_t bytes) {
    if (bytes > UINT64_MAX - memory)
      return false;
    memory += bytes;
    return true;
  };
  if ((result.frames > 1 &&
       (result.frames > (UINT64_MAX - frameBytes) / frameBytes ||
        !add(frameBytes * result.frames) ||
        !add(uint64_t(result.frames) * sizeof(void *)))) ||
      !add(frameBytes))
    return std::nullopt;
  result.memory = memory;
  return result;
}

inline bool admitGif(const QByteArray &data) {
  auto info = inspectGif(data);
  return info && info->memory <= 128ull * 1024 * 1024;
}
