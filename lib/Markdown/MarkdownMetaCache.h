#pragma once

#include <cstdint>
#include <string>

#include "FrontmatterParser.h"

class MarkdownMetaCache {
 public:
  // Bump when RecipeMetadata layout changes (new fields, field resizes, etc.)
  static constexpr uint8_t META_VERSION = 1;

  // Writes <cacheDir>/meta.bin: magic "MDMT", META_VERSION, then RecipeMetadata
  // fields serialized field-by-field (each char array as fixed-length bytes,
  // tagCount as uint8). Returns false on any write failure (LOG_ERR; not fatal
  // to the page cache — pages.bin is already finalized by the time this is called).
  static bool write(const std::string& cacheDir, const RecipeMetadata& meta);

  // Reads <cacheDir>/meta.bin. Returns false on missing file, magic mismatch,
  // or version mismatch — caller should silently rebuild (FR-19).
  static bool read(const std::string& cacheDir, RecipeMetadata& meta);
};
