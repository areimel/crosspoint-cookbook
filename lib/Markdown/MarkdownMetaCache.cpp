#include "MarkdownMetaCache.h"

#include <HalStorage.h>
#include <Logging.h>

// Binary layout of meta.bin:
//  0: char[4]  magic "MDMT"
//  4: uint8    META_VERSION
//  5: char[128] title (fixed-length, NUL-padded)
// 133: char[32]  servings
// 165: char[32]  prep_time
// 197: char[32]  cook_time
// 229: char[32]  total_time
// 261: char[6][24] tags  (6 * 24 = 144 bytes)
// 405: uint8   tagCount
// Total: 406 bytes

static constexpr char MAGIC[4] = {'M', 'D', 'M', 'T'};

bool MarkdownMetaCache::write(const std::string& cacheDir, const RecipeMetadata& meta) {
  const std::string path = cacheDir + "/meta.bin";
  HalFile f;
  if (!Storage.openFileForWrite("MMC", path, f)) {
    LOG_ERR("MMC", "Failed to open meta.bin for write: %s", path.c_str());
    return false;
  }

  // Magic
  f.write(reinterpret_cast<const uint8_t*>(MAGIC), 4);

  // Version
  const uint8_t ver = META_VERSION;
  f.write(&ver, 1);

  // Fields: each char array written as fixed-length bytes (field-by-field per
  // CLAUDE.md alignment rules; fixed char arrays are byte arrays so this IS
  // deterministic).
  f.write(reinterpret_cast<const uint8_t*>(meta.title), sizeof(meta.title));
  f.write(reinterpret_cast<const uint8_t*>(meta.servings), sizeof(meta.servings));
  f.write(reinterpret_cast<const uint8_t*>(meta.prep_time), sizeof(meta.prep_time));
  f.write(reinterpret_cast<const uint8_t*>(meta.cook_time), sizeof(meta.cook_time));
  f.write(reinterpret_cast<const uint8_t*>(meta.total_time), sizeof(meta.total_time));
  f.write(reinterpret_cast<const uint8_t*>(meta.tags), sizeof(meta.tags));
  f.write(&meta.tagCount, 1);

  // f closes via DESTRUCTOR_CLOSES_FILE at scope exit
  return true;
}

bool MarkdownMetaCache::read(const std::string& cacheDir, RecipeMetadata& meta) {
  const std::string path = cacheDir + "/meta.bin";
  HalFile f;
  if (!Storage.openFileForRead("MMC", path, f)) {
    // Missing file is expected on first open — not an error worth logging
    return false;
  }

  // Validate magic
  char magic[4];
  if (f.read(reinterpret_cast<uint8_t*>(magic), 4) != 4 || magic[0] != MAGIC[0] || magic[1] != MAGIC[1] ||
      magic[2] != MAGIC[2] || magic[3] != MAGIC[3]) {
    LOG_ERR("MMC", "meta.bin: invalid magic bytes");
    return false;
  }

  // Validate version
  uint8_t version = 0;
  if (f.read(&version, 1) != 1 || version != META_VERSION) {
    LOG_ERR("MMC", "meta.bin: version mismatch (file=%u, current=%u)", version, META_VERSION);
    return false;
  }

  // Read fields into a scratch struct; commit to meta only on full success.
  RecipeMetadata scratch = {};
  const size_t titleRead = f.read(reinterpret_cast<uint8_t*>(scratch.title), sizeof(scratch.title));
  const size_t servRead = f.read(reinterpret_cast<uint8_t*>(scratch.servings), sizeof(scratch.servings));
  const size_t prepRead = f.read(reinterpret_cast<uint8_t*>(scratch.prep_time), sizeof(scratch.prep_time));
  const size_t cookRead = f.read(reinterpret_cast<uint8_t*>(scratch.cook_time), sizeof(scratch.cook_time));
  const size_t totRead = f.read(reinterpret_cast<uint8_t*>(scratch.total_time), sizeof(scratch.total_time));
  const size_t tagsRead = f.read(reinterpret_cast<uint8_t*>(scratch.tags), sizeof(scratch.tags));
  const size_t tcRead = f.read(&scratch.tagCount, 1);

  if (titleRead != sizeof(scratch.title) || servRead != sizeof(scratch.servings) ||
      prepRead != sizeof(scratch.prep_time) || cookRead != sizeof(scratch.cook_time) ||
      totRead != sizeof(scratch.total_time) || tagsRead != sizeof(scratch.tags) || tcRead != 1) {
    LOG_ERR("MMC", "meta.bin: truncated read");
    return false;
  }

  meta = scratch;
  // f closes via DESTRUCTOR_CLOSES_FILE at scope exit
  return true;
}
