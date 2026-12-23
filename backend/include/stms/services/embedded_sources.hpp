#pragma once

#include <string>
#include <utility>
#include <vector>

namespace stms::services::embedded {

// Curated source files embedded at build time by cmake/EmbedSources.cmake.
// Entries are (backend-relative path, file content) pairs. Nothing outside
// this allow-list is ever read or served by the source endpoints.
const std::vector<std::pair<std::string, std::string>>& files();

}  // namespace stms::services::embedded
