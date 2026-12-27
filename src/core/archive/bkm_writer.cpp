#include "archive_factory.h"
#include "bkm_format.h"
#include "stream/file_stream.h"
#include "core/common/path_validator.h"
#include "core/codec/crypto/checksum.h"
#include "core/task/progress.h"

namespace bm {
using namespace bkm;

class BkmArchiveWriter final : public ArchiveWriter {
public:
    BkmArchiveWriter(FileHandle file, std::string path)
        : output(std::move(file)), name(std::move(path)), sink(output, name) {
        auto placeholder = BkmFormat::writeHeader(header);
        sink.write(placeholder.data(), placeholder.size());
    }

    void writeEntry(const ArchiveEntry& entry, IByteSource* source,
                    const CancelToken& cancel) override {
        ensureActive();
        try {
            cancel.check();
            paths.insert(entry.path, entry.type == EntryType::DIRECTORY);
            bool link = entry.type == EntryType::SYMLINK || entry.type == EntryType::HARDLINK;
            if ((entry.type == EntryType::REGULAR) != bool(source) ||
                link != entry.linkTarget.has_value() ||
                (!source && entry.dataLen != (link ? entry.linkTarget->size() : 0))) {
                throw Error(ErrorCode::INVALID_ARG, "条目数据源与类型不符", entry.path);
            }
            uint32_t crc = 0;
            if (source) {
                crc = consume(*source, entry, cancel, false);
                source->rewind();
            } else if (link) {
                auto& target = *entry.linkTarget;
                if (entry.type == EntryType::HARDLINK) {
                    PathValidator::validateRelativePath(target);
                } else {
                    PathValidator::decode(target);
                }
                crc = Crc32::compute(target.data(), target.size());
            }
            cancel.check();
            auto bytes = BkmFormat::writeEntryHeader(entry, crc);
            append(bytes.data(), bytes.size());
            if (source && crc != consume(*source, entry, cancel, true)) {
                throw Error(ErrorCode::INTEGRITY, "两遍读取内容不一致", entry.path);
            }
            if (link) {
                append(entry.linkTarget->data(), entry.linkTarget->size());
            }
            ++header.entryCount;
        } catch (...) {
            abort();
            throw;
        }
    }

    void finish(const CancelToken& cancel) override {
        ensureActive();
        try {
            cancel.check();
            header.payloadHash = hasher.final();
            header.storedSize = header.plaintextSize;
            auto bytes = BkmFormat::writeHeader(header);
            sink.flush();
            FileByteSource(output, name).rewind();
            sink.write(bytes.data(), bytes.size());
            sink.flush();
            output.reset();
            cancel.check();
        } catch (...) {
            abort();
            throw;
        }
    }

    void abort() noexcept override { output.reset(); }

private:
    void ensureActive() const {
        if (!output) throw Error(ErrorCode::INVALID_ARG, "归档写入已结束", name);
    }

    void append(const void* data, size_t size) {
        if (size > UINT64_MAX - header.plaintextSize) {
            throw Error(ErrorCode::IO, "归档长度溢出", name);
        }
        sink.write(data, size);
        hasher.update(data, size);
        header.plaintextSize += size;
    }

    uint32_t consume(IByteSource& source, const ArchiveEntry& entry,
                     const CancelToken& cancel, bool copy) {
        uint64_t left = entry.dataLen;
        uint32_t crc = 0;
        for (;;) {
            cancel.check();
            size_t n = source.read(buffer.data(), buffer.size());
            cancel.check();
            if (n > buffer.size() || n > left || (!n && left)) {
                throw Error(ErrorCode::INTEGRITY, "源文件长度发生变化", entry.path);
            }
            if (!n) return crc;
            crc = Crc32::compute(buffer.data(), n, crc);
            if (copy) append(buffer.data(), n);
            left -= n;
        }
    }

    FileHandle output;
    std::string name;
    FileByteSink sink;
    ArchiveHeader header;
    PathValidator paths;
    Sha256Hasher hasher;
    std::vector<char> buffer = std::vector<char>(65536);
};

std::unique_ptr<ArchiveWriter> ArchiveFactory::createWriter(FileHandle file,
        const ArchiveOptions& options, std::string path) const {
    if (options.compression != CompressionAlgo::NONE || options.cipher != CipherAlgo::NONE) {
        throw Error(ErrorCode::UNSUPPORTED, "暂不支持压缩或加密", path);
    }
    return std::make_unique<BkmArchiveWriter>(std::move(file), std::move(path));
}

} // namespace bm
