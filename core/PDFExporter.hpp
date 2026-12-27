#pragma once
#include "DocumentBase.hpp"
#include <filesystem>

namespace bos::core {
class PDFExporter {
public:
    static bool export_pdfa(const DocumentBase& doc, const std::filesystem::path& output_path);
};
} // namespace bos::core
