#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace stms::services {

// Read-only catalogue of curated C++ source files embedded in the binary.
// Used by the Code Explorer and by the ADS Lab code panel.
class SourceService {
public:
    struct Annotation {
        std::string find;  // text to locate so line numbers never drift
        std::string note;
    };

    struct CuratedFile {
        std::string id;  // backend-relative path, e.g. include/stms/ads/window.hpp
        std::string title;
        std::string summary;
        std::string category;  // "ADS", "Engine integration", "Strategy"
        int module_number = 0;  // primary ADS module (0 = engine / integration)
        std::vector<int> modules;
        std::vector<Annotation> annotations;
    };

    SourceService();

    nlohmann::json list_files() const;
    nlohmann::json get_file(const std::string& id) const;
    // Returns source metadata + full curated code for an algorithm's symbol.
    nlohmann::json source_for_algorithm(const std::string& algorithm, const std::string& source_id,
                                        const std::string& symbol) const;

    bool has_file(const std::string& id) const;
    const CuratedFile* find_file(const std::string& id) const;
    std::string content(const std::string& id) const;

    // 1-based line number of the first line containing `needle`, or 0.
    static int find_line(const std::string& code, const std::string& needle);

private:
    nlohmann::json file_json(const CuratedFile& file, bool include_code) const;
    std::vector<CuratedFile> files_;
};

// Stable name for source-related lookups in error messages.
constexpr const char* kSourceCatalogName = "curated source catalogue";

}  // namespace stms::services
