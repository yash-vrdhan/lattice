#pragma once

#include <filesystem>
#include <string>

namespace lattice_test {

// A unique path inside the system temp dir; removed on construction and destruction.
class TempFile {
public:
    explicit TempFile(const std::string& name)
        : path_(std::filesystem::temp_directory_path() / ("lattice_test_" + name)) {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    std::string str() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

}  // namespace lattice_test
