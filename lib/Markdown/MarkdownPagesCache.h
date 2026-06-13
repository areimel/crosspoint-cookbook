#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Epub/Page.h"

class MarkdownPagesCache {
 public:
  // Bump on ANY change to this header layout or to Page::serialize/deserialize.
  // An upstream cherry-pick that bumps SECTION_FILE_VERSION in lib/Epub/Epub/Section.cpp
  // almost certainly changed Page serialization -> bump this too (see CLAUDE.md).
  // v2: added language field to CacheKey (header text is localized; language changes
  //     must invalidate the page cache so the baked-in label words are re-generated).
  static constexpr uint8_t MD_CACHE_VERSION = 2;

  // Number of bytes read from the source file for the CRC32 integrity check.
  static constexpr size_t CRC_WINDOW = 1024;

  struct CacheKey {
    int32_t fontId;
    float lineCompression;
    uint8_t extraParagraphSpacing;
    uint8_t paragraphAlignment;
    uint16_t viewportWidth;
    uint16_t viewportHeight;
    uint8_t screenMargin;
    uint32_t sourceSize;
    uint32_t sourceCrc32;  // CRC32 of first min(CRC_WINDOW, sourceSize) bytes
    uint8_t language;      // SETTINGS.language — metadata header text is localized
  };

  explicit MarkdownPagesCache(const std::string& cacheDir);  // file path = cacheDir + "/pages.bin"

  // Open, validate magic/version/every key field, read pageCount+lutOffset, close.
  // Returns false on ANY mismatch or truncation.
  bool tryLoad(const CacheKey& key);

  // Open member HalFile for write, write header with pageCount/lutOffset placeholders.
  bool beginBuild(const CacheKey& key);

  // Record file position in lut vector, serialize page to file, page freed on return.
  bool addPage(std::unique_ptr<Page> page);

  // Append LUT (uint32 absolute offsets), seek back to patch pageCount+lutOffset, explicit close.
  bool finalizeBuild();

  // Explicit close + Storage.remove(path).
  void abortBuild();

  // Local HalFile per call (DESTRUCTOR_CLOSES_FILE) -> seek LUT -> seek page ->
  // Page::deserialize. O(1).
  std::unique_ptr<Page> loadPage(uint16_t i);

  uint16_t getPageCount() const { return pageCount; }

  // Standard CRC-32 (poly 0xEDB88320 reflected), nibble-table (16-entry).
  static uint32_t crc32(const uint8_t* data, size_t len);

 private:
  std::string path;
  HalFile file;  // member file used ONLY during build; explicit close in finalize/abort
  std::vector<uint32_t> lut;
  uint16_t pageCount = 0;
  uint32_t lutOffset = 0;

  // Byte offset of the pageCount field in the header (for patching).
  // Layout: magic(4) + version(1) + fontId(4) + lineCompression(4) +
  //         extraParagraphSpacing(1) + paragraphAlignment(1) +
  //         viewportWidth(2) + viewportHeight(2) + screenMargin(1) +
  //         sourceSize(4) + sourceCrc32(4) + language(1) = 29 bytes before pageCount
  static constexpr uint32_t HEADER_PAGECNT_OFFSET = 29;
  // pageCount(2) + lutOffset(4) = 6 bytes after HEADER_PAGECNT_OFFSET
  static constexpr uint32_t HEADER_TOTAL_SIZE = HEADER_PAGECNT_OFFSET + 2 + 4;
};
