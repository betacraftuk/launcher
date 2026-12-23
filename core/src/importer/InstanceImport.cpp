#include "InstanceImport.hpp"

#include "PrismImport.hpp"

namespace core {
bool InstanceImport::canImport(const std::string &file) {
    return PrismImport::canImport(file);
}

ImportResult InstanceImport::importFiles(const std::string &file) {
    if (PrismImport::canImport(file)) {
        return PrismImport::importFiles(file);
    }

    ImportResult result;
    result.error = ImportResult::UNSUPPORTED_FORMAT;
    return result;
}
} // namespace core
