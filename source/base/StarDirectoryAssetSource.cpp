#include "StarDirectoryAssetSource.hpp"
#include "StarFile.hpp"
#include "StarJsonExtra.hpp"

namespace Star {

DirectoryAssetSource::DirectoryAssetSource(String const& baseDirectory, StringList const& ignorePatterns, bool releaseFileHandles)
  : m_baseDirectory(baseDirectory), m_ignorePatterns(ignorePatterns), m_releaseFileHandles(releaseFileHandles) {
  readMetadataFromDisk(m_metadataFile, m_metadata, m_metadataIdentity);

  // Don't scan metadata files
  m_ignorePatterns.append("^/_metadata$");
  m_ignorePatterns.append("^/\\.metadata$");

  scanAll("/", m_assetPaths, &m_fileIdentities);

  m_assetPaths.sort();
}

bool DirectoryAssetSource::readMetadataFromDisk(Maybe<String>& outMetadataFile, JsonObject& outMetadata, FileIdentity& outIdentity) const {
  outMetadataFile.reset();
  outMetadata.clear();
  outIdentity = {};

  // Load metadata from either /_metadata or /.metadata, in that order.
  for (auto fileName : {"/_metadata", "/.metadata"}) {
    String metadataFile = toFilesystem(fileName);
    FileIdentity id = File::fileIdentity(metadataFile);
    if (id.exists && !id.isDirectory && !id.deletePending) {
      try {
        outMetadataFile = String(fileName);
        outIdentity = id;
        outMetadata = Json::parseJson(File::readFileString(metadataFile)).toObject();
        return true;
      } catch (JsonException const& e) {
        throw AssetSourceException(strf("Could not load metadata file '{}' from assets", metadataFile), e);
      } catch (IOException const&) {
        // File vanished between stat and read; continue.
      }
    }
  }
  return false;
}

JsonObject DirectoryAssetSource::metadata() const {
  return m_metadata;
}

StringList DirectoryAssetSource::assetPaths() const {
  return m_assetPaths;
}

IODevicePtr DirectoryAssetSource::open(String const& path) {
  String fsPath = toFilesystem(path);
  if (m_releaseFileHandles) {
    struct OnDemandFileReader : public IODevice {
      OnDemandFileReader(String fsPath, StreamOffset size)
        : fsPath(std::move(fsPath)), fileSize(size), filePos(0) {
        setMode(IOMode::Read);
      }

      size_t read(char* data, size_t len) override {
        len = min<StreamOffset>(len, fileSize - filePos);
        if (len == 0)
          return 0;
        auto tempFile = File::open(fsPath, IOMode::Read);
        size_t r = tempFile->readAbsolute(filePos, data, len);
        filePos += r;
        return r;
      }

      size_t write(char const*, size_t) override {
        throw IOException("Assets IODevices are read-only");
      }

      StreamOffset size() override {
        return fileSize;
      }

      StreamOffset pos() override {
        return filePos;
      }

      String deviceName() const override {
        return fsPath;
      }

      bool atEnd() override {
        return filePos >= fileSize;
      }

      void seek(StreamOffset p, IOSeek mode) override {
        if (mode == IOSeek::Absolute)
          filePos = clamp<StreamOffset>(p, 0, fileSize);
        else if (mode == IOSeek::Relative)
          filePos = clamp<StreamOffset>(filePos + p, 0, fileSize);
        else
          filePos = clamp<StreamOffset>(fileSize - p, 0, fileSize);
      }

      String fsPath;
      StreamOffset fileSize;
      StreamOffset filePos;
    };

    FileIdentity id = File::fileIdentity(fsPath);
    if (!id.exists || id.isDirectory || id.deletePending)
      throw IOException::format("Could not open asset file '{}': file does not exist", fsPath);
    return make_shared<OnDemandFileReader>(std::move(fsPath), static_cast<StreamOffset>(id.size));
  }

  auto file = make_shared<File>(std::move(fsPath));
  file->open(IOMode::Read);
  return file;
}

ByteArray DirectoryAssetSource::read(String const& path) {
  auto file = File::open(toFilesystem(path), IOMode::Read);
  return file->readBytes(file->size());
}

String DirectoryAssetSource::toFilesystem(String const& path) const {
  if (!path.beginsWith("/"))
    throw AssetSourceException::format("Asset path '{}' must be absolute in DirectoryAssetSource::toFilesystem", path);
  else
    return File::relativeTo(m_baseDirectory, File::convertDirSeparators(path.substr(1)));
}

void DirectoryAssetSource::setMetadata(JsonObject metadata) {
  if (metadata != m_metadata) {
    if (!m_metadataFile)
      m_metadataFile = String("/_metadata");

    m_metadata = std::move(metadata);

    if (m_metadata.empty()) {
      File::remove(toFilesystem(*m_metadataFile));
      m_metadataIdentity = {};
    } else {
      File::writeFile(Json(m_metadata).printJson(2, true), toFilesystem(*m_metadataFile));
      m_metadataIdentity = File::fileIdentity(toFilesystem(*m_metadataFile));
    }
  }
}

DirectoryAssetSource::DirectoryChanges DirectoryAssetSource::refresh() {
  DirectoryChanges changes;
  FileIdentity rootId = File::fileIdentity(m_baseDirectory);
  if (!rootId.exists || !rootId.isDirectory || rootId.deletePending) {
    changes.rootMissing = true;
    changes.removedPaths = m_assetPaths;
    m_assetPaths.clear();
    m_fileIdentities.clear();
    return changes;
  }

  Maybe<String> newMetaFile;
  JsonObject newMetadata;
  FileIdentity newMetaId;
  try {
    readMetadataFromDisk(newMetaFile, newMetadata, newMetaId);
  } catch (AssetSourceException const&) {
    // Keep previous metadata if file is temporarily mid-write.
    newMetaFile = m_metadataFile;
    newMetadata = m_metadata;
    newMetaId = m_metadataIdentity;
  }
  if (newMetaFile != m_metadataFile || newMetaId != m_metadataIdentity || newMetadata != m_metadata) {
    changes.metadataChanged = true;
    m_metadataFile = std::move(newMetaFile);
    m_metadataIdentity = newMetaId;
    m_metadata = std::move(newMetadata);
  }

  StringList newPaths;
  StringMap<FileIdentity> newIdentities;
  scanAll("/", newPaths, &newIdentities);
  newPaths.sort();

  for (auto const& pair : newIdentities) {
    auto oldIt = m_fileIdentities.find(pair.first);
    if (oldIt == m_fileIdentities.end())
      changes.addedPaths.append(pair.first);
    else if (oldIt->second != pair.second)
      changes.modifiedPaths.append(pair.first);
  }
  for (auto const& pair : m_fileIdentities) {
    if (!newIdentities.contains(pair.first))
      changes.removedPaths.append(pair.first);
  }

  m_assetPaths = std::move(newPaths);
  m_fileIdentities = std::move(newIdentities);
  return changes;
}

bool DirectoryAssetSource::releasesFileHandles() const {
  return m_releaseFileHandles;
}

void DirectoryAssetSource::scanAll(String const& assetDirectory, StringList& output, StringMap<FileIdentity>* identities) const {
  auto shouldIgnore = [this](String const& assetPath) {
    for (auto const& pattern : m_ignorePatterns) {
      if (assetPath.regexMatch(pattern, false, false))
        return true;
    }
    return false;
  };

  // path must be passed in including the trailing '/'
  String fsDirectory = toFilesystem(assetDirectory);
  List<pair<String, bool>> entries;
  try {
    entries = File::dirList(fsDirectory);
  } catch (IOException const&) {
    // Directory disappeared mid-scan; skip cleanly.
    return;
  }

  for (auto const& entry : entries) {
    String assetPath = assetDirectory + entry.first;
    if (entry.second) {
      scanAll(assetPath + "/", output, identities);
    } else if (!shouldIgnore(assetPath)) {
      String fsPath = toFilesystem(assetPath);
      FileIdentity id = File::fileIdentity(fsPath);
      if (!id.exists || id.isDirectory || id.deletePending)
        continue;
      if (identities)
        (*identities)[assetPath] = id;
      output.append(std::move(assetPath));
    }
  }
}

}
