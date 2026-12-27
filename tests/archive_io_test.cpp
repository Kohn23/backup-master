#include "file_fixture.h"
#include "core/archive/archive_factory.h"
#include "core/archive/stream/file_stream.h"
#include "core/codec/crypto/checksum.h"
#include "core/task/progress.h"

namespace bm::test {
namespace {

// 用 Python struct 小端打包，zlib.crc32 和 hashlib.sha256 独立生成，文件 x 内容 abc。
std::string sample() {
    std::string hex =
        "424b4d4101000000000000000000000001000000000000002200000000000000"
        "2200000000000000000000000000000000000000000000000000000000000000"
        "000000000000000000000000000000008551d0dbddcc8144308fbeead8ff8987"
        "7f5e70b10786fff3fe324119504b380683d31b1d000000000000000000000000"
        "01000100000003000000000000000000000000000000c2412435780ab5d978616263";
    std::string bytes;
    for (size_t i = 0; i < hex.size(); i += 2) {
        bytes += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
    }
    return bytes;
}

void seal(std::string& bytes) {
    auto crc = Crc32::compute(bytes.data(), 112);
    std::memcpy(bytes.data() + 112, &crc, 4);
}

class ChangingSource : public IByteSource {
public:
    bool second{}, done{};
    size_t read(void* data, size_t) override {
        if (done) return 0;
        done = true;
        *static_cast<char*>(data) = second ? 'b' : 'a';
        return 1;
    }
    void rewind() override {
        second = true;
        done = false;
    }
};

class ArchiveIO : public FileFixture {
protected:
    ArchiveFactory factory;
    ProgressReporter progress;
    CancelToken cancel;
};

TEST_F(ArchiveIO, V2StreamingAndRewind) {
    auto path = root + "/out";
    put(root + "/in", std::string(140000, 'x'));
    auto input = fs.openRead(root + "/in");
    FileByteSource source(input, "in");
    auto writer = factory.createWriter(fs.createWrite(path));
    ArchiveEntry e;
    e.path = "a";
    e.dataLen = 140000;
    writer->writeEntry(e, &source, cancel);
    e.type = EntryType::HARDLINK;
    e.path = "b";
    e.linkTarget = "a";
    e.dataLen = 1;
    writer->writeEntry(e, nullptr, cancel);
    writer->finish(cancel);
    EXPECT_THROW(writer->finish(cancel), Error);
    auto file = fs.openRead(path);
    auto reader = factory.createReader(file);
    EXPECT_EQ(reader->info().version, 2);
    ASSERT_EQ(reader->nextEntry()->path, "a");
    char c{};
    ASSERT_EQ(reader->readEntryData(&c, 1), 1u);
    EXPECT_EQ(c, 'x');
    EXPECT_EQ(reader->nextEntry()->linkTarget, "a");
    EXPECT_FALSE(reader->nextEntry());
    reader->finish();
    reader = factory.createReader(file);
    uint64_t calls = 0;
    auto result = reader->scan(progress, cancel, [&](const auto&, auto i) { EXPECT_EQ(i, calls++); });
    EXPECT_EQ(calls, 2u);
    EXPECT_EQ(result.plaintextSize, 140063u);
}

TEST_F(ArchiveIO, RejectChangedSourceAndCancellation) {
    ChangingSource source;
    ArchiveEntry e;
    e.path = "a";
    e.dataLen = 1;
    auto writer = factory.createWriter(fs.createWrite(root + "/out"));
    EXPECT_THROW(writer->writeEntry(e, &source, cancel), Error);
    EXPECT_THROW(writer->finish(cancel), Error);
    writer->abort();
    writer->abort();
    fs.remove(root + "/out");
    writer = factory.createWriter(fs.createWrite(root + "/out"));
    cancel.request();
    EXPECT_THROW(writer->finish(cancel), Error);
    fs.remove(root + "/out");
}

TEST_F(ArchiveIO, IndependentV1AndScanCancellation) {
    auto path = root + "/in";
    put(path, sample());
    auto file = fs.openRead(path);
    auto reader = factory.createReader(file);
    EXPECT_EQ(reader->info().version, 1);
    EXPECT_EQ(reader->nextEntry()->path, "x");
    char data[4]{};
    EXPECT_EQ(reader->readEntryData(data, 4), 3u);
    EXPECT_STREQ(data, "abc");
    reader->finish();
    reader = factory.createReader(file);
    EXPECT_THROW(reader->scan(progress, cancel, [&](const auto&, auto) { cancel.request(); }), Error);
    EXPECT_THROW(reader->nextEntry(), Error);
    reader = factory.createReader(file);
    EXPECT_THROW(reader->finish(), Error);
}

TEST_F(ArchiveIO, DamageAndCallbackOrdering) {
    auto path = root + "/in";
    auto verify = [&](std::string bytes, ErrorCode expected, int calls = 0) {
        put(path, bytes);
        int seen = 0;
        try {
            auto file = fs.openRead(path);
            factory.createReader(file)->scan(progress, cancel, [&](const auto&, auto) { ++seen; });
            FAIL() << "accepted corrupt archive";
        } catch (const Error& error) {
            EXPECT_EQ(error.code(), expected);
        }
        EXPECT_EQ(seen, calls);
    };
    verify(sample().substr(0, 127), ErrorCode::FORMAT);
    verify(sample().substr(0, 161), ErrorCode::FORMAT);
    verify(sample() + "!", ErrorCode::FORMAT);
    for (int offset : {9, 16, 80, 158, 161}) {
        auto b = sample();
        b[offset] ^= 1;
        seal(b);
        verify(b, offset == 80 || offset == 161 ? ErrorCode::INTEGRITY : ErrorCode::FORMAT,
               offset == 80 ? 1 : 0);
    }
}

} // namespace
} // namespace bm
