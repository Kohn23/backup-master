#pragma once

#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>

namespace backup::crypto {

bool is_encrypted(const std::filesystem::path& archive);
std::unique_ptr<std::istream> open_input(const std::filesystem::path& archive,
                                         const std::string& password);

class EncryptedOutput {
public:
    EncryptedOutput(const std::filesystem::path& archive,
                    const std::string& password);
    ~EncryptedOutput();
    EncryptedOutput(const EncryptedOutput&) = delete;
    EncryptedOutput& operator=(const EncryptedOutput&) = delete;
    std::ostream& stream();
    void finish();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace backup::crypto
