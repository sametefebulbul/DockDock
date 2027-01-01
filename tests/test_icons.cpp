#include <QtTest>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickImageProvider>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <bit>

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

#include "AppIconProvider.h"
#include "AppImageIcon.h"
#include "AppSearch.h"

namespace
{

constexpr quint64 kInvalid = ~quint64(0);

void putU16(QByteArray &out, quint16 value)
{
    out.append(char(value & 0xff));
    out.append(char((value >> 8) & 0xff));
}

void putU32(QByteArray &out, quint32 value)
{
    for (int i = 0; i < 4; ++i) {
        out.append(char((value >> (8 * i)) & 0xff));
    }
}

void putU64(QByteArray &out, quint64 value)
{
    for (int i = 0; i < 8; ++i) {
        out.append(char((value >> (8 * i)) & 0xff));
    }
}

void setU32(QByteArray &out, int offset, quint32 value)
{
    for (int i = 0; i < 4; ++i) {
        out[offset + i] = char((value >> (8 * i)) & 0xff);
    }
}

void setU64(QByteArray &out, int offset, quint64 value)
{
    for (int i = 0; i < 8; ++i) {
        out[offset + i] = char((value >> (8 * i)) & 0xff);
    }
}

bool writeFile(const QString &path, const QByteArray &data, bool executable = false)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (file.write(data) != data.size()) {
        return false;
    }
    file.close();
    QFile::Permissions permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ReadGroup | QFileDevice::ReadOther;
    if (executable) {
        permissions |= QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther;
    }
    return QFile::setPermissions(path, permissions);
}

QImage makeNoisyImage(int size, int seed)
{
    QImage image(size, size, QImage::Format_ARGB32);
    quint32 state = 0x12345678u ^ quint32(seed * 2654435761u);
    for (int y = 0; y < size; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < size; ++x) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            line[x] = qRgba(int(state & 0xff), int((state >> 8) & 0xff),
                            int((state >> 16) & 0xff), 255);
        }
    }
    return image;
}

QByteArray encodePng(const QImage &image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

QByteArray makeMinimalElf64()
{
    QByteArray elf(128, '\0');
    elf[0] = char(0x7f);
    elf[1] = 'E';
    elf[2] = 'L';
    elf[3] = 'F';
    elf[4] = 2; // ELFCLASS64
    elf[5] = 1; // little endian
    elf[6] = 1; // version
    auto set16 = [&](int off, quint16 v) {
        elf[off] = char(v & 0xff);
        elf[off + 1] = char((v >> 8) & 0xff);
    };
    setU32(elf, 16, 2);   // ET_EXEC
    set16(18, 62);        // EM_X86_64
    setU32(elf, 20, 1);
    setU64(elf, 40, 64);  // e_shoff
    set16(52, 64);        // e_ehsize
    set16(54, 0);         // e_phentsize
    set16(56, 0);         // e_phnum
    set16(58, 64);        // e_shentsize
    set16(60, 1);         // e_shnum (single null section header)
    set16(62, 0);         // e_shstrndx
    return elf;
}

enum class Compression {
    None,
    Gzip,
    Zstd,
    Xz,
    Lz4,
};

bool compressionAvailable(Compression compression)
{
    switch (compression) {
    case Compression::None:
    case Compression::Gzip:
        return true;
    case Compression::Zstd:
#ifdef DOCKDOCK_HAVE_ZSTD
        return true;
#else
        return false;
#endif
    case Compression::Xz:
#ifdef DOCKDOCK_HAVE_LZMA
        return true;
#else
        return false;
#endif
    case Compression::Lz4:
#ifdef DOCKDOCK_HAVE_LZ4
        return true;
#else
        return false;
#endif
    }
    return false;
}

quint16 squashfsCompressionId(Compression compression)
{
    switch (compression) {
    case Compression::None:
    case Compression::Gzip:
        return 1;
    case Compression::Zstd:
        return 6;
    case Compression::Xz:
        return 4;
    case Compression::Lz4:
        return 5;
    }
    return 1;
}

struct EncodedBlock {
    QByteArray bytes;
    bool raw = true;
};

QByteArray compressRaw(const QByteArray &raw, Compression compression, bool &compressedOk)
{
    compressedOk = false;
    if (raw.isEmpty()) {
        return raw;
    }
    switch (compression) {
    case Compression::None:
        return raw;
    case Compression::Gzip: {
#ifdef DOCKDOCK_HAVE_ZLIB
        QByteArray out(int(compressBound(uLong(raw.size()))), Qt::Uninitialized);
        uLongf outSize = uLongf(out.size());
        if (compress2(reinterpret_cast<Bytef *>(out.data()), &outSize,
                      reinterpret_cast<const Bytef *>(raw.constData()),
                      uLong(raw.size()), Z_DEFAULT_COMPRESSION) == Z_OK) {
            out.truncate(int(outSize));
            compressedOk = true;
            return out;
        }
#endif
        return raw;
    }
    case Compression::Zstd: {
#ifdef DOCKDOCK_HAVE_ZSTD
        const size_t bound = ZSTD_compressBound(size_t(raw.size()));
        QByteArray out(int(bound), Qt::Uninitialized);
        const size_t written = ZSTD_compress(out.data(), size_t(out.size()), raw.constData(),
                                             size_t(raw.size()), 3);
        if (!ZSTD_isError(written)) {
            out.truncate(int(written));
            compressedOk = true;
            return out;
        }
#endif
        return raw;
    }
    case Compression::Xz: {
#ifdef DOCKDOCK_HAVE_LZMA
        const size_t bound = lzma_stream_buffer_bound(size_t(raw.size()));
        QByteArray out(int(bound), Qt::Uninitialized);
        size_t outPos = 0;
        const lzma_ret rc = lzma_easy_buffer_encode(
            3, LZMA_CHECK_CRC32, nullptr,
            reinterpret_cast<const uint8_t *>(raw.constData()), size_t(raw.size()),
            reinterpret_cast<uint8_t *>(out.data()), &outPos, size_t(out.size()));
        if (rc == LZMA_OK) {
            out.truncate(int(outPos));
            compressedOk = true;
            return out;
        }
#endif
        return raw;
    }
    case Compression::Lz4: {
#ifdef DOCKDOCK_HAVE_LZ4
        QByteArray out(int(LZ4_compressBound(raw.size())), Qt::Uninitialized);
        const int written = LZ4_compress_default(raw.constData(), out.data(),
                                                 raw.size(), out.size());
        if (written > 0) {
            out.truncate(written);
            compressedOk = true;
            return out;
        }
#endif
        return raw;
    }
    }
    return raw;
}

EncodedBlock encodeBlock(const QByteArray &raw, Compression compression)
{
    EncodedBlock result;
    if (compression == Compression::None) {
        result.bytes = raw;
        result.raw = true;
        return result;
    }
    bool compressedOk = false;
    const QByteArray compressed = compressRaw(raw, compression, compressedOk);
    if (compressedOk && compressed.size() < raw.size()) {
        result.bytes = compressed;
        result.raw = false;
    } else {
        result.bytes = raw;
        result.raw = true;
    }
    return result;
}

struct MetaBlocks {
    QByteArray bytes;
    QVector<quint64> blockOffsets;
};

MetaBlocks encodeMetadata(const QByteArray &raw, Compression compression)
{
    MetaBlocks result;
    for (int pos = 0; pos < raw.size(); pos += 8192) {
        const QByteArray chunk = raw.mid(pos, 8192);
        const EncodedBlock encoded = encodeBlock(chunk, compression);
        result.blockOffsets.append(quint64(result.bytes.size()));
        const quint16 header = quint16(encoded.bytes.size())
            | (encoded.raw ? quint16(0x8000) : quint16(0));
        putU16(result.bytes, header);
        result.bytes.append(encoded.bytes);
    }
    return result;
}

struct SqNode {
    enum class Kind {
        Dir,
        File,
        Symlink,
    };

    QString name;
    Kind kind = Kind::Dir;
    QByteArray data;
    QByteArray target;
    bool extended = false;
    int parent = -1;
    QVector<int> children;

    quint32 inodeNumber = 0;
    quint64 inodeRawOffset = 0;
    quint64 dirRawOffset = 0;
    quint64 dirStartBlock = 0;
    quint64 dirOffset = 0;
    quint64 dirSize = 3;
    quint64 startBlock = 0;
    quint32 fragment = 0xffffffffu;
    quint32 fragmentOffset = 0;
    QVector<quint32> blockList;
    QSet<int> sparseBlocks;
};

class SquashfsBuilder
{
public:
    SquashfsBuilder(Compression compression, bool useFragment = true, int blockSize = 4096)
        : m_compression(compression)
        , m_useFragment(useFragment)
        , m_blockSize(blockSize)
    {
        SqNode root;
        root.name = QStringLiteral("/");
        root.kind = SqNode::Kind::Dir;
        m_nodes.append(root);
    }

    int addDir(int parent, const QString &name, bool extended = false)
    {
        SqNode node;
        node.name = name;
        node.kind = SqNode::Kind::Dir;
        node.extended = extended;
        node.parent = parent;
        const int index = m_nodes.size();
        m_nodes.append(node);
        m_nodes[parent].children.append(index);
        return index;
    }

    int addFile(int parent, const QString &name, const QByteArray &data, bool extended = false)
    {
        SqNode node;
        node.name = name;
        node.kind = SqNode::Kind::File;
        node.data = data;
        node.extended = extended;
        node.parent = parent;
        const int index = m_nodes.size();
        m_nodes.append(node);
        m_nodes[parent].children.append(index);
        return index;
    }

    int addSymlink(int parent, const QString &name, const QByteArray &target, bool extended = false)
    {
        SqNode node;
        node.name = name;
        node.kind = SqNode::Kind::Symlink;
        node.target = target;
        node.extended = extended;
        node.parent = parent;
        const int index = m_nodes.size();
        m_nodes.append(node);
        m_nodes[parent].children.append(index);
        return index;
    }

    void setRootExtended(bool extended)
    {
        m_nodes[0].extended = extended;
    }

    void markSparseBlock(int nodeIndex, int blockIndex)
    {
        if (nodeIndex >= 0 && nodeIndex < m_nodes.size()) {
            m_nodes[nodeIndex].sparseBlocks.insert(blockIndex);
        }
    }

    QByteArray build()
    {
        prepareFileData();

        // Assign inode numbers and raw inode offsets. All fixtures fit in a
        // single 8 KiB inode metadata block.
        quint64 inodeRawOffset = 0;
        for (int i = 0; i < m_nodes.size(); ++i) {
            m_nodes[i].inodeNumber = quint32(i + 1);
            m_nodes[i].inodeRawOffset = inodeRawOffset;
            inodeRawOffset += inodeSize(m_nodes[i]);
            if (inodeRawOffset > 8192) {
                qFatal("test fixture inode metadata exceeds one 8 KiB block");
            }
        }

        // Serialize directory contents (raw, uncompressed).
        QByteArray dirRaw;
        for (int i = 0; i < m_nodes.size(); ++i) {
            SqNode &dir = m_nodes[i];
            if (dir.kind != SqNode::Kind::Dir) {
                continue;
            }
            dir.dirRawOffset = quint64(dirRaw.size());
            QByteArray body;
            if (!dir.children.isEmpty()) {
                quint32 baseInode = 0xffffffffu;
                for (int childIndex : dir.children) {
                    baseInode = std::min(baseInode, m_nodes[childIndex].inodeNumber);
                }
                putU32(body, quint32(dir.children.size() - 1));
                putU32(body, 0); // all inodes are in metadata block 0
                putU32(body, baseInode);
                for (int childIndex : dir.children) {
                    const SqNode &child = m_nodes[childIndex];
                    const QByteArray name = child.name.toUtf8();
                    putU16(body, quint16(child.inodeRawOffset));
                    putU16(body, quint16(child.inodeNumber - baseInode));
                    putU16(body, inodeType(child));
                    putU16(body, quint16(name.size() - 1));
                    body.append(name);
                }
            }
            dir.dirSize = quint64(body.size()) + 3;
            dirRaw.append(body);
        }

        const MetaBlocks dirTable = encodeMetadata(dirRaw, m_compression);
        for (SqNode &dir : m_nodes) {
            if (dir.kind != SqNode::Kind::Dir) {
                continue;
            }
            const int blockIndex = int(dir.dirRawOffset / 8192);
            const quint64 inBlock = dir.dirRawOffset % 8192;
            if (blockIndex < dirTable.blockOffsets.size()) {
                dir.dirStartBlock = dirTable.blockOffsets.at(blockIndex);
            } else {
                dir.dirStartBlock = 0;
            }
            dir.dirOffset = inBlock;
        }

        QByteArray inodeRaw;
        for (const SqNode &node : m_nodes) {
            appendInode(inodeRaw, node);
        }
        const MetaBlocks inodeTable = encodeMetadata(inodeRaw, m_compression);

        QByteArray fs(96, '\0');
        fs.append(m_dataRegion);

        const quint64 inodeTableStart = quint64(fs.size());
        fs.append(inodeTable.bytes);

        const quint64 directoryTableStart = quint64(fs.size());
        fs.append(dirTable.bytes);

        quint64 fragmentTableStart = kInvalid;
        if (m_fragmentCount > 0) {
            QByteArray fragmentMetaRaw;
            putU64(fragmentMetaRaw, m_fragmentStart);
            putU32(fragmentMetaRaw, m_fragmentSizeField);
            putU32(fragmentMetaRaw, 0);
            const MetaBlocks fragmentMeta = encodeMetadata(fragmentMetaRaw, m_compression);
            const quint64 fragmentMetaStart = quint64(fs.size());
            fs.append(fragmentMeta.bytes);
            fragmentTableStart = quint64(fs.size());
            putU64(fs, fragmentMetaStart);
        }

        QByteArray idMetaRaw;
        putU32(idMetaRaw, 0);
        const MetaBlocks idMeta = encodeMetadata(idMetaRaw, m_compression);
        const quint64 idMetaStart = quint64(fs.size());
        fs.append(idMeta.bytes);
        const quint64 idTableStart = quint64(fs.size());
        putU64(fs, idMetaStart);

        const quint64 bytesUsed = quint64(fs.size());

        QByteArray superblock(96, '\0');
        setU32(superblock, 0, 0x73717368u); // hsqs
        setU32(superblock, 4, quint32(m_nodes.size()));
        setU32(superblock, 8, 0);
        setU32(superblock, 12, quint32(m_blockSize));
        setU32(superblock, 16, m_fragmentCount);
        superblock[20] = char(squashfsCompressionId(m_compression) & 0xff);
        superblock[21] = char((squashfsCompressionId(m_compression) >> 8) & 0xff);
        const quint16 blockLog = quint16(std::countr_zero(quint32(m_blockSize)));
        superblock[22] = char(blockLog & 0xff);
        superblock[23] = char((blockLog >> 8) & 0xff);
        // flags, no_ids, major, minor are set below.
        setU32(superblock, 26, 1); // no_ids (u16) + s_major (u16=0) overwritten
        superblock[26] = 1; // no_ids low
        superblock[27] = 0;
        superblock[28] = 4; // major 4
        superblock[29] = 0;
        superblock[30] = 0; // minor 0
        superblock[31] = 0;
        setU64(superblock, 32, (quint64(0) << 16) | m_nodes[0].inodeRawOffset);
        setU64(superblock, 40, bytesUsed);
        setU64(superblock, 48, idTableStart);
        setU64(superblock, 56, kInvalid);
        setU64(superblock, 64, inodeTableStart);
        setU64(superblock, 72, directoryTableStart);
        setU64(superblock, 80, fragmentTableStart);
        setU64(superblock, 88, kInvalid);
        fs.replace(0, 96, superblock);
        return fs;
    }

private:
    static quint16 inodeType(const SqNode &node)
    {
        switch (node.kind) {
        case SqNode::Kind::Dir:
            return node.extended ? 8 : 1;
        case SqNode::Kind::File:
            return node.extended ? 9 : 2;
        case SqNode::Kind::Symlink:
            return node.extended ? 10 : 3;
        }
        return 0;
    }

    static quint64 inodeSize(const SqNode &node)
    {
        switch (node.kind) {
        case SqNode::Kind::Dir:
            return node.extended ? 40 : 32;
        case SqNode::Kind::File:
            return (node.extended ? 56 : 32) + quint64(node.blockList.size()) * 4;
        case SqNode::Kind::Symlink:
            return 24 + quint64(node.target.size()) + (node.extended ? 4 : 0);
        }
        return 0;
    }

    void prepareFileData()
    {
        QByteArray fragmentRaw;
        quint64 fragmentStartRel = 0;
        quint64 fragmentSizeField = 0;
        quint32 fragmentCount = 0;

        for (SqNode &node : m_nodes) {
            if (node.kind != SqNode::Kind::File) {
                continue;
            }
            node.blockList.clear();
            node.startBlock = 96 + quint64(m_dataRegion.size());
            node.fragment = 0xffffffffu;
            node.fragmentOffset = 0;

            auto appendChunk = [&](const QByteArray &chunk, int blockIndex) {
                if (node.sparseBlocks.contains(blockIndex)) {
                    node.blockList.append(0);
                } else {
                    appendDataBlock(chunk, node.blockList);
                }
            };
            if (m_useFragment) {
                const int fullBlocks = node.data.size() / m_blockSize;
                const int tail = node.data.size() % m_blockSize;
                for (int i = 0; i < fullBlocks; ++i) {
                    QByteArray chunk = node.data.mid(i * m_blockSize, m_blockSize);
                    appendChunk(chunk, i);
                }
                if (tail > 0) {
                    node.fragment = 0;
                    node.fragmentOffset = quint32(fragmentRaw.size());
                    fragmentRaw.append(node.data.right(tail));
                }
            } else {
                const int blockCount = (node.data.size() + m_blockSize - 1) / m_blockSize;
                for (int i = 0; i < blockCount; ++i) {
                    QByteArray chunk = node.data.mid(i * m_blockSize, m_blockSize);
                    appendChunk(chunk, i);
                }
            }
        }

        if (!fragmentRaw.isEmpty()) {
            fragmentStartRel = quint64(m_dataRegion.size());
            const EncodedBlock block = encodeBlock(fragmentRaw, m_compression);
            appendDataBlock(block, fragmentSizeField);
            fragmentCount = 1;
        }
        m_fragmentCount = fragmentCount;
        m_fragmentStart = 96 + fragmentStartRel;
        m_fragmentSizeField = fragmentSizeField;
    }

    void appendDataBlock(const QByteArray &chunk, QVector<quint32> &list)
    {
        const EncodedBlock device = encodeBlock(chunk, m_compression);
        const quint32 field = quint32(device.bytes.size())
            | (device.raw ? 0x01000000u : 0u);
        list.append(field);
        m_dataRegion.append(device.bytes);
    }

    void appendDataBlock(const EncodedBlock &block, quint64 &field)
    {
        field = quint64(block.bytes.size()) | (block.raw ? 0x01000000ull : 0ull);
        m_dataRegion.append(block.bytes);
    }

    void appendInode(QByteArray &out, const SqNode &node) const
    {
        const quint16 type = inodeType(node);
        putU16(out, type);
        putU16(out, node.kind == SqNode::Kind::Dir ? 0x01ed : 0x01a4);
        putU16(out, 0);
        putU16(out, 0);
        putU32(out, 0);
        putU32(out, node.inodeNumber);

        switch (node.kind) {
        case SqNode::Kind::Dir:
            if (node.extended) {
                putU32(out, 2); // nlink
                putU32(out, quint32(node.dirSize));
                putU32(out, quint32(node.dirStartBlock));
                putU32(out, 1); // parent
                putU16(out, 0); // i_count
                putU16(out, quint16(node.dirOffset));
                putU32(out, 0xffffffffu); // xattr
            } else {
                putU32(out, quint32(node.dirStartBlock));
                putU32(out, 2); // nlink
                putU16(out, quint16(node.dirSize));
                putU16(out, quint16(node.dirOffset));
                putU32(out, 1);
            }
            break;
        case SqNode::Kind::File:
            if (node.extended) {
                putU64(out, node.startBlock);
                putU64(out, quint64(node.data.size()));
                putU64(out, 0); // sparse
                putU32(out, 1); // nlink
                putU32(out, node.fragment);
                putU32(out, node.fragmentOffset);
                putU32(out, 0xffffffffu);
                for (quint32 entry : node.blockList) {
                    putU32(out, entry);
                }
            } else {
                putU32(out, quint32(node.startBlock));
                putU32(out, node.fragment);
                putU32(out, node.fragmentOffset);
                putU32(out, quint32(node.data.size()));
                for (quint32 entry : node.blockList) {
                    putU32(out, entry);
                }
            }
            break;
        case SqNode::Kind::Symlink:
            putU32(out, 1); // nlink
            putU32(out, quint32(node.target.size()));
            out.append(node.target);
            if (node.extended) {
                putU32(out, 0xffffffffu);
            }
            break;
        }
    }

    Compression m_compression = Compression::Gzip;
    bool m_useFragment = true;
    int m_blockSize = 4096;
    QVector<SqNode> m_nodes;
    QByteArray m_dataRegion;
    quint32 m_fragmentCount = 0;
    quint64 m_fragmentStart = 0;
    quint64 m_fragmentSizeField = 0;
};

QByteArray makeAppImage(const QByteArray &squashfs)
{
    QByteArray image = makeMinimalElf64();
    image.append(squashfs);
    return image;
}

bool containsResult(const QVariantList &results, const QString &name, QVariantMap *outMap = nullptr)
{
    for (const QVariant &entry : results) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("name")).toString() == name) {
            if (outMap) {
                *outMap = map;
            }
            return true;
        }
    }
    return false;
}

} // namespace

class TestIcons : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void desktopAbsoluteIconAndMissingFallback();
    void appImageDirectDirIconWithFragmentAndBlocks();
    void appImageDirIconSymlinkAndCompressions();
    void appImageExtendedInodesAndMetadataCrossing8KiB();
    void iconlessCorruptAndFakeAppImagesAreSafe();
    void symlinkEscapeAndCycleAreRejected();
    void sparseDirIconBlockIsRead();
    void svgIconsLoadForDesktopAndAppImage();
    void diskNegativeCacheSkipsReparse();
    void fileUrlIconValueResolves();
    void directoryEntrySpecLimits();
    void appIconProviderRejectsInvalidIds();

private:
    QString writeAppImageFixture(const QString &name, const QByteArray &squashfs);
    QString m_home;
    QString m_applicationsDir;
    QString m_dataHome;
    QString m_markerPath;
    QImage m_iconImage;
    QByteArray m_iconPng;
};

void TestIcons::initTestCase()
{
    m_home = qEnvironmentVariable("HOME");
    m_dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    QVERIFY(!m_home.isEmpty());
    QVERIFY(!m_dataHome.isEmpty());
    m_applicationsDir = m_home + QStringLiteral("/Applications");
    QVERIFY(QDir(m_applicationsDir).exists());
    QVERIFY(QDir(m_dataHome + QStringLiteral("/applications")).exists());
    m_markerPath = m_home + QStringLiteral("/fixture-was-executed");
    QFile::remove(m_markerPath);

    m_iconImage = makeNoisyImage(128, 7);
    m_iconPng = encodePng(m_iconImage);
    QVERIFY(m_iconPng.size() > 12288);

    // Absolute icon for the desktop-entry integration test.
    const QString iconPath = m_home + QStringLiteral("/fixtures/absolute-icon.png");
    QVERIFY(writeFile(iconPath, m_iconPng));

    const QString desktopDir = m_dataHome + QStringLiteral("/applications");
    const QByteArray withIcon = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=DDBIconPresentDesktop\n"
        "Comment=DockDock icon fixture\n"
        "Exec=/bin/true\n"
        "Icon=%1\n"
        "Categories=Utility;\n"
        "Terminal=false\n").arg(iconPath).toUtf8();
    QVERIFY(writeFile(desktopDir + QStringLiteral("/ddb-icon-present.desktop"), withIcon));
    const QByteArray missingIcon = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=DDBIconMissingDesktop\n"
        "Comment=DockDock missing icon fixture\n"
        "Exec=/bin/true\n"
        "Icon=/nonexistent/dockdock/missing-icon.png\n"
        "Categories=Utility;\n"
        "Terminal=false\n").toUtf8();
    QVERIFY(writeFile(desktopDir + QStringLiteral("/ddb-icon-missing.desktop"), missingIcon));

    const QByteArray svgData =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\" "
        "viewBox=\"0 0 64 64\"><rect width=\"64\" height=\"64\" fill=\"#ff0000\"/></svg>";
    const QString svgPath = m_home + QStringLiteral("/fixtures/absolute-icon.svg");
    QVERIFY(writeFile(svgPath, svgData));
    const QByteArray svgDesktop = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=DDBIconSvgDesktop\n"
        "Comment=DockDock SVG icon fixture\n"
        "Exec=/bin/true\n"
        "Icon=%1\n"
        "Categories=Utility;\n"
        "Terminal=false\n").arg(svgPath).toUtf8();
    QVERIFY(writeFile(desktopDir + QStringLiteral("/ddb-icon-svg.desktop"), svgDesktop));

    const QString fileUrl = QUrl::fromLocalFile(iconPath).toString();
    const QByteArray fileUrlDesktop = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=DDBIconFileUrlDesktop\n"
        "Comment=DockDock file URL icon fixture\n"
        "Exec=/bin/true\n"
        "Icon=%1\n"
        "Categories=Utility;\n"
        "Terminal=false\n").arg(fileUrl).toUtf8();
    QVERIFY(writeFile(desktopDir + QStringLiteral("/ddb-icon-fileurl.desktop"), fileUrlDesktop));
}

QString TestIcons::writeAppImageFixture(const QString &name, const QByteArray &squashfs)
{
    const QString path = m_applicationsDir + QLatin1Char('/') + name;
    if (!writeFile(path, makeAppImage(squashfs), true)) {
        return {};
    }
    return path;
}

void TestIcons::desktopAbsoluteIconAndMissingFallback()
{
    AppSearch search;
    const QVariantList present = search.search(QStringLiteral("DDBIconPresentDesktop"));
    QVariantMap presentMap;
    QVERIFY2(containsResult(present, QStringLiteral("DDBIconPresentDesktop"), &presentMap),
             "desktop fixture was not discovered through KService");
    const QString id = presentMap.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    QCOMPARE(presentMap.value(QStringLiteral("icon")).toString(),
             QStringLiteral("image://appicon/") + id);
    QVERIFY(AppIconStore::instance().contains(id));

    const QVariantList missing = search.search(QStringLiteral("DDBIconMissingDesktop"));
    QVariantMap missingMap;
    QVERIFY(containsResult(missing, QStringLiteral("DDBIconMissingDesktop"), &missingMap));
    QCOMPARE(missingMap.value(QStringLiteral("icon")).toString(), QString());
    QVERIFY(!AppIconStore::instance().contains(missingMap.value(QStringLiteral("id")).toString()));
}

void TestIcons::appImageDirectDirIconWithFragmentAndBlocks()
{
    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    builder.addFile(0, QStringLiteral(".DirIcon"), m_iconPng);
    const QByteArray squashfs = builder.build();
    const QString path = writeAppImageFixture(QStringLiteral("DDBDirectIconFixture.AppImage"), squashfs);
    QVERIFY(!path.isEmpty());

    AppSearch search;
    const QVariantList results = search.search(QStringLiteral("DDBDirectIconFixture"));
    QVariantMap map;
    QVERIFY(containsResult(results, QStringLiteral("DDBDirectIconFixture"), &map));
    const QString id = map.value(QStringLiteral("id")).toString();
    QVERIFY(!id.isEmpty());
    QCOMPARE(map.value(QStringLiteral("icon")).toString(),
             QStringLiteral("image://appicon/") + id);
    QVERIFY(AppIconStore::instance().contains(id));

    AppIconProvider provider;
    QSize size;
    const QPixmap pixmap = provider.requestPixmap(id, &size, QSize(64, 64));
    QVERIFY(!pixmap.isNull());
    QVERIFY(size.width() <= 64 && size.height() <= 64);
    QVERIFY(size.width() > 0 && size.height() > 0);

    const QImage extracted = AppImageIcon::extract(path);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), m_iconImage.size());
    QCOMPARE(extracted.pixelColor(3, 4), m_iconImage.pixelColor(3, 4));

    // Disk cache verification: cache file exists and a same-key lookup is
    // served from disk after clearing the memory cache, even if the source
    // file becomes unreadable/corrupt with the same size and timestamp.
    const QString cacheDir = AppImageIcon::cacheDirectory();
    QVERIFY(!cacheDir.isEmpty());
    const QStringList cachedFiles = QDir(cacheDir).entryList({QStringLiteral("*.png")}, QDir::Files);
    QVERIFY(!cachedFiles.isEmpty());

    const QFileInfo sourceInfo(path);
    const qint64 sourceSize = sourceInfo.size();
    const QDateTime sourceMtime = sourceInfo.lastModified();
    QFile source(path);
    QVERIFY(source.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(source.write(QByteArray(int(sourceSize), '\0')) == sourceSize);
    source.close();
    {
        QFile touch(path);
        QVERIFY(touch.open(QIODevice::ReadOnly));
        QVERIFY(touch.setFileTime(sourceMtime, QFileDevice::FileModificationTime));
        touch.close();
    }
    QCOMPARE(QFileInfo(path).size(), sourceSize);

    AppImageIcon::clearMemoryCache();
    const QImage cached = AppImageIcon::extract(path);
    QVERIFY(!cached.isNull());
    QCOMPARE(cached.size(), m_iconImage.size());
}

void TestIcons::appImageDirIconSymlinkAndCompressions()
{
    const QList<Compression> compressions = {
        Compression::None,
        Compression::Gzip,
        Compression::Zstd,
        Compression::Xz,
        Compression::Lz4,
    };

    int index = 0;
    for (Compression compression : compressions) {
        if (!compressionAvailable(compression)) {
            continue;
        }
        ++index;
        SquashfsBuilder builder(compression, true, 4096);
        const int sub = builder.addDir(0, QStringLiteral("share"));
        const int iconsDir = builder.addDir(sub, QStringLiteral("icons"));
        builder.addFile(iconsDir, QStringLiteral("app-icon.png"), m_iconPng);
        builder.addSymlink(0, QStringLiteral(".DirIcon"), QByteArray("share/icons/app-icon.png"));
        const QByteArray squashfs = builder.build();
        const QString name = QStringLiteral("DDBSymlinkIcon%1.AppImage").arg(index);
        const QString path = writeAppImageFixture(name, squashfs);
        QVERIFY(!path.isEmpty());

        const QImage extracted = AppImageIcon::extract(path);
        QVERIFY2(!extracted.isNull(), qPrintable(QStringLiteral("compression index %1").arg(index)));
        QCOMPARE(extracted.size(), m_iconImage.size());
        QCOMPARE(extracted.pixelColor(10, 20), m_iconImage.pixelColor(10, 20));

        AppSearch search;
        const QVariantList results = search.search(QStringLiteral("DDBSymlinkIcon%1").arg(index));
        QVariantMap map;
        const QString expectedName = QStringLiteral("DDBSymlinkIcon%1").arg(index);
        QVERIFY(containsResult(results, expectedName, &map));
        QVERIFY(map.value(QStringLiteral("icon")).toString().startsWith(QStringLiteral("image://appicon/")));
    }
    QVERIFY(index >= 2);
}

void TestIcons::appImageExtendedInodesAndMetadataCrossing8KiB()
{
    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    builder.setRootExtended(true);
    const int sub = builder.addDir(0, QStringLiteral("icons"), true);
    builder.addFile(sub, QStringLiteral("extended.png"), m_iconPng, true);
    builder.addSymlink(0, QStringLiteral(".DirIcon"), QByteArray("icons/extended.png"), true);

    // Long names make the root directory's raw directory data exceed 8 KiB,
    // forcing reads to span multiple directory metadata blocks.
    for (int i = 0; i < 48; ++i) {
        const QString longName = QStringLiteral("dummy-entry-%1-%2.txt")
                                     .arg(i)
                                     .arg(QString(180, QLatin1Char('x')));
        builder.addFile(0, longName, QByteArray("x"), false);
    }

    const QByteArray squashfs = builder.build();
    QVERIFY(squashfs.size() > 9000);
    const QString path = writeAppImageFixture(QStringLiteral("DDBExtendedIconFixture.AppImage"), squashfs);
    QVERIFY(!path.isEmpty());

    const QImage extracted = AppImageIcon::extract(path);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), m_iconImage.size());
    QCOMPARE(extracted.pixelColor(15, 25), m_iconImage.pixelColor(15, 25));

    AppSearch search;
    const QVariantList results = search.search(QStringLiteral("DDBExtendedIconFixture"));
    QVariantMap map;
    QVERIFY(containsResult(results, QStringLiteral("DDBExtendedIconFixture"), &map));
    QVERIFY(map.value(QStringLiteral("icon")).toString().startsWith(QStringLiteral("image://appicon/")));
}

void TestIcons::iconlessCorruptAndFakeAppImagesAreSafe()
{
    // A shell-script AppImage that must never be executed.
    const QByteArray script = QStringLiteral(
        "#!/bin/sh\nprintf 'executed' > '%1'\n").arg(m_markerPath).toUtf8();
    const QString fakePath = m_applicationsDir + QStringLiteral("/DDBFakeScriptFixture.AppImage");
    QVERIFY(writeFile(fakePath, script, true));
    QVERIFY(!QFile::exists(m_markerPath));

    // Truncated/corrupt ELF-like AppImage with a bogus SquashFS magic.
    QByteArray corrupt = makeMinimalElf64();
    corrupt.append(QByteArray::fromHex("6873717300000000"));
    const QString corruptPath = m_applicationsDir + QStringLiteral("/DDBCorruptFixture.AppImage");
    QVERIFY(writeFile(corruptPath, corrupt, true));

    // Valid SquashFS without any icon candidates.
    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    builder.addFile(0, QStringLiteral("readme.txt"), QByteArray("no icon here"));
    const QString iconlessPath = writeAppImageFixture(
        QStringLiteral("DDBIconlessFixture.AppImage"), builder.build());
    QVERIFY(!iconlessPath.isEmpty());

    QVERIFY(AppImageIcon::extract(fakePath).isNull());
    QVERIFY(AppImageIcon::extract(corruptPath).isNull());
    QVERIFY(AppImageIcon::extract(iconlessPath).isNull());
    QVERIFY(!QFile::exists(m_markerPath));

    AppSearch search;
    for (const QString &query : {QStringLiteral("DDBFakeScriptFixture"),
                                 QStringLiteral("DDBCorruptFixture"),
                                 QStringLiteral("DDBIconlessFixture")}) {
        const QVariantList results = search.search(query);
        QVariantMap map;
        QVERIFY2(containsResult(results, query, &map), qPrintable(query));
        QVERIFY(map.contains(QStringLiteral("icon")));
        QCOMPARE(map.value(QStringLiteral("icon")).toString(), QString());
    }
    QVERIFY(!QFile::exists(m_markerPath));
}

void TestIcons::symlinkEscapeAndCycleAreRejected()
{
    SquashfsBuilder escapeBuilder(Compression::Gzip, true, 4096);
    escapeBuilder.addFile(0, QStringLiteral("not-an-icon.txt"), QByteArray("x"));
    escapeBuilder.addSymlink(0, QStringLiteral(".DirIcon"),
                             QByteArray("../../../../etc/passwd"));
    const QString escapePath = writeAppImageFixture(
        QStringLiteral("DDBSymlinkEscape.AppImage"), escapeBuilder.build());
    QVERIFY(!escapePath.isEmpty());
    QVERIFY(AppImageIcon::extract(escapePath).isNull());

    SquashfsBuilder cycleBuilder(Compression::Gzip, true, 4096);
    cycleBuilder.addSymlink(0, QStringLiteral(".DirIcon"), QByteArray(".DirIcon"));
    const QString cyclePath = writeAppImageFixture(
        QStringLiteral("DDBSymlinkCycle.AppImage"), cycleBuilder.build());
    QVERIFY(!cyclePath.isEmpty());
    QVERIFY(AppImageIcon::extract(cyclePath).isNull());

    SquashfsBuilder chainBuilder(Compression::Gzip, true, 4096);
    chainBuilder.addFile(0, QStringLiteral("real.icon"), m_iconPng);
    QString previous = QStringLiteral("real.icon");
    for (int i = 0; i < 10; ++i) {
        const QString name = QStringLiteral("link%1").arg(i);
        chainBuilder.addSymlink(0, name, previous.toUtf8());
        previous = name;
    }
    chainBuilder.addSymlink(0, QStringLiteral(".DirIcon"), previous.toUtf8());
    const QString chainPath = writeAppImageFixture(
        QStringLiteral("DDBSymlinkChain.AppImage"), chainBuilder.build());
    QVERIFY(!chainPath.isEmpty());
    QVERIFY(AppImageIcon::extract(chainPath).isNull());
}

void TestIcons::sparseDirIconBlockIsRead()
{
    QByteArray data = m_iconPng;
    if (data.size() % 4096 != 0) {
        data.append(QByteArray(4096 - (data.size() % 4096), '\0'));
    }
    data.append(QByteArray(4096, '\0'));
    QCOMPARE(data.size() % 4096, 0);

    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    const int iconIndex = builder.addFile(0, QStringLiteral(".DirIcon"), data);
    builder.markSparseBlock(iconIndex, data.size() / 4096 - 1);
    const QString path = writeAppImageFixture(
        QStringLiteral("DDBSparseDirIcon.AppImage"), builder.build());
    QVERIFY(!path.isEmpty());

    const QImage extracted = AppImageIcon::extract(path);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), m_iconImage.size());
    QCOMPARE(extracted.pixelColor(5, 6), m_iconImage.pixelColor(5, 6));
}

void TestIcons::svgIconsLoadForDesktopAndAppImage()
{
    AppSearch search;
    const QVariantList results = search.search(QStringLiteral("DDBIconSvgDesktop"));
    QVariantMap map;
    QVERIFY(containsResult(results, QStringLiteral("DDBIconSvgDesktop"), &map));
    QVERIFY(!map.value(QStringLiteral("icon")).toString().isEmpty());
    AppIconProvider provider;
    QSize size;
    QVERIFY(!provider.requestPixmap(map.value(QStringLiteral("id")).toString(), &size,
                                     QSize(64, 64)).isNull());

    const QByteArray svgData =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\" "
        "viewBox=\"0 0 64 64\"><rect width=\"64\" height=\"64\" fill=\"#00ff00\"/></svg>";
    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    builder.addFile(0, QStringLiteral(".DirIcon"), svgData);
    const QString path = writeAppImageFixture(
        QStringLiteral("DDBSvgIcon.AppImage"), builder.build());
    QVERIFY(!path.isEmpty());

    const QImage extracted = AppImageIcon::extract(path);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), QSize(128, 128));
    QVERIFY(extracted.pixelColor(64, 64).alpha() > 0);

    const QVariantList imageResults = search.search(QStringLiteral("DDBSvgIcon"));
    QVERIFY(containsResult(imageResults, QStringLiteral("DDBSvgIcon"), &map));
    QVERIFY(!map.value(QStringLiteral("icon")).toString().isEmpty());
}

void TestIcons::diskNegativeCacheSkipsReparse()
{
    QByteArray corrupt = QByteArray(200000, '\0');
    QByteArray corruptPayload = QByteArray("not a squashfs payload");
    corrupt.replace(0, corruptPayload.size(), corruptPayload);
    const QString path = writeAppImageFixture(
        QStringLiteral("DDBNegativeCache.AppImage"), corrupt);
    QVERIFY(!path.isEmpty());

    const QFileInfo sourceInfo(path);
    const qint64 sourceSize = sourceInfo.size();
    const QDateTime sourceMtime = sourceInfo.lastModified();
    const QString cacheDir = AppImageIcon::cacheDirectory();
    QVERIFY(!cacheDir.isEmpty());
    const int noneBefore = QDir(cacheDir).entryList({QStringLiteral("*.none")}, QDir::Files).size();

    QVERIFY(AppImageIcon::extract(path).isNull());
    const int noneAfter = QDir(cacheDir).entryList({QStringLiteral("*.none")}, QDir::Files).size();
    QVERIFY(noneAfter > noneBefore);

    // Replace the negative-cached file with a valid AppImage of the same size
    // and timestamp. The .none marker must win without reparsing the file.
    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    builder.addFile(0, QStringLiteral(".DirIcon"), m_iconPng);
    QByteArray valid = makeAppImage(builder.build());
    QVERIFY(valid.size() <= sourceSize);
    valid.append(QByteArray(int(sourceSize - valid.size()), '\0'));
    QVERIFY(writeFile(path, valid, true));
    {
        QFile touch(path);
        QVERIFY(touch.open(QIODevice::ReadOnly));
        QVERIFY(touch.setFileTime(sourceMtime, QFileDevice::FileModificationTime));
        touch.close();
    }
    QCOMPARE(QFileInfo(path).size(), sourceSize);

    AppImageIcon::clearMemoryCache();
    QVERIFY(AppImageIcon::extract(path).isNull());
    AppImageIcon::clearMemoryCache();
    QVERIFY(AppImageIcon::extract(path).isNull());
}

void TestIcons::fileUrlIconValueResolves()
{
    AppSearch search;
    const QVariantList results = search.search(QStringLiteral("DDBIconFileUrlDesktop"));
    QVariantMap map;
    QVERIFY(containsResult(results, QStringLiteral("DDBIconFileUrlDesktop"), &map));
    QVERIFY(!map.value(QStringLiteral("icon")).toString().isEmpty());
    AppIconProvider provider;
    QSize size;
    QVERIFY(!provider.requestPixmap(map.value(QStringLiteral("id")).toString(), &size,
                                     QSize(64, 64)).isNull());

    SquashfsBuilder builder(Compression::Gzip, true, 4096);
    const int iconsDir = builder.addDir(0, QStringLiteral("share"));
    const int iconDir = builder.addDir(iconsDir, QStringLiteral("icons"));
    builder.addFile(iconDir, QStringLiteral("ddb.png"), m_iconPng);
    builder.addFile(0, QStringLiteral("ddb-fileurl.desktop"),
                    QByteArray("[Desktop Entry]\nIcon=file:///share/icons/ddb.png\n"));
    const QString path = writeAppImageFixture(
        QStringLiteral("DDBFileUrlIcon.AppImage"), builder.build());
    QVERIFY(!path.isEmpty());

    const QImage extracted = AppImageIcon::extract(path);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), m_iconImage.size());
    QCOMPARE(extracted.pixelColor(8, 9), m_iconImage.pixelColor(8, 9));
}

void TestIcons::directoryEntrySpecLimits()
{
    // A 256-byte entry name is valid per the SquashFS spec.
    SquashfsBuilder nameBuilder(Compression::Gzip, true, 4096);
    nameBuilder.addFile(0, QStringLiteral(".DirIcon"), m_iconPng);
    nameBuilder.addFile(0, QString(256, QLatin1Char('a')), QByteArray("x"));
    const QString namePath = writeAppImageFixture(
        QStringLiteral("DDBDirName256.AppImage"), nameBuilder.build());
    QVERIFY(!namePath.isEmpty());
    const QImage extracted = AppImageIcon::extract(namePath);
    QVERIFY(!extracted.isNull());
    QCOMPARE(extracted.size(), m_iconImage.size());
    QCOMPARE(extracted.pixelColor(4, 5), m_iconImage.pixelColor(4, 5));

    // The header count field is entries - 1; 257 entries (count 256) is invalid.
    SquashfsBuilder countBuilder(Compression::Gzip, true, 4096);
    countBuilder.addFile(0, QStringLiteral(".DirIcon"), m_iconPng);
    for (int i = 0; i < 256; ++i) {
        countBuilder.addSymlink(0, QStringLiteral("l%1").arg(i), QByteArray("x"));
    }
    const QString countPath = writeAppImageFixture(
        QStringLiteral("DDBDirCount257.AppImage"), countBuilder.build());
    QVERIFY(!countPath.isEmpty());
    QVERIFY(AppImageIcon::extract(countPath).isNull());
}

void TestIcons::appIconProviderRejectsInvalidIds()
{
    AppIconProvider provider;
    QSize size(10, 10);
    const QString hex64 = QString(64, QLatin1Char('a'));
    const QString validId = QStringLiteral("appimage:") + hex64;
    const QString validDesktopId = QStringLiteral("desktop:") + QString(64, QLatin1Char('b'));
    const QList<QString> invalidIds = {
        QString(),
        QStringLiteral("/etc/passwd"),
        QStringLiteral("../secret"),
        QStringLiteral(".."),
        QStringLiteral("foo/bar"),
        QStringLiteral("foo\\bar"),
        QStringLiteral("file:///etc/passwd"),
        QStringLiteral("desktop:deadbeef"),
        QStringLiteral("image://appicon/desktop:abc"),
        QStringLiteral("appimage:test1234"),
        QStringLiteral("appimage:") + QString(63, QLatin1Char('a')),
        QStringLiteral("appimage:") + QString(65, QLatin1Char('a')),
        QStringLiteral("appimage:") + QString(64, QLatin1Char('A')),
        validId + QLatin1Char('\n'),
        QStringLiteral("other:") + hex64,
    };
    for (const QString &id : invalidIds) {
        QVERIFY2(provider.requestPixmap(id, &size, QSize(64, 64)).isNull(), qPrintable(id));
    }

    AppIconStore::instance().clear();
    AppIconStore::instance().registerImage(QStringLiteral("../evil"), m_iconImage);
    QVERIFY(!AppIconStore::instance().contains(QStringLiteral("../evil")));
    QVERIFY(provider.requestPixmap(QStringLiteral("../evil"), &size, QSize(64, 64)).isNull());

    AppIconStore::instance().registerImage(validId, m_iconImage);
    AppIconStore::instance().registerImage(validDesktopId, m_iconImage);
    QVERIFY(AppIconStore::instance().contains(validId));
    QVERIFY(AppIconStore::instance().contains(validDesktopId));
    const QPixmap pixmap = provider.requestPixmap(validId, &size, QSize(64, 64));
    QVERIFY(!pixmap.isNull());
    QVERIFY(size.width() <= 64 && size.height() <= 64);

    // Registering a null image removes the existing entry.
    AppIconStore::instance().registerImage(validId, QImage());
    QVERIFY(!AppIconStore::instance().contains(validId));
    QVERIFY(provider.requestPixmap(validId, &size, QSize(64, 64)).isNull());
    QVERIFY(AppIconStore::instance().contains(validDesktopId));

    AppIconStore::instance().clear();
    QVERIFY(!AppIconStore::instance().contains(validDesktopId));
    QVERIFY(provider.requestPixmap(validDesktopId, &size, QSize(64, 64)).isNull());
}

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }

    QTemporaryDir temp;
    if (!temp.isValid()) {
        return 1;
    }

    const QString root = temp.path();
    const QString home = root + QStringLiteral("/home");
    const QString dataHome = root + QStringLiteral("/xdg-data");
    const QString configHome = root + QStringLiteral("/xdg-config");
    const QString cacheHome = root + QStringLiteral("/xdg-cache");
    const QString stateHome = root + QStringLiteral("/xdg-state");
    const QString runtimeDir = root + QStringLiteral("/xdg-runtime");
    const QString systemData = root + QStringLiteral("/xdg-system-data");
    const QString systemConfig = root + QStringLiteral("/xdg-system-config");

    const QStringList directories = {
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/.local/bin"),
        dataHome + QStringLiteral("/applications"),
        configHome + QStringLiteral("/menus"),
        cacheHome,
        stateHome,
        runtimeDir,
        systemData + QStringLiteral("/applications"),
        systemConfig + QStringLiteral("/menus"),
    };
    for (const QString &directory : directories) {
        if (!QDir().mkpath(directory)) {
            return 1;
        }
    }

    const QByteArray minimalApplicationsMenu =
        "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\"\n"
        "  \"http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd\">\n"
        "<Menu>\n"
        "  <Name>Applications</Name>\n"
        "  <DefaultAppDirs/>\n"
        "  <DefaultDirectoryDirs/>\n"
        "  <Include><All/></Include>\n"
        "</Menu>\n";
    if (!writeFile(systemConfig + QStringLiteral("/menus/applications.menu"),
                   minimalApplicationsMenu)) {
        return 1;
    }

    qunsetenv("XDG_MENU_PREFIX");
    qputenv("HOME", QFile::encodeName(home));
    qputenv("XDG_DATA_HOME", QFile::encodeName(dataHome));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(configHome));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(cacheHome));
    qputenv("XDG_STATE_HOME", QFile::encodeName(stateHome));
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(runtimeDir));
    qputenv("XDG_DATA_DIRS", QFile::encodeName(systemData));
    qputenv("XDG_CONFIG_DIRS", QFile::encodeName(systemConfig));

    QGuiApplication app(argc, argv);
    TestIcons test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_icons.moc"
