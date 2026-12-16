#ifndef STAR_LOCALIZATION_HPP
#define STAR_LOCALIZATION_HPP

#include "StarAssets.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"

namespace Star {

namespace Localization {

inline char const* const ConfigPath = "/interface/xsb/localization.config";

// Safely retrieves a localized string from /interface/xsb/localization.config using a dot-path query,
// falling back to `fallback` if the config is missing, malformed, or the key is absent/non-string.
inline String getString(AssetsConstPtr const& assets, String const& keyPath, String const& fallback) {
  if (!assets)
    return fallback;
  try {
    Maybe<String> localized;
    if (assets->assetExists(ConfigPath)) {
      if (auto val = assets->json(ConfigPath).optQuery(keyPath); val && val->isType(Json::Type::String))
        localized = val->toString();
    }
    return localized ? *localized : fallback;
  } catch (std::exception const& e) {
    Logger::error("[xSB] Error occurred while loading localisation string '{}', using fallback: {}",
        keyPath, outputException(e, true));
    return fallback;
  }
}

inline String getString(String const& keyPath, String const& fallback) {
  if (auto root = Root::singletonPtr()) {
    try {
      if (auto assets = root->assets())
        return getString(assets, keyPath, fallback);
    } catch (std::exception const& e) {
      Logger::error("[xSB] Error occurred while loading localisation string '{}', using fallback: {}",
          keyPath, outputException(e, true));
    }
  }
  return fallback;
}

// Safely retrieves a localized template string and expands Starbound <tag> placeholders.
inline String format(
    AssetsConstPtr const& assets, String const& keyPath, String const& fallbackTemplate, StringMap<String> const& tags) {
  return getString(assets, keyPath, fallbackTemplate).replaceTags(tags);
}

inline String format(String const& keyPath, String const& fallbackTemplate, StringMap<String> const& tags) {
  return getString(keyPath, fallbackTemplate).replaceTags(tags);
}

} // namespace Localization

} // namespace Star

#endif
