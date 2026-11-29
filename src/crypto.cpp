#include "crypto.hpp"

#include "archive_internal.hpp"

#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <istream>
#include <ostream>
#include <streambuf>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif

namespace backup::crypto {
namespace {

constexpr std::array<char, 8> kMagic{'B', 'K', 'M', 'E', 'N', 'C', '0', '1'};
#ifdef _WIN32
constexpr std::uint32_t kVersion = 5;
constexpr std::uint32_t kIterations = 600000;
constexpr std::uint32_t kChunkSize = 65536;
constexpr std::size_t kHeaderSize = 40;
constexpr std::size_t kTagSize = 16;

template <typename UInt>
void append_le(std::vector<std::uint8_t>& bytes, UInt value) {
    for (std::size_t index = 0; index < sizeof(UInt); ++index) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (index * 8U)));
    }
}

std::uint32_t read_u32(std::istream& input) {
    std::array<unsigned char, 4> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), 4);
    if (!input) internal::fail("truncated encrypted archive");
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8U) |
           (static_cast<std::uint32_t>(bytes[2]) << 16U) |
           (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

void require_success(NTSTATUS status, const char* operation) {
    if (status < 0) internal::fail(std::string("CNG ") + operation + " failed");
}

class Cipher {
public:
    Cipher(const std::string& password, const std::vector<std::uint8_t>& salt)
        : key_bytes_(32) {
        if (password.empty() || password.size() > 4096)
            internal::fail("password length must be between 1 and 4096 bytes");
        try {
        require_success(BCryptOpenAlgorithmProvider(&hash_, BCRYPT_SHA256_ALGORITHM,
                                                    nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG),
                        "open HMAC");
        require_success(BCryptDeriveKeyPBKDF2(
                            hash_, reinterpret_cast<PUCHAR>(
                                       const_cast<char*>(password.data())),
                            static_cast<ULONG>(password.size()),
                            const_cast<PUCHAR>(salt.data()),
                            static_cast<ULONG>(salt.size()), kIterations,
                            key_bytes_.data(), static_cast<ULONG>(key_bytes_.size()), 0),
                        "derive key");
        require_success(BCryptOpenAlgorithmProvider(&aes_, BCRYPT_AES_ALGORITHM,
                                                    nullptr, 0), "open AES");
        require_success(BCryptSetProperty(
                            aes_, BCRYPT_CHAINING_MODE,
                            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                            static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0),
                        "set GCM mode");
        require_success(BCryptGenerateSymmetricKey(
                            aes_, &key_, nullptr, 0, key_bytes_.data(),
                            static_cast<ULONG>(key_bytes_.size()), 0), "generate AES key");
        } catch (...) {
            close();
            throw;
        }
    }

    ~Cipher() { close(); }

    void close() noexcept {
        if (key_) BCryptDestroyKey(key_);
        if (aes_) BCryptCloseAlgorithmProvider(aes_, 0);
        if (hash_) BCryptCloseAlgorithmProvider(hash_, 0);
        if (!key_bytes_.empty()) SecureZeroMemory(key_bytes_.data(), key_bytes_.size());
        key_ = nullptr;
        aes_ = nullptr;
        hash_ = nullptr;
    }

    void transform(bool encrypt, const std::vector<std::uint8_t>& header,
                   std::uint64_t index, bool final, std::vector<std::uint8_t>& data,
                   std::array<std::uint8_t, kTagSize>& tag) {
        std::array<std::uint8_t, 12> nonce{};
        std::copy(header.begin() + 32, header.begin() + 36, nonce.begin());
        for (unsigned offset = 0; offset < 8; ++offset) {
            nonce[4 + offset] = static_cast<std::uint8_t>(index >> (offset * 8U));
        }
        std::vector<std::uint8_t> aad = header;
        append_le(aad, index);
        append_le(aad, static_cast<std::uint32_t>(data.size()));
        aad.push_back(final ? 1 : 0);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = nonce.data();
        info.cbNonce = static_cast<ULONG>(nonce.size());
        info.pbAuthData = aad.data();
        info.cbAuthData = static_cast<ULONG>(aad.size());
        info.pbTag = tag.data();
        info.cbTag = static_cast<ULONG>(tag.size());
        std::vector<std::uint8_t> transformed(data.size());
        ULONG written = 0;
        auto* source = data.empty() ? nullptr : data.data();
        auto* destination = transformed.empty() ? nullptr : transformed.data();
        const auto status = encrypt
            ? BCryptEncrypt(key_, source, static_cast<ULONG>(data.size()), &info,
                            nullptr, 0, destination, static_cast<ULONG>(transformed.size()),
                            &written, 0)
            : BCryptDecrypt(key_, source, static_cast<ULONG>(data.size()), &info,
                            nullptr, 0, destination, static_cast<ULONG>(transformed.size()),
                            &written, 0);
        if (status < 0 || written != data.size())
            internal::fail(encrypt ? "cannot encrypt archive record" :
                                     "archive password or authentication failed");
        data.swap(transformed);
    }

private:
    BCRYPT_ALG_HANDLE hash_{};
    BCRYPT_ALG_HANDLE aes_{};
    BCRYPT_KEY_HANDLE key_{};
    std::vector<std::uint8_t> key_bytes_;
};

void random_bytes(std::uint8_t* bytes, std::size_t size) {
    require_success(BCryptGenRandom(nullptr, bytes, static_cast<ULONG>(size),
                                    BCRYPT_USE_SYSTEM_PREFERRED_RNG),
                    "generate random bytes");
}

std::vector<std::uint8_t> make_header() {
    std::vector<std::uint8_t> header(kMagic.begin(), kMagic.end());
    append_le(header, kVersion);
    append_le(header, kIterations);
    std::array<std::uint8_t, 20> random{};
    random_bytes(random.data(), random.size());
    header.insert(header.end(), random.begin(), random.end());
    append_le(header, kChunkSize);
    return header;
}

std::vector<std::uint8_t> read_header(std::istream& input) {
    std::vector<std::uint8_t> header(kHeaderSize);
    input.read(reinterpret_cast<char*>(header.data()),
               static_cast<std::streamsize>(header.size()));
    if (!input || !std::equal(kMagic.begin(), kMagic.end(), header.begin()))
        internal::fail("invalid encrypted archive header");
    const auto field = [&](std::size_t offset) {
        return static_cast<std::uint32_t>(header[offset]) |
               (static_cast<std::uint32_t>(header[offset + 1]) << 8U) |
               (static_cast<std::uint32_t>(header[offset + 2]) << 16U) |
               (static_cast<std::uint32_t>(header[offset + 3]) << 24U);
    };
    if (field(8) != kVersion || field(12) != kIterations ||
        field(36) != kChunkSize)
        internal::fail("unsupported encrypted archive parameters");
    return header;
}

class EncryptBuffer : public std::streambuf {
public:
    EncryptBuffer(std::ofstream& file, const std::string& password)
        : file_(file), header_(make_header()),
          cipher_(password, {header_.begin() + 16, header_.begin() + 32}) {
        file_.write(reinterpret_cast<const char*>(header_.data()),
                    static_cast<std::streamsize>(header_.size()));
        if (!file_) internal::fail("cannot write encrypted archive header");
    }

    void finish() {
        if (finished_) return;
        flush_record(false);
        flush_record(true);
        file_.flush();
        if (!file_) internal::fail("cannot finalize encrypted archive");
        finished_ = true;
    }

protected:
    std::streamsize xsputn(const char* data, std::streamsize count) override {
        std::streamsize written = 0;
        while (written < count) {
            const auto size = std::min<std::size_t>(
                static_cast<std::size_t>(count - written),
                kChunkSize - buffer_.size());
            buffer_.insert(buffer_.end(), data + written, data + written + size);
            written += static_cast<std::streamsize>(size);
            if (buffer_.size() == kChunkSize) flush_record(false);
        }
        return written;
    }

    int overflow(int value) override {
        if (value == traits_type::eof()) return traits_type::not_eof(value);
        const char byte = static_cast<char>(value);
        return xsputn(&byte, 1) == 1 ? value : traits_type::eof();
    }

private:
    void flush_record(bool final) {
        if (buffer_.empty() && !final) return;
        if (index_ == UINT64_MAX) internal::fail("too many encrypted records");
        std::array<std::uint8_t, kTagSize> tag{};
        cipher_.transform(true, header_, index_++, final, buffer_, tag);
        std::vector<std::uint8_t> length;
        append_le(length, static_cast<std::uint32_t>(buffer_.size()));
        file_.write(reinterpret_cast<const char*>(length.data()), 4);
        file_.write(reinterpret_cast<const char*>(buffer_.data()),
                    static_cast<std::streamsize>(buffer_.size()));
        file_.write(reinterpret_cast<const char*>(tag.data()),
                    static_cast<std::streamsize>(tag.size()));
        if (!file_) internal::fail("cannot write encrypted archive record");
        buffer_.clear();
    }

    std::ofstream& file_;
    std::vector<std::uint8_t> header_;
    Cipher cipher_;
    std::vector<std::uint8_t> buffer_;
    std::uint64_t index_{};
    bool finished_{};
};

class DecryptBuffer : public std::streambuf {
public:
    DecryptBuffer(std::ifstream& file, const std::string& password)
        : file_(file), header_(read_header(file)),
          cipher_(password, {header_.begin() + 16, header_.begin() + 32}) {}

protected:
    int underflow() override {
        if (gptr() && gptr() < egptr()) return traits_type::to_int_type(*gptr());
        if (finished_) return traits_type::eof();
        const auto length = read_u32(file_);
        if (length > kChunkSize || index_ == UINT64_MAX)
            internal::fail("invalid encrypted record length");
        buffer_.resize(length);
        if (length) file_.read(reinterpret_cast<char*>(buffer_.data()), length);
        std::array<std::uint8_t, kTagSize> tag{};
        file_.read(reinterpret_cast<char*>(tag.data()),
                   static_cast<std::streamsize>(tag.size()));
        if (!file_) internal::fail("truncated encrypted record");
        cipher_.transform(false, header_, index_++, length == 0, buffer_, tag);
        if (length == 0) {
            finished_ = true;
            if (file_.peek() != std::char_traits<char>::eof())
                internal::fail("encrypted archive has trailing data");
            return traits_type::eof();
        }
        setg(reinterpret_cast<char*>(buffer_.data()),
             reinterpret_cast<char*>(buffer_.data()),
             reinterpret_cast<char*>(buffer_.data() + buffer_.size()));
        return traits_type::to_int_type(*gptr());
    }

private:
    std::ifstream& file_;
    std::vector<std::uint8_t> header_;
    Cipher cipher_;
    std::vector<std::uint8_t> buffer_;
    std::uint64_t index_{};
    bool finished_{};
};

class DecryptInput : public std::istream {
public:
    DecryptInput(const std::filesystem::path& path, const std::string& password)
        : std::istream(nullptr), file_(path, std::ios::binary),
          buffer_(file_, password) {
        if (!file_) internal::fail("cannot open encrypted archive");
        rdbuf(&buffer_);
        exceptions(std::ios::badbit);
    }

private:
    std::ifstream file_;
    DecryptBuffer buffer_;
};

#endif

}  // namespace

bool is_encrypted(const std::filesystem::path& archive) {
    std::ifstream input(archive, std::ios::binary);
    if (!input) internal::fail("cannot open archive: " + internal::portable_path(archive));
    std::array<char, 8> magic{};
    input.read(magic.data(), static_cast<std::streamsize>(magic.size()));
    return input.gcount() == static_cast<std::streamsize>(magic.size()) &&
           magic == kMagic;
}

std::unique_ptr<std::istream> open_input(const std::filesystem::path& archive,
                                         const std::string& password) {
    if (!is_encrypted(archive)) {
        auto input = std::make_unique<std::ifstream>(archive, std::ios::binary);
        if (!*input) internal::fail("cannot open archive");
        return input;
    }
    if (password.empty()) internal::fail("encrypted archive requires a password");
#ifdef _WIN32
    return std::make_unique<DecryptInput>(archive, password);
#else
    internal::fail("encrypted archives are not supported on this platform");
#endif
}

class EncryptedOutput::Impl {
public:
#ifdef _WIN32
    Impl(const std::filesystem::path& path, const std::string& password)
        : file(path, std::ios::binary | std::ios::trunc),
          buffer(file, password), output(&buffer) {
        if (!file) internal::fail("cannot create encrypted archive");
    }
    std::ofstream file;
    EncryptBuffer buffer;
    std::ostream output;
#else
    Impl(const std::filesystem::path&, const std::string&) {
        internal::fail("encryption is not supported on this platform");
    }
#endif
};

EncryptedOutput::EncryptedOutput(const std::filesystem::path& archive,
                                 const std::string& password)
    : impl_(std::make_unique<Impl>(archive, password)) {}
EncryptedOutput::~EncryptedOutput() = default;
std::ostream& EncryptedOutput::stream() {
#ifdef _WIN32
    return impl_->output;
#else
    internal::fail("encryption is not supported on this platform");
#endif
}
void EncryptedOutput::finish() {
#ifdef _WIN32
    if (!impl_->output) internal::fail("cannot write encrypted archive data");
    impl_->buffer.finish();
    impl_->file.close();
    if (!impl_->file) internal::fail("cannot finalize encrypted archive");
#else
    internal::fail("encryption is not supported on this platform");
#endif
}

}  // namespace backup::crypto
