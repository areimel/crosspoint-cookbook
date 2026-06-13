#include "MarkdownPagesCache.h"

#include <Logging.h>
#include <Memory.h>
#include <Serialization.h>

// Binary layout (field-by-field; no struct cast — RISC-V alignment):
//  0:  char[4]  magic "MDPG"
//  4:  uint8    MD_CACHE_VERSION (v2 adds language field)
//  5:  int32    fontId
//  9:  float    lineCompression
// 13:  uint8    extraParagraphSpacing
// 14:  uint8    paragraphAlignment
// 15:  uint16   viewportWidth
// 17:  uint16   viewportHeight
// 19:  uint8    screenMargin
// 20:  uint32   sourceSize
// 24:  uint32   sourceCrc32
// 28:  uint8    language        (added v2: metadata header text is localized)
// 29:  uint16   pageCount       (placeholder 0, patched by finalizeBuild)
// 31:  uint32   lutOffset       (placeholder 0, patched by finalizeBuild)
// 35:  ...      pages, each Page::serialize()
// lutOffset: pageCount x uint32 page file-offsets

static constexpr char MAGIC[4] = {'M', 'D', 'P', 'G'};

MarkdownPagesCache::MarkdownPagesCache(const std::string& cacheDir) : path(cacheDir + "/pages.bin") {}

bool MarkdownPagesCache::tryLoad(const CacheKey& key) {
  HalFile f;
  if (!Storage.openFileForRead("MPC", path, f)) {
    return false;
  }

  // Guard against truncated files before we start reading
  const size_t fileSize = f.size();
  if (fileSize < HEADER_TOTAL_SIZE) {
    LOG_ERR("MPC", "Cache file too small (%zu bytes)", fileSize);
    return false;
  }

  // Validate magic
  char magic[4];
  if (f.read(magic, 4) != 4 || magic[0] != MAGIC[0] || magic[1] != MAGIC[1] || magic[2] != MAGIC[2] ||
      magic[3] != MAGIC[3]) {
    LOG_ERR("MPC", "Invalid magic bytes");
    return false;
  }

  // Validate version
  uint8_t version = 0;
  serialization::readPod(f, version);
  if (version != MD_CACHE_VERSION) {
    LOG_ERR("MPC", "Cache version mismatch (file=%u, current=%u)", version, MD_CACHE_VERSION);
    return false;
  }

  // Validate every key field (read field-by-field to avoid unaligned access)
  int32_t fileFontId = 0;
  float fileLineCompression = 0.0f;
  uint8_t fileExtraParagraphSpacing = 0;
  uint8_t fileParagraphAlignment = 0;
  uint16_t fileViewportWidth = 0;
  uint16_t fileViewportHeight = 0;
  uint8_t fileScreenMargin = 0;
  uint32_t fileSourceSize = 0;
  uint32_t fileSourceCrc32 = 0;
  uint8_t fileLanguage = 0;

  serialization::readPod(f, fileFontId);
  serialization::readPod(f, fileLineCompression);
  serialization::readPod(f, fileExtraParagraphSpacing);
  serialization::readPod(f, fileParagraphAlignment);
  serialization::readPod(f, fileViewportWidth);
  serialization::readPod(f, fileViewportHeight);
  serialization::readPod(f, fileScreenMargin);
  serialization::readPod(f, fileSourceSize);
  serialization::readPod(f, fileSourceCrc32);
  serialization::readPod(f, fileLanguage);

  if (fileFontId != key.fontId || fileLineCompression != key.lineCompression ||
      fileExtraParagraphSpacing != key.extraParagraphSpacing || fileParagraphAlignment != key.paragraphAlignment ||
      fileViewportWidth != key.viewportWidth || fileViewportHeight != key.viewportHeight ||
      fileScreenMargin != key.screenMargin || fileSourceSize != key.sourceSize || fileSourceCrc32 != key.sourceCrc32 ||
      fileLanguage != key.language) {
    LOG_ERR("MPC", "Cache key mismatch");
    return false;
  }

  // Read pageCount and lutOffset
  uint16_t count = 0;
  uint32_t lut = 0;
  serialization::readPod(f, count);
  serialization::readPod(f, lut);

  // Validate LUT is reachable and plausible
  if (lut == 0 || lut >= fileSize) {
    LOG_ERR("MPC", "Invalid lutOffset %u (fileSize=%zu)", lut, fileSize);
    return false;
  }

  // LUT must fit: count * sizeof(uint32_t) bytes starting at lut
  if (static_cast<uint64_t>(lut) + static_cast<uint64_t>(count) * sizeof(uint32_t) > fileSize) {
    LOG_ERR("MPC", "LUT extends beyond end of file");
    return false;
  }

  pageCount = count;
  lutOffset = lut;
  // f closes via DESTRUCTOR_CLOSES_FILE at scope exit
  LOG_DBG("MPC", "Cache valid: %u pages", pageCount);
  return true;
}

bool MarkdownPagesCache::beginBuild(const CacheKey& key) {
  lut.clear();
  lut.reserve(64);
  pageCount = 0;
  lutOffset = 0;

  if (!Storage.openFileForWrite("MPC", path, file)) {
    LOG_ERR("MPC", "Failed to open cache for write: %s", path.c_str());
    return false;
  }

  // Write magic
  file.write(reinterpret_cast<const uint8_t*>(MAGIC), 4);

  // Write version and all key fields field-by-field
  serialization::writePod(file, MD_CACHE_VERSION);
  serialization::writePod(file, key.fontId);
  serialization::writePod(file, key.lineCompression);
  serialization::writePod(file, key.extraParagraphSpacing);
  serialization::writePod(file, key.paragraphAlignment);
  serialization::writePod(file, key.viewportWidth);
  serialization::writePod(file, key.viewportHeight);
  serialization::writePod(file, key.screenMargin);
  serialization::writePod(file, key.sourceSize);
  serialization::writePod(file, key.sourceCrc32);
  serialization::writePod(file, key.language);

  // Placeholder pageCount and lutOffset (patched in finalizeBuild)
  serialization::writePod(file, static_cast<uint16_t>(0));
  serialization::writePod(file, static_cast<uint32_t>(0));

  return true;
}

bool MarkdownPagesCache::addPage(std::unique_ptr<Page> page) {
  if (!file) {
    LOG_ERR("MPC", "addPage called without active build file");
    return false;
  }
  if (!page) {
    LOG_ERR("MPC", "addPage called with null page");
    return false;
  }

  const uint32_t position = static_cast<uint32_t>(file.position());
  if (!page->serialize(file)) {
    LOG_ERR("MPC", "Failed to serialize page %u", pageCount);
    return false;
  }

  lut.push_back(position);
  pageCount++;
  return true;
}  // page freed here (unique_ptr destructor)

bool MarkdownPagesCache::finalizeBuild() {
  if (!file) {
    LOG_ERR("MPC", "finalizeBuild called without active build file");
    return false;
  }

  lutOffset = static_cast<uint32_t>(file.position());

  // Write LUT: one uint32 absolute offset per page
  for (const uint32_t offset : lut) {
    serialization::writePod(file, offset);
  }

  // Seek back to patch pageCount and lutOffset in header
  if (!file.seek(HEADER_PAGECNT_OFFSET)) {
    LOG_ERR("MPC", "Failed to seek to pageCount in header");
    file.close();
    Storage.remove(path.c_str());
    return false;
  }
  serialization::writePod(file, pageCount);
  serialization::writePod(file, lutOffset);

  // Explicit close: member HalFile must be closed before any reopen or remove
  file.close();
  LOG_DBG("MPC", "Cache finalized: %u pages, lutOffset=%u", pageCount, lutOffset);
  return true;
}

void MarkdownPagesCache::abortBuild() {
  // Explicit close required before remove on the same path
  file.close();
  Storage.remove(path.c_str());
  lut.clear();
  pageCount = 0;
  lutOffset = 0;
  LOG_DBG("MPC", "Cache build aborted, file removed");
}

std::unique_ptr<Page> MarkdownPagesCache::loadPage(uint16_t i) {
  if (i >= pageCount) {
    LOG_ERR("MPC", "loadPage: index %u out of range (count=%u)", i, pageCount);
    return nullptr;
  }
  if (lutOffset == 0) {
    LOG_ERR("MPC", "loadPage: lutOffset not set (cache not loaded)");
    return nullptr;
  }

  // LOCAL HalFile per call — destructor closes it via DESTRUCTOR_CLOSES_FILE
  HalFile f;
  if (!Storage.openFileForRead("MPC", path, f)) {
    LOG_ERR("MPC", "loadPage: failed to open file");
    return nullptr;
  }

  // Seek to LUT entry for page i
  const uint32_t lutEntryPos = lutOffset + static_cast<uint32_t>(i) * sizeof(uint32_t);
  if (!f.seek(lutEntryPos)) {
    LOG_ERR("MPC", "loadPage: failed to seek to LUT entry %u", i);
    return nullptr;
  }

  uint32_t pagePos = 0;
  serialization::readPod(f, pagePos);

  if (!f.seek(pagePos)) {
    LOG_ERR("MPC", "loadPage: failed to seek to page data at %u", pagePos);
    return nullptr;
  }

  auto page = Page::deserialize(f);
  if (!page) {
    LOG_ERR("MPC", "loadPage: deserialization failed for page %u", i);
  }
  return page;
  // f closes via DESTRUCTOR_CLOSES_FILE at scope exit
}

uint32_t MarkdownPagesCache::crc32(const uint8_t* data, size_t len) {
  // Standard CRC-32, poly 0xEDB88320 (reflected), nibble-table (16-entry) to save flash.
  static constexpr uint32_t table[16] = {
      0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
      0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
  };

  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; i++) {
    const uint8_t b = data[i];
    crc = (crc >> 4) ^ table[(crc ^ b) & 0x0Fu];
    crc = (crc >> 4) ^ table[(crc ^ (b >> 4)) & 0x0Fu];
  }
  return crc ^ 0xFFFFFFFFu;
}
