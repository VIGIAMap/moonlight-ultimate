#include "qrcodeprovider.h"

#include <QColor>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

// ISO/IEC 18004 Table 9 - Error Correction Level M, Versions 1..10
struct QrVersionSpec {
    int version;
    int totalDataCodewords;
    int ecCodewordsPerBlock;
    int g1Blocks;
    int g1DataCw;
    int g2Blocks;
    int g2DataCw;
    int maxByteLen; // byte-mode capacity (4 mode + 8/16 count + 8*n <= totalDataCodewords*8)
};

constexpr std::array<QrVersionSpec, 10> kVersionSpecs = {{
    { 1,  16, 10, 1, 16, 0,  0,  14 },
    { 2,  28, 16, 1, 28, 0,  0,  26 },
    { 3,  44, 26, 1, 44, 0,  0,  42 },
    { 4,  64, 18, 2, 32, 0,  0,  62 },
    { 5,  86, 24, 2, 43, 0,  0,  84 },
    { 6, 108, 16, 4, 27, 0,  0, 106 },
    { 7, 124, 18, 4, 31, 0,  0, 122 },
    { 8, 154, 22, 2, 38, 2, 39, 152 },
    { 9, 182, 22, 3, 36, 2, 37, 180 },
    {10, 216, 26, 4, 43, 1, 44, 213 },
}};

// ISO/IEC 18004 Annex E - Alignment pattern center coordinates
std::vector<int> alignmentCentersForVersion(int version)
{
    switch (version) {
    case 1:  return {};
    case 2:  return {6, 18};
    case 3:  return {6, 22};
    case 4:  return {6, 26};
    case 5:  return {6, 30};
    case 6:  return {6, 34};
    case 7:  return {6, 22, 38};
    case 8:  return {6, 24, 42};
    case 9:  return {6, 26, 46};
    case 10: return {6, 28, 50};
    default: return {};
    }
}

// GF(256) multiply modulo x^8 + x^4 + x^3 + x^2 + 1 (0x11D)
uint8_t gfMul(uint8_t x, uint8_t y)
{
    uint8_t z = 0;
    for (int i = 7; i >= 0; --i) {
        z = static_cast<uint8_t>((z << 1) ^ ((z >> 7) * 0x11D));
        z ^= static_cast<uint8_t>(((y >> i) & 1) * x);
    }
    return z;
}

std::vector<uint8_t> rsComputeDivisor(int degree)
{
    std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
    result.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (size_t j = 0; j < result.size(); ++j) {
            result[j] = gfMul(result[j], root);
            if (j + 1 < result.size()) {
                result[j] ^= result[j + 1];
            }
        }
        root = gfMul(root, 0x02);
    }
    return result;
}

std::vector<uint8_t> rsComputeRemainder(const std::vector<uint8_t>& data,
                                        const std::vector<uint8_t>& divisor)
{
    std::vector<uint8_t> result(divisor.size(), 0);
    for (uint8_t b : data) {
        const uint8_t factor = static_cast<uint8_t>(b ^ result[0]);
        result.erase(result.begin());
        result.push_back(0);
        for (size_t i = 0; i < divisor.size(); ++i) {
            result[i] ^= gfMul(divisor[i], factor);
        }
    }
    return result;
}

class BitBuffer
{
public:
    void appendBits(uint32_t value, int len)
    {
        for (int i = len - 1; i >= 0; --i) {
            m_bits.push_back(((value >> i) & 1U) != 0);
        }
    }

    size_t size() const { return m_bits.size(); }

    std::vector<uint8_t> toBytes() const
    {
        const size_t byteCount = (m_bits.size() + 7) / 8;
        std::vector<uint8_t> out(byteCount, 0);
        for (size_t i = 0; i < m_bits.size(); ++i) {
            if (m_bits[i]) {
                out[i / 8] |= static_cast<uint8_t>(1U << (7 - (i % 8)));
            }
        }
        return out;
    }

private:
    std::vector<bool> m_bits;
};

class QrMatrix
{
public:
    explicit QrMatrix(int version)
        : m_version(version)
        , m_size(version * 4 + 17)
        , m_modules(static_cast<size_t>(m_size * m_size), false)
        , m_isFunction(static_cast<size_t>(m_size * m_size), false)
    {
    }

    int size() const { return m_size; }

    bool module(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= m_size || y >= m_size) {
            return false;
        }
        return m_modules[static_cast<size_t>(y * m_size + x)];
    }

    void setFunctionModule(int x, int y, bool dark)
    {
        if (x < 0 || y < 0 || x >= m_size || y >= m_size) {
            return;
        }
        const size_t idx = static_cast<size_t>(y * m_size + x);
        m_modules[idx] = dark;
        m_isFunction[idx] = true;
    }

    void drawFunctionPatterns()
    {
        // Timing patterns
        for (int i = 0; i < m_size; ++i) {
            setFunctionModule(6, i, (i % 2) == 0);
            setFunctionModule(i, 6, (i % 2) == 0);
        }

        // Finder patterns + 1-module white separators
        drawFinderPattern(3, 3);
        drawFinderPattern(m_size - 4, 3);
        drawFinderPattern(3, m_size - 4);

        // Alignment patterns
        const std::vector<int> pos = alignmentCentersForVersion(m_version);
        const int numAlign = static_cast<int>(pos.size());
        for (int i = 0; i < numAlign; ++i) {
            for (int j = 0; j < numAlign; ++j) {
                if ((i == 0 && j == 0) ||
                    (i == 0 && j == numAlign - 1) ||
                    (i == numAlign - 1 && j == 0)) {
                    continue; // skip overlaps with finder patterns
                }
                drawAlignmentPattern(pos[static_cast<size_t>(i)], pos[static_cast<size_t>(j)]);
            }
        }

        // Reserve format info (filled later per mask)
        drawFormatBits(0);
        // Dark module
        setFunctionModule(8, 4 * m_version + 9, true);
        // Version info for versions >= 7
        drawVersionBits();
    }

    void drawFormatBits(int mask)
    {
        // Error Correction Level M format indicator bits = 00 (0)
        constexpr int ecFormatBits = 0;
        const int data = (ecFormatBits << 3) | (mask & 0x7);
        int rem = data;
        for (int i = 0; i < 10; ++i) {
            rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        }
        const int bits = ((data << 10) | rem) ^ 0x5412;

        // First copy (top-left)
        for (int i = 0; i <= 5; ++i) {
            setFunctionModule(8, i, ((bits >> i) & 1) != 0);
        }
        setFunctionModule(8, 7, ((bits >> 6) & 1) != 0);
        setFunctionModule(8, 8, ((bits >> 7) & 1) != 0);
        setFunctionModule(7, 8, ((bits >> 8) & 1) != 0);
        for (int i = 9; i < 15; ++i) {
            setFunctionModule(14 - i, 8, ((bits >> i) & 1) != 0);
        }

        // Second copy (top-right and bottom-left)
        for (int i = 0; i < 8; ++i) {
            setFunctionModule(m_size - 1 - i, 8, ((bits >> i) & 1) != 0);
        }
        for (int i = 8; i < 15; ++i) {
            setFunctionModule(8, m_size - 15 + i, ((bits >> i) & 1) != 0);
        }
        setFunctionModule(8, m_size - 8, true);
    }

    void drawCodewords(const std::vector<uint8_t>& codewords)
    {
        size_t bitIndex = 0;
        const size_t totalBits = codewords.size() * 8;

        for (int right = m_size - 1; right >= 1; right -= 2) {
            if (right == 6) {
                right = 5; // skip vertical timing pattern column
            }
            for (int vert = 0; vert < m_size; ++vert) {
                for (int j = 0; j < 2; ++j) {
                    const int x = right - j;
                    const bool upward = ((right + 1) & 2) == 0;
                    const int y = upward ? (m_size - 1 - vert) : vert;
                    const size_t idx = static_cast<size_t>(y * m_size + x);
                    if (!m_isFunction[idx] && bitIndex < totalBits) {
                        const bool dark = ((codewords[bitIndex >> 3] >> (7 - (bitIndex & 7))) & 1) != 0;
                        m_modules[idx] = dark;
                        ++bitIndex;
                    }
                }
            }
        }
    }

    void applyMask(int mask)
    {
        for (int y = 0; y < m_size; ++y) {
            for (int x = 0; x < m_size; ++x) {
                const size_t idx = static_cast<size_t>(y * m_size + x);
                if (m_isFunction[idx]) {
                    continue;
                }
                bool invert = false;
                switch (mask) {
                case 0: invert = ((x + y) % 2) == 0; break;
                case 1: invert = (y % 2) == 0; break;
                case 2: invert = (x % 3) == 0; break;
                case 3: invert = ((x + y) % 3) == 0; break;
                case 4: invert = ((x / 3 + y / 2) % 2) == 0; break;
                case 5: invert = ((x * y) % 2 + (x * y) % 3) == 0; break;
                case 6: invert = (((x * y) % 2 + (x * y) % 3) % 2) == 0; break;
                case 7: invert = (((x + y) % 2 + (x * y) % 3) % 2) == 0; break;
                default: break;
                }
                if (invert) {
                    m_modules[idx] = !m_modules[idx];
                }
            }
        }
    }

    int penaltyScore() const
    {
        int score = 0;

        // Rule 1: adjacent modules in row/col in same color (N >= 5)
        for (int y = 0; y < m_size; ++y) {
            bool runColor = false;
            int runLen = 0;
            for (int x = 0; x < m_size; ++x) {
                const bool c = module(x, y);
                if (x == 0 || c != runColor) {
                    runColor = c;
                    runLen = 1;
                } else {
                    ++runLen;
                    if (runLen == 5) {
                        score += 3;
                    } else if (runLen > 5) {
                        score += 1;
                    }
                }
            }
        }
        for (int x = 0; x < m_size; ++x) {
            bool runColor = false;
            int runLen = 0;
            for (int y = 0; y < m_size; ++y) {
                const bool c = module(x, y);
                if (y == 0 || c != runColor) {
                    runColor = c;
                    runLen = 1;
                } else {
                    ++runLen;
                    if (runLen == 5) {
                        score += 3;
                    } else if (runLen > 5) {
                        score += 1;
                    }
                }
            }
        }

        // Rule 2: 2x2 blocks of same color
        for (int y = 0; y < m_size - 1; ++y) {
            for (int x = 0; x < m_size - 1; ++x) {
                const bool c = module(x, y);
                if (c == module(x + 1, y) &&
                    c == module(x, y + 1) &&
                    c == module(x + 1, y + 1)) {
                    score += 3;
                }
            }
        }

        // Rule 3: finder-like 1:1:3:1:1 patterns with 4-module white side
        auto checkFinderLike = [](const std::array<int, 7>& runs) -> int {
            const int total = runs[1] + runs[2] + runs[3] + runs[4] + runs[5];
            if (total < 7) {
                return 0;
            }
            const int n = runs[1];
            const bool ratioOk = n > 0 &&
                                 runs[2] == n &&
                                 runs[3] == 3 * n &&
                                 runs[4] == n &&
                                 runs[5] == n;
            if (!ratioOk) {
                return 0;
            }
            int found = 0;
            if (runs[0] >= 4 * n) found += 40;
            if (runs[6] >= 4 * n) found += 40;
            return found;
        };

        auto scoreLine = [&](bool horizontal, int fixed) {
            std::array<int, 7> runHist = {0, 0, 0, 0, 0, 0, 0};
            auto pushRun = [&](int len) {
                if (runHist[0] == 0) {
                    runHist[0] = m_size;
                }
                for (int i = 0; i < 6; ++i) {
                    runHist[static_cast<size_t>(i)] = runHist[static_cast<size_t>(i + 1)];
                }
                runHist[6] = len;
            };
            bool curColor = false;
            int runLen = 0;
            for (int i = 0; i < m_size; ++i) {
                const bool c = horizontal ? module(i, fixed) : module(fixed, i);
                if (i == 0) {
                    curColor = c;
                    runLen = 1;
                } else if (c == curColor) {
                    ++runLen;
                } else {
                    pushRun(runLen);
                    if (!curColor) {
                        score += checkFinderLike(runHist);
                    }
                    curColor = c;
                    runLen = 1;
                }
            }
            pushRun(runLen);
            if (!curColor) {
                score += checkFinderLike(runHist);
            } else {
                pushRun(m_size);
                score += checkFinderLike(runHist);
            }
        };
        for (int i = 0; i < m_size; ++i) {
            scoreLine(true, i);
            scoreLine(false, i);
        }

        // Rule 4: balance of dark and light modules
        int darkCount = 0;
        for (bool m : m_modules) {
            if (m) {
                ++darkCount;
            }
        }
        const int totalModules = m_size * m_size;
        const int k = (std::abs(darkCount * 20 - totalModules * 10) + totalModules - 1) / totalModules - 1;
        if (k > 0) {
            score += k * 10;
        }
        return score;
    }

private:
    void drawFinderPattern(int cx, int cy)
    {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                const int x = cx + dx;
                const int y = cy + dy;
                if (x >= 0 && x < m_size && y >= 0 && y < m_size) {
                    setFunctionModule(x, y, dist != 2 && dist != 4);
                }
            }
        }
    }

    void drawAlignmentPattern(int cx, int cy)
    {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                setFunctionModule(cx + dx, cy + dy, dist != 1);
            }
        }
    }

    void drawVersionBits()
    {
        if (m_version < 7) {
            return;
        }
        int rem = m_version;
        for (int i = 0; i < 12; ++i) {
            rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
        }
        const int bits = (m_version << 12) | rem;
        for (int i = 0; i < 18; ++i) {
            const bool dark = ((bits >> i) & 1) != 0;
            const int a = m_size - 11 + (i % 3);
            const int b = i / 3;
            setFunctionModule(a, b, dark);
            setFunctionModule(b, a, dark);
        }
    }

    int m_version;
    int m_size;
    std::vector<bool> m_modules;
    std::vector<bool> m_isFunction;
};

std::vector<uint8_t> buildCodewords(const QByteArray& payload, const QrVersionSpec& spec)
{
    BitBuffer bits;
    // Byte mode indicator: 0100
    bits.appendBits(0x4, 4);
    // Character count indicator: 8 bits for V1-V9, 16 bits for V10+
    const int countBits = (spec.version <= 9) ? 8 : 16;
    bits.appendBits(static_cast<uint32_t>(payload.size()), countBits);
    for (int i = 0; i < payload.size(); ++i) {
        bits.appendBits(static_cast<uint8_t>(payload.at(i)), 8);
    }

    const size_t dataCapacityBits = static_cast<size_t>(spec.totalDataCodewords) * 8;
    const int terminatorLen = static_cast<int>(std::min<size_t>(4, dataCapacityBits - bits.size()));
    bits.appendBits(0, terminatorLen);
    bits.appendBits(0, static_cast<int>((8 - (bits.size() % 8)) % 8));

    std::vector<uint8_t> data = bits.toBytes();
    uint8_t padByte = 0xEC;
    while (static_cast<int>(data.size()) < spec.totalDataCodewords) {
        data.push_back(padByte);
        padByte = (padByte == 0xEC) ? 0x11 : 0xEC;
    }

    // Split into RS blocks and compute EC codewords
    const std::vector<uint8_t> rsDiv = rsComputeDivisor(spec.ecCodewordsPerBlock);
    const int totalBlocks = spec.g1Blocks + spec.g2Blocks;
    std::vector<std::vector<uint8_t>> dataBlocks;
    std::vector<std::vector<uint8_t>> ecBlocks;
    dataBlocks.reserve(static_cast<size_t>(totalBlocks));
    ecBlocks.reserve(static_cast<size_t>(totalBlocks));

    size_t offset = 0;
    for (int b = 0; b < totalBlocks; ++b) {
        const int blockLen = (b < spec.g1Blocks) ? spec.g1DataCw : spec.g2DataCw;
        std::vector<uint8_t> block(data.begin() + static_cast<ptrdiff_t>(offset),
                                   data.begin() + static_cast<ptrdiff_t>(offset + static_cast<size_t>(blockLen)));
        offset += static_cast<size_t>(blockLen);
        ecBlocks.push_back(rsComputeRemainder(block, rsDiv));
        dataBlocks.push_back(std::move(block));
    }

    // Interleave data codewords, then EC codewords
    std::vector<uint8_t> interleaved;
    interleaved.reserve(static_cast<size_t>(spec.totalDataCodewords + totalBlocks * spec.ecCodewordsPerBlock));
    const int maxDataCw = std::max(spec.g1DataCw, spec.g2DataCw);
    for (int i = 0; i < maxDataCw; ++i) {
        for (int b = 0; b < totalBlocks; ++b) {
            if (i < static_cast<int>(dataBlocks[static_cast<size_t>(b)].size())) {
                interleaved.push_back(dataBlocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
            }
        }
    }
    for (int i = 0; i < spec.ecCodewordsPerBlock; ++i) {
        for (int b = 0; b < totalBlocks; ++b) {
            interleaved.push_back(ecBlocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
        }
    }
    return interleaved;
}

} // namespace

QrCodeImageProvider::QrCodeImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage QrCodeImageProvider::encodeToImage(const QByteArray& utf8Payload, int scale, int quietZone)
{
    if (utf8Payload.isEmpty()) {
        return QImage();
    }

    const QrVersionSpec* chosen = nullptr;
    for (const QrVersionSpec& spec : kVersionSpecs) {
        if (utf8Payload.size() <= spec.maxByteLen) {
            chosen = &spec;
            break;
        }
    }
    if (!chosen) {
        return QImage(); // exceeds V10 EC-M capacity (213 bytes)
    }

    const std::vector<uint8_t> codewords = buildCodewords(utf8Payload, *chosen);

    QrMatrix base(chosen->version);
    base.drawFunctionPatterns();
    base.drawCodewords(codewords);

    int bestMask = 0;
    int bestPenalty = 0x7FFFFFFF;
    QrMatrix bestMatrix(chosen->version);
    for (int mask = 0; mask < 8; ++mask) {
        QrMatrix candidate = base;
        candidate.applyMask(mask);
        candidate.drawFormatBits(mask);
        const int p = candidate.penaltyScore();
        if (p < bestPenalty) {
            bestPenalty = p;
            bestMask = mask;
            bestMatrix = std::move(candidate);
        }
    }
    Q_UNUSED(bestMask);

    const int safeScale = std::max(1, scale);
    const int safeQuiet = std::max(4, quietZone);
    const int modCount = bestMatrix.size();
    const int totalMods = modCount + 2 * safeQuiet;
    const int imgPx = totalMods * safeScale;

    QImage img(imgPx, imgPx, QImage::Format_RGB32);
    img.fill(Qt::white);

    const QRgb black = qRgb(0, 0, 0);
    for (int my = 0; my < modCount; ++my) {
        for (int mx = 0; mx < modCount; ++mx) {
            if (!bestMatrix.module(mx, my)) {
                continue;
            }
            const int px0 = (mx + safeQuiet) * safeScale;
            const int py0 = (my + safeQuiet) * safeScale;
            for (int dy = 0; dy < safeScale; ++dy) {
                QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(py0 + dy));
                for (int dx = 0; dx < safeScale; ++dx) {
                    line[px0 + dx] = black;
                }
            }
        }
    }
    return img;
}

QImage QrCodeImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    const QString decoded = QUrl::fromPercentEncoding(id.toUtf8());
    const QByteArray payload = decoded.toUtf8();

    int scale = 8;
    if (requestedSize.width() > 0 && requestedSize.height() > 0) {
        const int target = std::min(requestedSize.width(), requestedSize.height());
        // Pick approximate module scale >= 4 for crisp rendering
        const int approxMods = (payload.size() > 120 ? 57 : 41) + 8;
        scale = std::max(4, target / approxMods);
    }

    QImage img = encodeToImage(payload, scale, 4);
    if (img.isNull()) {
        img = QImage(160, 160, QImage::Format_RGB32);
        img.fill(Qt::white);
    }
    if (size) {
        *size = img.size();
    }
    return img;
}
