#include "Markdown.h"

#include <FsHelpers.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <Logging.h>

Markdown::Markdown(std::string path, std::string cacheBasePath)
    : filepath(std::move(path)), cacheBasePath(std::move(cacheBasePath)) {
  // Generate cache path from file path hash
  const size_t hash = std::hash<std::string>{}(filepath);
  cachePath = this->cacheBasePath + "/md_" + std::to_string(hash);
}

bool Markdown::load() {
  if (loaded) {
    return true;
  }

  if (!Storage.exists(filepath.c_str())) {
    LOG_ERR("MD", "File does not exist: %s", filepath.c_str());
    return false;
  }

  HalFile file;
  if (!Storage.openFileForRead("MD", filepath, file)) {
    LOG_ERR("MD", "Failed to open file: %s", filepath.c_str());
    return false;
  }

  const size_t sz = file.size();
  file.close();

  if (sz > MAX_SOURCE_SIZE) {
    LOG_ERR("MD", "File too large to parse as Markdown (%zu bytes, max %zu): %s", sz, MAX_SOURCE_SIZE,
            filepath.c_str());
    return false;
  }

  fileSize = sz;
  loaded = true;
  LOG_DBG("MD", "Loaded Markdown file: %s (%zu bytes)", filepath.c_str(), fileSize);
  return true;
}

std::string Markdown::getTitle() const {
  // Extract filename without path and extension
  size_t lastSlash = filepath.find_last_of('/');
  std::string filename = (lastSlash != std::string::npos) ? filepath.substr(lastSlash + 1) : filepath;

  // Remove .md extension (case-insensitive)
  if (FsHelpers::hasMarkdownExtension(filename)) {
    // extension is always 3 chars: ".md"
    filename = filename.substr(0, filename.length() - 3);
  }

  return filename;
}

void Markdown::setupCacheDir() const {
  if (!Storage.exists(cacheBasePath.c_str())) {
    Storage.mkdir(cacheBasePath.c_str());
  }
  if (!Storage.exists(cachePath.c_str())) {
    Storage.mkdir(cachePath.c_str());
  }
}

std::string Markdown::findCoverImage() const {
  // Get the folder containing the md file
  size_t lastSlash = filepath.find_last_of('/');
  std::string folder = (lastSlash != std::string::npos) ? filepath.substr(0, lastSlash) : "";
  if (folder.empty()) {
    folder = "/";
  }

  // Get the base filename without extension
  std::string baseName = getTitle();

  // Image extensions to try
  const char* extensions[] = {".bmp", ".jpg", ".jpeg", ".png", ".BMP", ".JPG", ".JPEG", ".PNG"};

  // First priority: look for image with same name as md file (e.g., myrecipe.jpg)
  for (const auto& ext : extensions) {
    std::string coverPath = folder + "/" + baseName + ext;
    if (Storage.exists(coverPath.c_str())) {
      LOG_DBG("MD", "Found matching cover image: %s", coverPath.c_str());
      return coverPath;
    }
  }

  // Fallback: look for cover image files
  const char* coverNames[] = {"cover", "Cover", "COVER"};
  for (const auto& name : coverNames) {
    for (const auto& ext : extensions) {
      std::string coverPath = folder + "/" + std::string(name) + ext;
      if (Storage.exists(coverPath.c_str())) {
        LOG_DBG("MD", "Found fallback cover image: %s", coverPath.c_str());
        return coverPath;
      }
    }
  }

  return "";
}

std::string Markdown::getCoverBmpPath() const { return cachePath + "/cover.bmp"; }

bool Markdown::generateCoverBmp() const {
  // Already generated, return true
  if (Storage.exists(getCoverBmpPath().c_str())) {
    return true;
  }

  std::string coverImagePath = findCoverImage();
  if (coverImagePath.empty()) {
    LOG_DBG("MD", "No cover image found for Markdown file");
    return false;
  }

  // Setup cache directory
  setupCacheDir();

  if (FsHelpers::hasBmpExtension(coverImagePath)) {
    // Copy BMP file to cache
    LOG_DBG("MD", "Copying BMP cover image to cache");
    HalFile src, dst;
    if (!Storage.openFileForRead("MD", coverImagePath, src)) {
      return false;
    }
    if (!Storage.openFileForWrite("MD", getCoverBmpPath(), dst)) {
      return false;
    }
    uint8_t buffer[1024];
    while (src.available()) {
      int bytesRead = src.read(buffer, sizeof(buffer));
      if (bytesRead <= 0) break;
      dst.write(buffer, static_cast<size_t>(bytesRead));
    }
    LOG_DBG("MD", "Copied BMP cover to cache");
    return true;
  } else if (FsHelpers::hasJpgExtension(coverImagePath)) {
    // Convert JPG/JPEG to BMP
    LOG_DBG("MD", "Generating BMP from JPG cover image");
    HalFile coverJpg, coverBmp;
    if (!Storage.openFileForRead("MD", coverImagePath, coverJpg)) {
      return false;
    }
    if (!Storage.openFileForWrite("MD", getCoverBmpPath(), coverBmp)) {
      return false;
    }
    const bool success = JpegToBmpConverter::jpegFileToBmpStream(coverJpg, coverBmp);

    if (!success) {
      LOG_ERR("MD", "Failed to generate BMP from JPG cover image");
      Storage.remove(getCoverBmpPath().c_str());
    } else {
      LOG_DBG("MD", "Generated BMP from JPG cover image");
    }
    return success;
  }

  // PNG files are not supported (would need a PNG decoder)
  LOG_ERR("MD", "Cover image format not supported (only BMP/JPG/JPEG)");
  return false;
}

bool Markdown::clearCache() const {
  if (!Storage.exists(cachePath.c_str())) {
    LOG_DBG("MD", "Cache does not exist, no action needed");
    return true;
  }

  if (!Storage.removeDir(cachePath.c_str())) {
    LOG_ERR("MD", "Failed to clear cache");
    return false;
  }

  LOG_DBG("MD", "Cache cleared successfully");
  return true;
}

bool Markdown::readContent(uint8_t* buffer, size_t offset, size_t length) const {
  if (!loaded) {
    return false;
  }

  HalFile file;
  if (!Storage.openFileForRead("MD", filepath, file)) {
    return false;
  }

  if (!file.seek(offset)) {
    return false;
  }

  size_t bytesRead = file.read(buffer, length);
  return bytesRead > 0;
}
