#pragma once
#include "media-runtime.hpp"
#include "resolver.hpp"
#include <QStringList>

// Keep queued-item metadata on the same selected JS engine as foreground
// playback and playlist imports. The provider registry still scopes extraction.
inline QStringList metadataExtractorArguments(const MediaRuntime &engine,
                                               const QString &canonicalUrl) {
  return {"--ignore-config", "--no-playlist", "--skip-download",
          "--no-warnings", "--no-progress", "--socket-timeout", "8",
          "--retries", "0", "--no-js-runtimes", "--js-runtimes",
          engine.engine + ":" + engine.js, "--use-extractors",
          providerExtractor(canonicalUrl), "-J", "--", canonicalUrl};
}
