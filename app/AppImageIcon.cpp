#include "AppImageIcon.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QVector>

#include <algorithm>
#include <limits>

#ifdef DOCKDOCK_HAVE_QTSVG
#include <QSvgRenderer>
#endif
#ifdef DOCKDOCK_HAVE_ZLIB
#include <zlib.h>
#endif
#ifdef DOCKDOCK_HAVE_ZSTD
#include <zstd.h>
#endif
#ifdef DOCKDOCK_HAVE_LZMA
#include <lzma.h>
#endif
#ifdef DOCKDOCK_HAVE_LZ4
#include <lz4.h>
#endif

namespace
{

constexpr int kMaxIconBytes = 4 * 1024 * 1024;
constexpr int kMaxDirectoryBytes = 4 * 1024 * 1024;
constexpr int kMetadataBlockSize = 8192;
constexpr int kMaxSymlinkDepth = 8;
constexpr int kMaxPathSteps = 256;
constexpr int kMaxBlockSize = 1024 * 1024;
constexpr quint64 kInvalidOffset = ~quint64(0);

quint16 readLe16(const uchar *p)
{
    return quint16(p[0]) | (quint16(p[1]) << 8);
}

quint32 readLe32(const uchar *p)
{
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16)
        | (quint32(p[3]) << 24);
}

quint64 readLe64(const uchar *p)
{
    return quint64(readLe32(p)) | (quint64(readLe32(p + 4)) << 32);
}

quint16 readBe16(const uchar *p)
{
    return (quint16(p[0]) << 8) | quint16(p[1]);
}

quint32 readBe32(const uchar *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8)
        | quint32(p[3]);
}

quint64 readBe64(const uchar *p)
{
    return (quint64(readBe32(p)) << 32) | quint64(readBe32(p + 4));
}

bool isPowerOfTwo(quint32 value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

bool readExact(QFile &file, quint64 offset, quint64 length, QByteArray &out)
{
    if (length > quint64(std::numeric_limits<int>::max())) {
        return false;
    }
    if (offset > quint64(file.size()) || length > quint64(file.size()) - offset) {
        return false;
    }
    if (!file.seek(qint64(offset))) {
        return false;
    }
    out = file.read(qint64(length));
    return quint64(out.size()) == length;
}

struct SquashCompression {
    enum Method {
        Gzip = 1,
        Lzma = 2,
        Lzo = 3,
        Xz = 4,
        Lz4 = 5,
        Zstd = 6,
    };
};

bool decompressBlock(quint16 method, const QByteArray &input, int maxOutput, QByteArray &output)
{
    output.clear();
    if (maxOutput <= 0 || input.isEmpty()) {
        return false;
    }

    switch (method) {
    case SquashCompression::Gzip: {
#ifdef DOCKDOCK_HAVE_ZLIB
        QByteArray buffer(maxOutput, Qt::Uninitialized);
        uLongf size = uLongf(buffer.size());
        const int rc = uncompress(reinterpret_cast<Bytef *>(buffer.data()), &size,
                                  reinterpret_cast<const Bytef *>(input.constData()),
                                  uLong(input.size()));
        if (rc != Z_OK || size > quint64(maxOutput)) {
            return false;
        }
        buffer.truncate(int(size));
        output = buffer;
        return true;
#else
        return false;
#endif
    }
    case SquashCompression::Zstd: {
#ifdef DOCKDOCK_HAVE_ZSTD
        QByteArray buffer(maxOutput, Qt::Uninitialized);
        const size_t written = ZSTD_decompress(buffer.data(), size_t(buffer.size()),
                                              input.constData(), size_t(input.size()));
        if (ZSTD_isError(written) || written > size_t(maxOutput)) {
            return false;
        }
        buffer.truncate(int(written));
        output = buffer;
        return true;
#else
        return false;
#endif
    }
    case SquashCompression::Lz4: {
#ifdef DOCKDOCK_HAVE_LZ4
        QByteArray buffer(maxOutput, Qt::Uninitialized);
        const int written = LZ4_decompress_safe(input.constData(), buffer.data(),
                                                input.size(), maxOutput);
        if (written < 0 || written > maxOutput) {
            return false;
        }
        buffer.truncate(written);
        output = buffer;
        return true;
#else
        return false;
#endif
    }
    case SquashCompression::Lzma:
    case SquashCompression::Xz: {
#ifdef DOCKDOCK_HAVE_LZMA
        QByteArray buffer(maxOutput, Qt::Uninitialized);
        lzma_stream strm = LZMA_STREAM_INIT;
        lzma_ret rc = lzma_auto_decoder(&strm, 64ULL * 1024 * 1024, 0);
        if (rc != LZMA_OK) {
            return false;
        }
        strm.next_in = reinterpret_cast<const uint8_t *>(input.constData());
        strm.avail_in = size_t(input.size());
        strm.next_out = reinterpret_cast<uint8_t *>(buffer.data());
        strm.avail_out = size_t(buffer.size());
        rc = lzma_code(&strm, LZMA_FINISH);
        const size_t written = buffer.size() - strm.avail_out;
        lzma_end(&strm);
        if (rc != LZMA_STREAM_END || written > size_t(maxOutput)) {
            return false;
        }
        buffer.truncate(int(written));
        output = buffer;
        return true;
#else
        return false;
#endif
    }
    default:
        return false;
    }
}

struct ElfInfo {
    bool valid = false;
    quint64 end = 0;
};

ElfInfo parseElfInfo(QFile &file, quint64 fileSize)
{
    ElfInfo result;
    if (fileSize < 16) {
        return result;
    }

    QByteArray ident;
    if (!readExact(file, 0, 16, ident)) {
        return result;
    }
    const uchar *id = reinterpret_cast<const uchar *>(ident.constData());
    if (id[0] != 0x7f || id[1] != 'E' || id[2] != 'L' || id[3] != 'F') {
        return result;
    }
    const int elfClass = id[4];
    const int elfData = id[5];
    if ((elfClass != 1 && elfClass != 2) || (elfData != 1 && elfData != 2)) {
        return result;
    }
    const bool is64 = elfClass == 2;
    const bool little = elfData == 1;

    const quint64 headerSize = is64 ? 64 : 52;
    if (fileSize < headerSize) {
        return result;
    }
    QByteArray header;
    if (!readExact(file, 0, headerSize, header)) {
        return result;
    }
    const uchar *h = reinterpret_cast<const uchar *>(header.constData());
    auto u16 = [&](int off) { return little ? readLe16(h + off) : readBe16(h + off); };
    auto u32 = [&](int off) { return little ? readLe32(h + off) : readBe32(h + off); };
    auto u64 = [&](int off) { return little ? readLe64(h + off) : readBe64(h + off); };

    const quint64 phoff = is64 ? u64(32) : u32(28);
    const quint64 shoff = is64 ? u64(40) : u32(32);
    const quint16 ehsize = u16(is64 ? 52 : 40);
    const quint16 phentsize = u16(is64 ? 54 : 42);
    const quint16 phnum = u16(is64 ? 56 : 44);
    const quint16 shentsize = u16(is64 ? 58 : 46);
    const quint16 shnum = u16(is64 ? 60 : 48);

    quint64 end = headerSize;
    if (ehsize > end && ehsize <= fileSize) {
        end = ehsize;
    }

    if (phnum > 0) {
        if (phentsize < (is64 ? 56 : 32)) {
            return result;
        }
        const quint64 phSize = quint64(phnum) * quint64(phentsize);
        if (phoff > fileSize || phSize > fileSize - phoff) {
            return result;
        }
        end = std::max(end, phoff + phSize);
    }

    if (shnum > 0) {
        const quint64 minEntry = is64 ? 64 : 40;
        if (shentsize < minEntry) {
            return result;
        }
        const quint64 tableSize = quint64(shnum) * quint64(shentsize);
        if (shoff > fileSize || tableSize > fileSize - shoff) {
            return result;
        }
        end = std::max(end, shoff + tableSize);

        quint64 tablePos = shoff;
        for (int i = 0; i < int(shnum); ++i) {
            QByteArray raw;
            if (!readExact(file, tablePos, shentsize, raw)
                || raw.size() < int(minEntry)) {
                return result;
            }
            const uchar *s = reinterpret_cast<const uchar *>(raw.constData());
            const quint32 type = little ? readLe32(s + 4) : readBe32(s + 4);
            const quint64 offset = is64 ? (little ? readLe64(s + 24) : readBe64(s + 24))
                                        : (little ? quint64(readLe32(s + 16)) : quint64(readBe32(s + 16)));
            const quint64 size = is64 ? (little ? readLe64(s + 32) : readBe64(s + 32))
                                      : (little ? quint64(readLe32(s + 20)) : quint64(readBe32(s + 20)));
            if (type != 8) { // SHT_NOBITS does not occupy file space.
                if (size > 0) {
                    if (offset > fileSize || size > fileSize - offset) {
                        return result;
                    }
                    end = std::max(end, offset + size);
                }
            }
            tablePos += shentsize;
        }
    }

    if (end > fileSize) {
        return result;
    }
    result.valid = true;
    result.end = end;
    return result;
}

bool looksLikeSquashfsSuperblock(QFile &file, quint64 fileSize, quint64 base)
{
    if (base > fileSize || fileSize - base < 96) {
        return false;
    }
    QByteArray raw;
    if (!readExact(file, base, 96, raw)) {
        return false;
    }
    const uchar *p = reinterpret_cast<const uchar *>(raw.constData());
    if (readLe32(p) != 0x73717368) {
        return false;
    }
    const quint32 blockSize = readLe32(p + 12);
    if (!isPowerOfTwo(blockSize) || blockSize < 4096 || blockSize > quint32(kMaxBlockSize)) {
        return false;
    }
    if (readLe16(p + 28) != 4 || readLe16(p + 30) != 0) {
        return false;
    }
    return true;
}

qint64 findSquashfsStart(QFile &file, quint64 fileSize)
{
    const ElfInfo elf = parseElfInfo(file, fileSize);
    if (!elf.valid || elf.end >= fileSize) {
        return -1;
    }

    const quint64 start = elf.end;
    const quint64 chunkSize = 1024 * 1024;
    quint64 pos = start;
    QByteArray overlap;
    while (pos < fileSize) {
        const quint64 remaining = fileSize - pos;
        const quint64 toRead = std::min(chunkSize, remaining);
        QByteArray chunk;
        if (!readExact(file, pos, toRead, chunk)) {
            return -1;
        }
        QByteArray search = overlap + chunk;
        const quint64 searchBase = pos - quint64(overlap.size());
        int from = 0;
        while (true) {
            const int idx = search.indexOf("hsqs", from);
            if (idx < 0) {
                break;
            }
            const quint64 candidate = searchBase + quint64(idx);
            if (candidate >= start && candidate < fileSize
                && looksLikeSquashfsSuperblock(file, fileSize, candidate)) {
                return qint64(candidate);
            }
            from = idx + 1;
        }
        overlap = chunk.right(3);
        pos += toRead;
    }
    return -1;
}

QByteArray parseDesktopIconValue(const QByteArray &data)
{
    bool inDesktopEntry = false;
    const QList<QByteArray> lines = data.split('\n');
    for (QByteArray line : lines) {
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        const QByteArray trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('#')) {
            continue;
        }
        if (trimmed.startsWith('[') && trimmed.endsWith(']')) {
            inDesktopEntry = trimmed == "[Desktop Entry]";
            continue;
        }
        if (!inDesktopEntry) {
            continue;
        }
        const int eq = trimmed.indexOf('=');
        if (eq <= 0) {
            continue;
        }
        const QByteArray key = trimmed.left(eq).trimmed();
        if (key == "Icon") {
            return trimmed.mid(eq + 1).trimmed();
        }
    }
    return {};
}

bool looksLikeSvg(const QByteArray &data)
{
    return data.left(4096).contains("<svg");
}

#ifdef DOCKDOCK_HAVE_QTSVG
QImage renderSvgImage(const QByteArray &data)
{
    QSvgRenderer renderer(data);
    if (!renderer.isValid()) {
        return {};
    }

    QImage image(128, 128, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return {};
    }
    image.fill(Qt::transparent);

    QRectF target(0, 0, 128, 128);
    const QSize defaultSize = renderer.defaultSize();
    if (defaultSize.isValid() && !defaultSize.isEmpty()) {
        const QSize scaled = defaultSize.scaled(128, 128, Qt::KeepAspectRatio);
        target = QRectF((128 - scaled.width()) / 2.0, (128 - scaled.height()) / 2.0,
                        scaled.width(), scaled.height());
    }

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, target);
    painter.end();
    return image;
}
#endif

QImage imageFromIconBytes(const QByteArray &data)
{
    if (data.isEmpty() || data.size() > kMaxIconBytes) {
        return {};
    }

    if (looksLikeSvg(data)) {
#ifdef DOCKDOCK_HAVE_QTSVG
        const QImage svgImage = renderSvgImage(data);
        if (!svgImage.isNull()) {
            return svgImage;
        }
#endif
    }

    QImageReader reader;
    QByteArray buffer = data;
    QBuffer qbuffer(&buffer);
    if (qbuffer.open(QIODevice::ReadOnly)) {
        reader.setDevice(&qbuffer);
        reader.setDecideFormatFromContent(true);
        const QSize declared = reader.size();
        if (declared.isValid()
            && (declared.width() > 2048 || declared.height() > 2048)) {
            return {};
        }
    }

    const QImage image = QImage::fromData(data);
    if (image.isNull() || image.width() <= 0 || image.height() <= 0
        || image.width() > 2048 || image.height() > 2048) {
#ifdef DOCKDOCK_HAVE_QTSVG
        if (!looksLikeSvg(data)) {
            const QImage svgImage = renderSvgImage(data);
            if (!svgImage.isNull()) {
                return svgImage;
            }
        }
#endif
        return {};
    }
    return image;
}

class SquashfsReader
{
public:
    SquashfsReader(QFile &file, quint64 fileSize, quint64 base)
        : m_file(file)
        , m_fileSize(fileSize)
        , m_fsSize(fileSize - base)
        , m_base(base)
    {
    }

    bool open()
    {
        QByteArray raw;
        if (!readRaw(0, 96, raw)) {
            return false;
        }
        const uchar *p = reinterpret_cast<const uchar *>(raw.constData());
        if (readLe32(p) != 0x73717368) {
            return false;
        }
        m_inodeCount = readLe32(p + 4);
        m_blockSize = readLe32(p + 12);
        m_fragmentCount = readLe32(p + 16);
        m_compression = readLe16(p + 20);
        m_blockLog = readLe16(p + 22);
        m_flags = readLe16(p + 24);
        m_major = readLe16(p + 28);
        m_minor = readLe16(p + 30);
        m_rootInode = readLe64(p + 32);
        m_bytesUsed = readLe64(p + 40);
        m_idTableStart = readLe64(p + 48);
        m_xattrIdTableStart = readLe64(p + 56);
        m_inodeTableStart = readLe64(p + 64);
        m_directoryTableStart = readLe64(p + 72);
        m_fragmentTableStart = readLe64(p + 80);
        m_lookupTableStart = readLe64(p + 88);

        if (m_major != 4 || m_minor != 0) {
            return false;
        }
        if (!isPowerOfTwo(m_blockSize) || m_blockSize < 4096
            || m_blockSize > quint32(kMaxBlockSize)) {
            return false;
        }
        if (m_blockLog > 30 || (quint32(1) << m_blockLog) != m_blockSize) {
            return false;
        }
        if (m_bytesUsed < 96 || m_bytesUsed > m_fsSize) {
            return false;
        }
        if (m_inodeTableStart >= m_bytesUsed || m_directoryTableStart >= m_bytesUsed) {
            return false;
        }
        if (m_fragmentCount > 0) {
            if (m_fragmentTableStart == kInvalidOffset
                || m_fragmentTableStart >= m_bytesUsed) {
                return false;
            }
        }
        return true;
    }

    QImage extractIcon()
    {
        Inode root;
        if (!readInode(m_rootInode, root) || !isDirectory(root)) {
            return {};
        }

        QVector<DirEntry> rootEntries;
        if (!listDirectory(root, rootEntries)) {
            return {};
        }

        // 1. .DirIcon (regular file or symlink resolved inside the image root).
        if (findEntry(rootEntries, ".DirIcon")) {
            Inode iconNode;
            if (resolvePath(".DirIcon", iconNode)) {
                QImage image = imageFromInode(iconNode);
                if (!image.isNull()) {
                    return image;
                }
            }
        }

        // 2. Root *.desktop files and their Icon= value.
        QVector<QByteArray> desktopNames;
        for (const DirEntry &entry : rootEntries) {
            if (entry.name.endsWith(".desktop")) {
                desktopNames.append(entry.name);
            }
        }
        std::sort(desktopNames.begin(), desktopNames.end());
        for (const QByteArray &name : desktopNames) {
            Inode desktopNode;
            if (!resolvePath(QString::fromUtf8(name).toUtf8(), desktopNode)) {
                continue;
            }
            if (!isRegular(desktopNode) || desktopNode.fileSize <= 0
                || desktopNode.fileSize > quint64(kMaxIconBytes)) {
                continue;
            }
            QByteArray content;
            if (!readFileData(desktopNode, content)) {
                continue;
            }
            const QByteArray iconValue = parseDesktopIconValue(content);
            if (iconValue.isEmpty()) {
                continue;
            }
            QImage image = loadIconValueFromImage(iconValue, rootEntries);
            if (!image.isNull()) {
                return image;
            }
        }

        // 3. Root .png / .svg files (lexicographic order).
        QVector<QByteArray> imageNames;
        for (const DirEntry &entry : rootEntries) {
            const QByteArray lower = entry.name.toLower();
            if (lower.endsWith(".png") || lower.endsWith(".svg")) {
                imageNames.append(entry.name);
            }
        }
        std::sort(imageNames.begin(), imageNames.end());
        for (const QByteArray &name : imageNames) {
            Inode node;
            if (!resolvePath(QString::fromUtf8(name).toUtf8(), node)) {
                continue;
            }
            QImage image = imageFromInode(node);
            if (!image.isNull()) {
                return image;
            }
        }

        return {};
    }

private:
    struct Inode {
        quint16 type = 0;
        quint64 dirStartBlock = 0;
        quint64 dirOffset = 0;
        quint64 dirSize = 0;
        quint64 startBlock = 0;
        quint64 fileSize = 0;
        quint32 fragment = 0xffffffffu;
        quint32 fragmentOffset = 0;
        QVector<quint32> blockList;
        QByteArray symlinkTarget;
        bool tooLarge = false;
    };

    struct DirEntry {
        QByteArray name;
        quint64 inodeRef = 0;
        quint16 type = 0;
    };

    struct FragmentEntry {
        quint64 startBlock = 0;
        quint32 sizeField = 0;
    };

    static bool isDirectory(const Inode &inode)
    {
        return inode.type == 1 || inode.type == 8;
    }

    static bool isRegular(const Inode &inode)
    {
        return inode.type == 2 || inode.type == 9;
    }

    static bool isSymlink(const Inode &inode)
    {
        return inode.type == 3 || inode.type == 10;
    }

    static bool findEntry(const QVector<DirEntry> &entries, const QByteArray &name)
    {
        for (const DirEntry &entry : entries) {
            if (entry.name == name) {
                return true;
            }
        }
        return false;
    }

    bool readRaw(quint64 offset, quint64 length, QByteArray &out) const
    {
        if (offset > m_fsSize || length > m_fsSize - offset) {
            return false;
        }
        if (offset > m_fileSize - m_base) {
            return false;
        }
        return readExact(m_file, m_base + offset, length, out);
    }

    bool readMetaAdvance(quint64 tableStart, quint64 &blockOffset, quint32 &offset,
                         int length, QByteArray &out) const
    {
        out.clear();
        if (length < 0 || length > kMaxDirectoryBytes) {
            return false;
        }
        if (tableStart > m_bytesUsed || blockOffset > m_bytesUsed - tableStart) {
            return false;
        }

        quint64 currentBlock = blockOffset;
        quint32 currentOffset = offset;
        while (out.size() < length) {
            if (tableStart > m_bytesUsed || currentBlock > m_bytesUsed - tableStart) {
                return false;
            }
            const quint64 headerPos = tableStart + currentBlock;
            if (headerPos > m_bytesUsed || m_bytesUsed - headerPos < 2) {
                return false;
            }
            QByteArray headerRaw;
            if (!readRaw(headerPos, 2, headerRaw)) {
                return false;
            }
            const quint16 header = readLe16(reinterpret_cast<const uchar *>(headerRaw.constData()));
            const bool uncompressed = (header & 0x8000) != 0;
            const int storedSize = header & 0x7fff;
            if (storedSize <= 0 || storedSize > kMetadataBlockSize) {
                return false;
            }
            if (m_bytesUsed - headerPos - 2 < quint64(storedSize)) {
                return false;
            }
            QByteArray stored;
            if (!readRaw(headerPos + 2, quint64(storedSize), stored)) {
                return false;
            }
            QByteArray block;
            if (uncompressed) {
                block = stored;
            } else if (!decompressBlock(m_compression, stored, kMetadataBlockSize, block)) {
                return false;
            }
            if (block.isEmpty()) {
                return false;
            }
            if (currentOffset > quint32(block.size())) {
                return false;
            }
            if (currentOffset == quint32(block.size())) {
                currentBlock += quint64(2 + storedSize);
                currentOffset = 0;
                continue;
            }
            const int available = block.size() - int(currentOffset);
            const int take = std::min(available, int(length - out.size()));
            out.append(block.constData() + currentOffset, take);
            currentOffset += quint32(take);
            if (currentOffset >= quint32(block.size())) {
                currentBlock += quint64(2 + storedSize);
                currentOffset = 0;
            }
        }
        blockOffset = currentBlock;
        offset = currentOffset;
        return true;
    }

    bool readMeta(quint64 tableStart, quint64 blockOffset, quint32 offset,
                  int length, QByteArray &out) const
    {
        return readMetaAdvance(tableStart, blockOffset, offset, length, out);
    }

    bool readInode(quint64 ref, Inode &inode) const
    {
        inode = Inode{};
        quint64 block = ref >> 16;
        quint32 offset = quint32(ref & 0xffff);
        if (offset > quint32(kMetadataBlockSize)) {
            return false;
        }
        QByteArray baseRaw;
        if (!readMetaAdvance(m_inodeTableStart, block, offset, 16, baseRaw)) {
            return false;
        }
        const uchar *base = reinterpret_cast<const uchar *>(baseRaw.constData());
        inode.type = readLe16(base);
        if (inode.type < 1 || inode.type > 14) {
            return false;
        }

        auto readExtra = [&](int extraOffset, int length, QByteArray &out) {
            if (extraOffset != 16) {
                // The fields are sequential in the metadata stream; the cursor
                // already points past the fixed header.
                return false;
            }
            return readMetaAdvance(m_inodeTableStart, block, offset, length, out);
        };

        switch (inode.type) {
        case 1: { // basic directory
            QByteArray extra;
            if (!readExtra(16, 16, extra)) {
                return false;
            }
            const uchar *p = reinterpret_cast<const uchar *>(extra.constData());
            inode.dirStartBlock = readLe32(p);
            inode.dirSize = readLe16(p + 8);
            inode.dirOffset = readLe16(p + 10);
            break;
        }
        case 8: { // extended directory
            QByteArray extra;
            if (!readExtra(16, 24, extra)) {
                return false;
            }
            const uchar *p = reinterpret_cast<const uchar *>(extra.constData());
            inode.dirSize = readLe32(p + 4);
            inode.dirStartBlock = readLe32(p + 8);
            inode.dirOffset = readLe16(p + 18);
            break;
        }
        case 2:
        case 9: {
            const bool extended = inode.type == 9;
            const int fieldSize = extended ? 40 : 16;
            QByteArray extra;
            if (!readExtra(16, fieldSize, extra)) {
                return false;
            }
            const uchar *p = reinterpret_cast<const uchar *>(extra.constData());
            if (extended) {
                inode.startBlock = readLe64(p);
                inode.fileSize = readLe64(p + 8);
                inode.fragment = readLe32(p + 28);
                inode.fragmentOffset = readLe32(p + 32);
            } else {
                inode.startBlock = readLe32(p);
                inode.fragment = readLe32(p + 4);
                inode.fragmentOffset = readLe32(p + 8);
                inode.fileSize = readLe32(p + 12);
            }
            if (inode.fileSize > quint64(kMaxIconBytes)) {
                inode.tooLarge = true;
                break;
            }
            const quint64 blockCount = inode.fragment == 0xffffffffu
                ? (inode.fileSize + m_blockSize - 1) / m_blockSize
                : inode.fileSize / m_blockSize;
            if (blockCount > quint64(kMaxIconBytes / 4096 + 2)) {
                return false;
            }
            if (blockCount == 0) {
                break;
            }
            QByteArray blockRaw;
            if (!readMetaAdvance(m_inodeTableStart, block, offset,
                                 int(blockCount * 4), blockRaw)
                || quint64(blockRaw.size()) != blockCount * 4) {
                return false;
            }
            const uchar *b = reinterpret_cast<const uchar *>(blockRaw.constData());
            inode.blockList.reserve(int(blockCount));
            for (quint64 i = 0; i < blockCount; ++i) {
                inode.blockList.append(readLe32(b + i * 4));
            }
            break;
        }
        case 3:
        case 10: { // basic / extended symlink
            QByteArray extra;
            if (!readExtra(16, 8, extra)) {
                return false;
            }
            const uchar *p = reinterpret_cast<const uchar *>(extra.constData());
            const quint32 symlinkSize = readLe32(p + 4);
            if (symlinkSize == 0 || symlinkSize > 4096) {
                return false;
            }
            QByteArray target;
            if (!readMetaAdvance(m_inodeTableStart, block, offset,
                                 int(symlinkSize), target)
                || quint32(target.size()) != symlinkSize) {
                return false;
            }
            if (target.contains('\0')) {
                return false;
            }
            inode.symlinkTarget = target;
            break;
        }
        default:
            break;
        }
        return true;
    }

    bool listDirectory(const Inode &dir, QVector<DirEntry> &entries) const
    {
        entries.clear();
        if (!isDirectory(dir) || dir.dirSize < 3) {
            return false;
        }
        const quint64 dataSize = dir.dirSize - 3;
        if (dataSize > quint64(kMaxDirectoryBytes)) {
            return false;
        }
        if (dataSize == 0) {
            return true;
        }
        QByteArray data;
        if (!readMeta(m_directoryTableStart, dir.dirStartBlock,
                      quint32(dir.dirOffset), int(dataSize), data)
            || quint64(data.size()) != dataSize) {
            return false;
        }

        const uchar *p = reinterpret_cast<const uchar *>(data.constData());
        quint64 pos = 0;
        const quint64 total = quint64(data.size());
        while (pos < total) {
            if (total - pos < 12) {
                return false;
            }
            const quint32 count = readLe32(p + pos);
            const quint32 startBlock = readLe32(p + pos + 4);
            const quint32 baseInode = readLe32(p + pos + 8);
            pos += 12;
            // SquashFS stores count - 1 in the directory header: 0..255 -> 1..256 entries.
            if (count > 255) {
                return false;
            }
            const quint32 entryCount = count + 1;
            for (quint32 i = 0; i < entryCount; ++i) {
                if (total - pos < 8) {
                    return false;
                }
                const quint16 inodeOffset = readLe16(p + pos);
                const quint16 inodeNumberDelta = readLe16(p + pos + 2);
                const quint16 type = readLe16(p + pos + 4);
                const quint16 nameSize = readLe16(p + pos + 6);
                pos += 8;
                const int nameLength = int(nameSize) + 1;
                // nameSize is 0..255, so valid entry names are 1..256 bytes.
                if (nameLength > 256 || total - pos < quint64(nameLength)) {
                    return false;
                }
                QByteArray name(reinterpret_cast<const char *>(p + pos), nameLength);
                pos += quint64(nameLength);
                if (name.contains('/') || name.contains('\0')
                    || name == "." || name == "..") {
                    return false;
                }
                Q_UNUSED(baseInode);
                Q_UNUSED(inodeNumberDelta);
                DirEntry entry;
                entry.name = name;
                entry.inodeRef = (quint64(startBlock) << 16) | quint64(inodeOffset);
                entry.type = type;
                entries.append(entry);
            }
        }
        return pos == total;
    }

    bool lookupEntry(const Inode &dir, const QByteArray &name, DirEntry &result) const
    {
        QVector<DirEntry> entries;
        if (!listDirectory(dir, entries)) {
            return false;
        }
        for (const DirEntry &entry : entries) {
            if (entry.name == name) {
                result = entry;
                return true;
            }
        }
        return false;
    }

    bool resolvePath(const QByteArray &path, Inode &result) const
    {
        result = Inode{};
        if (path.isEmpty() || path.contains('\0')) {
            return false;
        }

        QVector<QByteArray> pending;
        const QList<QByteArray> initialParts = path.split('/');
        for (const QByteArray &part : initialParts) {
            pending.append(part);
        }

        Inode current;
        if (!readInode(m_rootInode, current) || !isDirectory(current)) {
            return false;
        }
        QVector<Inode> stack;
        stack.append(current);

        int symlinkDepth = 0;
        QSet<QByteArray> seenSymlinkStates;
        int steps = 0;
        while (!pending.isEmpty()) {
            if (++steps > kMaxPathSteps) {
                return false;
            }
            const QByteArray component = pending.takeFirst();
            if (component.isEmpty() || component == ".") {
                continue;
            }
            if (component == "..") {
                if (stack.size() <= 1) {
                    return false;
                }
                stack.removeLast();
                current = stack.last();
                continue;
            }
            if (!isDirectory(current)) {
                return false;
            }
            DirEntry entry;
            if (!lookupEntry(current, component, entry)) {
                return false;
            }
            Inode node;
            if (!readInode(entry.inodeRef, node)) {
                return false;
            }
            if (isSymlink(node)) {
                if (++symlinkDepth > kMaxSymlinkDepth) {
                    return false;
                }
                const QByteArray target = node.symlinkTarget;
                if (target.isEmpty()) {
                    return false;
                }
                QVector<QByteArray> expanded;
                int startIndex = 0;
                if (target.startsWith('/')) {
                    stack.resize(1);
                    current = stack.first();
                    startIndex = 1;
                }
                const QList<QByteArray> targetParts = target.mid(startIndex).split('/');
                for (const QByteArray &part : targetParts) {
                    expanded.append(part);
                }
                expanded += pending;
                const QByteArray remainingPath = expanded.join('/');
                const QByteArray stateKey = QByteArray::number(entry.inodeRef) + '\0' + remainingPath;
                if (seenSymlinkStates.contains(stateKey)) {
                    return false;
                }
                seenSymlinkStates.insert(stateKey);
                pending = expanded;
                continue;
            }
            stack.append(node);
            current = node;
        }
        if (!isRegular(current) && !isDirectory(current) && !isSymlink(current)) {
            return false;
        }
        result = current;
        return true;
    }

    bool loadFragmentEntry(quint32 index, FragmentEntry &entry) const
    {
        if (index >= m_fragmentCount || m_fragmentTableStart == kInvalidOffset) {
            return false;
        }
        const quint64 pointerIndex = index / 512;
        const quint64 entryIndex = index % 512;
        const quint64 pointerPos = m_fragmentTableStart + pointerIndex * 8;
        if (pointerPos > m_bytesUsed || m_bytesUsed - pointerPos < 8) {
            return false;
        }
        QByteArray pointerRaw;
        if (!readRaw(pointerPos, 8, pointerRaw)) {
            return false;
        }
        const quint64 metadataStart = readLe64(reinterpret_cast<const uchar *>(pointerRaw.constData()));
        if (metadataStart >= m_bytesUsed) {
            return false;
        }
        QByteArray entryRaw;
        if (!readMeta(metadataStart, 0, quint32(entryIndex * 16), 16, entryRaw)
            || entryRaw.size() != 16) {
            return false;
        }
        const uchar *p = reinterpret_cast<const uchar *>(entryRaw.constData());
        entry.startBlock = readLe64(p);
        entry.sizeField = readLe32(p + 8);
        return true;
    }

    bool readFileData(const Inode &inode, QByteArray &out) const
    {
        out.clear();
        if (!isRegular(inode) || inode.tooLarge
            || inode.fileSize > quint64(kMaxIconBytes)) {
            return false;
        }
        if (inode.fileSize == 0) {
            return true;
        }

        const quint64 blockCount = inode.fragment == 0xffffffffu
            ? (inode.fileSize + m_blockSize - 1) / m_blockSize
            : inode.fileSize / m_blockSize;
        if (inode.blockList.size() != int(blockCount)) {
            return false;
        }

        out.reserve(int(inode.fileSize));
        quint64 dataPos = inode.startBlock;
        for (quint64 i = 0; i < blockCount; ++i) {
            const quint32 entry = inode.blockList.at(int(i));
            const quint32 storedSize = entry & 0xffffffu;
            const bool uncompressed = (entry & 0x01000000u) != 0;
            const quint64 remaining = inode.fileSize - quint64(out.size());
            const quint64 expected = inode.fragment == 0xffffffffu
                ? std::min<quint64>(m_blockSize, remaining)
                : m_blockSize;
            if (storedSize == 0) {
                // Sparse block: emit zeros without consuming file bytes.
                if (expected > quint64(std::numeric_limits<int>::max())) {
                    return false;
                }
                out.append(QByteArray(int(expected), '\0'));
                continue;
            }
            if (storedSize > m_blockSize || dataPos > m_bytesUsed
                || m_bytesUsed - dataPos < storedSize) {
                return false;
            }
            QByteArray stored;
            if (!readRaw(dataPos, storedSize, stored)) {
                return false;
            }
            dataPos += storedSize;
            QByteArray block;
            if (uncompressed) {
                block = stored;
            } else if (!decompressBlock(m_compression, stored, int(m_blockSize), block)) {
                return false;
            }
            if (quint64(block.size()) != expected) {
                return false;
            }
            out.append(block);
        }

        if (inode.fragment != 0xffffffffu) {
            const quint64 tail = inode.fileSize % m_blockSize;
            if (tail > 0) {
                FragmentEntry fragment;
                if (!loadFragmentEntry(inode.fragment, fragment)) {
                    return false;
                }
                const quint32 storedSize = fragment.sizeField & 0xffffffu;
                const bool uncompressed = (fragment.sizeField & 0x01000000u) != 0;
                if (storedSize == 0 || storedSize > m_blockSize
                    || fragment.startBlock > m_bytesUsed
                    || m_bytesUsed - fragment.startBlock < storedSize) {
                    return false;
                }
                QByteArray stored;
                if (!readRaw(fragment.startBlock, storedSize, stored)) {
                    return false;
                }
                QByteArray block;
                if (uncompressed) {
                    block = stored;
                } else if (!decompressBlock(m_compression, stored, int(m_blockSize), block)) {
                    return false;
                }
                if (quint64(inode.fragmentOffset) > quint64(block.size())
                    || tail > quint64(block.size()) - quint64(inode.fragmentOffset)) {
                    return false;
                }
                out.append(block.constData() + inode.fragmentOffset, int(tail));
            }
        }

        return quint64(out.size()) == inode.fileSize;
    }

    QImage imageFromInode(const Inode &inode) const
    {
        if (!isRegular(inode) || inode.tooLarge
            || inode.fileSize <= 0 || inode.fileSize > quint64(kMaxIconBytes)) {
            return {};
        }
        QByteArray data;
        if (!readFileData(inode, data)) {
            return {};
        }
        return imageFromIconBytes(data);
    }

    QImage loadIconValueFromImage(const QByteArray &rawValue,
                                  const QVector<DirEntry> &rootEntries) const
    {
        QString rawString = QString::fromUtf8(rawValue).trimmed();
        if (rawString.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
            const QUrl url(rawString);
            if (!url.isLocalFile()) {
                return {};
            }
            rawString = url.toLocalFile();
        }
        QByteArray value = rawString.toUtf8();
        while (value.startsWith('/')) {
            value.remove(0, 1);
        }
        if (value.isEmpty() || value.contains('\0')) {
            return {};
        }

        QVector<QByteArray> candidates;
        candidates.append(value);
        const QByteArray baseName = value.mid(value.lastIndexOf('/') + 1);
        auto addWithExtensions = [&](const QByteArray &base) {
            const QByteArray lower = base.toLower();
            if (!lower.endsWith(".png") && !lower.endsWith(".svg")
                && !lower.endsWith(".xpm")) {
                candidates.append(base + ".png");
                candidates.append(base + ".svg");
                candidates.append(base + ".xpm");
            }
        };
        addWithExtensions(value);
        if (baseName != value) {
            addWithExtensions(baseName);
        }

        for (const QByteArray &candidate : candidates) {
            Inode node;
            if (!resolvePath(candidate, node)) {
                continue;
            }
            QImage image = imageFromInode(node);
            if (!image.isNull()) {
                return image;
            }
        }

        // Also check bare names against root entries explicitly.
        for (const DirEntry &entry : rootEntries) {
            if (entry.name == baseName) {
                Inode node;
                if (resolvePath(QByteArray("/") + entry.name, node)) {
                    QImage image = imageFromInode(node);
                    if (!image.isNull()) {
                        return image;
                    }
                }
            }
        }
        return {};
    }

    QFile &m_file;
    quint64 m_fileSize = 0;
    quint64 m_fsSize = 0;
    quint64 m_base = 0;
    quint32 m_inodeCount = 0;
    quint32 m_blockSize = 0;
    quint32 m_fragmentCount = 0;
    quint16 m_compression = 0;
    quint16 m_blockLog = 0;
    quint16 m_flags = 0;
    quint16 m_major = 0;
    quint16 m_minor = 0;
    quint64 m_rootInode = 0;
    quint64 m_bytesUsed = 0;
    quint64 m_idTableStart = kInvalidOffset;
    quint64 m_xattrIdTableStart = kInvalidOffset;
    quint64 m_inodeTableStart = 0;
    quint64 m_directoryTableStart = 0;
    quint64 m_fragmentTableStart = kInvalidOffset;
    quint64 m_lookupTableStart = kInvalidOffset;
};

struct MemoryCacheEntry {
    QImage image;
};

QMutex &memoryCacheMutex()
{
    static QMutex mutex;
    return mutex;
}

QHash<QString, MemoryCacheEntry> &memoryCache()
{
    static QHash<QString, MemoryCacheEntry> cache;
    return cache;
}

QString makeCacheKey(const QString &canonicalPath, quint64 size, qint64 mtimeMs)
{
    return canonicalPath + QLatin1Char('\n') + QString::number(size) + QLatin1Char('\n')
        + QString::number(mtimeMs);
}

QString cacheFilePath(const QString &key, const QString &extension)
{
    const QString directory = AppImageIcon::cacheDirectory();
    if (directory.isEmpty()) {
        return {};
    }
    const QByteArray digest = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex();
    return directory + QLatin1Char('/') + QString::fromLatin1(digest) + extension;
}

} // namespace

QString AppImageIcon::cacheDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        return {};
    }
    return base + QStringLiteral("/appimage-icons");
}

void AppImageIcon::clearMemoryCache()
{
    QMutexLocker locker(&memoryCacheMutex());
    memoryCache().clear();
}

QImage AppImageIcon::extract(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return {};
    }
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        return {};
    }
    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty()) {
        return {};
    }
    const QFileInfo canonicalInfo(canonical);
    const QString key = makeCacheKey(canonical, quint64(canonicalInfo.size()),
                                     canonicalInfo.lastModified().toUTC().toMSecsSinceEpoch());

    {
        QMutexLocker locker(&memoryCacheMutex());
        const auto it = memoryCache().constFind(key);
        if (it != memoryCache().constEnd()) {
            return it.value().image;
        }
    }

    const QString diskPath = cacheFilePath(key, QStringLiteral(".png"));
    const QString nonePath = cacheFilePath(key, QStringLiteral(".none"));
    if (!diskPath.isEmpty() && QFileInfo::exists(diskPath)) {
        QImage cached;
        if (cached.load(diskPath)) {
            QMutexLocker locker(&memoryCacheMutex());
            if (memoryCache().size() >= 128) {
                memoryCache().clear();
            }
            memoryCache().insert(key, MemoryCacheEntry{cached});
            return cached;
        }
        QFile::remove(diskPath);
    }
    if (!nonePath.isEmpty() && QFileInfo::exists(nonePath)) {
        QMutexLocker locker(&memoryCacheMutex());
        if (memoryCache().size() >= 128) {
            memoryCache().clear();
        }
        memoryCache().insert(key, MemoryCacheEntry{});
        return {};
    }

    QImage image = extractUncached(canonical);

    if (!diskPath.isEmpty()) {
        const QString directory = cacheDirectory();
        if (QDir().mkpath(directory)) {
            if (image.isNull()) {
                QFile::remove(diskPath);
                QSaveFile file(nonePath);
                if (file.open(QIODevice::WriteOnly)) {
                    file.write("1");
                    file.commit();
                }
            } else {
                QFile::remove(nonePath);
                QSaveFile file(diskPath);
                if (file.open(QIODevice::WriteOnly)) {
                    if (image.save(&file, "PNG") && file.commit()) {
                        // Cache written successfully.
                    }
                }
            }
        }
    }

    {
        QMutexLocker locker(&memoryCacheMutex());
        if (memoryCache().size() >= 128) {
            memoryCache().clear();
        }
        memoryCache().insert(key, MemoryCacheEntry{image});
    }
    return image;
}

QImage AppImageIcon::extractUncached(const QString &canonicalPath)
{
    QFile file(canonicalPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const quint64 fileSize = quint64(file.size());
    if (fileSize < 96 + 16) {
        return {};
    }
    const qint64 start = findSquashfsStart(file, fileSize);
    if (start < 0 || quint64(start) + 96 > fileSize) {
        return {};
    }
    SquashfsReader reader(file, fileSize, quint64(start));
    if (!reader.open()) {
        return {};
    }
    return reader.extractIcon();
}
