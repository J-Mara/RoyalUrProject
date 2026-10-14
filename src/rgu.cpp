#include "rgu.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#include "solver.h"

namespace ur {

namespace {

uint32_t readBE32(const unsigned char* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

double readBEDouble(const unsigned char* p) {
    uint64_t bits = 0;
    for (int i = 0; i < 8; ++i) bits = bits << 8 | p[i];
    double v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}

// Their enumeration of middle-column states: occupants 0, 1, 2 in lexicographic order,
// first tile in the highest bits, at most 7 pieces per side.
struct WarCompression {
    std::array<int, 1 << 16> rank;
    WarCompression() {
        rank.fill(-1);
        int next = 0;
        loop(7, 7, 0, 7, next);
    }
    void loop(int light, int dark, int state, int index, int& next) {
        for (int occ = 0; occ < 3; ++occ) {
            int l = light - (occ == 2), d = dark - (occ == 1);
            if (l < 0 || d < 0) continue;
            int ns = state << 2 | occ;
            if (index == 0) rank[size_t(ns)] = next++;
            else loop(l, d, ns, index - 1, next);
        }
    }
};

const WarCompression& war() {
    static WarCompression w;
    return w;
}

uint32_t safeLane(uint16_t board) {
    static const int kSquares[6] = {4, 3, 2, 1, 14, 13};
    uint32_t bits = 0;
    for (int i = 0; i < 6; ++i)
        if (board >> (kSquares[i] - 1) & 1) bits |= 1u << i;
    return bits;
}

}  // namespace

uint32_t rguKey(const State& s) {
    int state = 0;
    for (int sq = 5; sq <= 12; ++sq) state = state << 2 | (s.has(0, sq) ? 2 : s.has(1, sq) ? 1 : 0);
    uint32_t w = uint32_t(war().rank[size_t(state)]);
    return safeLane(s.board[1]) | w << 6 | safeLane(s.board[0]) << 19 | uint32_t(s.waiting[1]) << 25 |
           uint32_t(s.waiting[0]) << 28;
}

int importRgu(const Indexer& ix, const std::string& rguPath, const std::string& outDir) {
    int fd = ::open(rguPath.c_str(), O_RDONLY);
    struct stat st;
    if (fd < 0 || ::fstat(fd, &st) != 0) {
        std::perror(rguPath.c_str());
        return 1;
    }
    size_t size = size_t(st.st_size);
    auto* data = static_cast<const unsigned char*>(::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (data == MAP_FAILED) {
        std::perror("mmap");
        return 1;
    }
    if (std::memcmp(data, "RGU", 3) != 0 || data[3] != 0) {
        std::fprintf(stderr, "not a version-0 RGU file\n");
        return 1;
    }
    size_t pos = 8 + readBE32(data + 4);
    std::string header(reinterpret_cast<const char*>(data + 8), pos - 8);
    if (header.find("\"value_type\":\"f64\"") == std::string::npos ||
        header.find("\"paths\":\"bell\"") == std::string::npos ||
        header.find("\"start_pieces\":7") == std::string::npos) {
        std::fprintf(stderr, "expected an f64 Finkel (bell path, 7 pieces) table; header: %s\n", header.c_str());
        return 1;
    }
    uint32_t maps = readBE32(data + pos);
    if (maps != 1) {
        std::fprintf(stderr, "expected 1 map, found %u\n", maps);
        return 1;
    }
    size_t n = readBE32(data + pos + 4);
    const unsigned char* keys = data + pos + 8;
    const unsigned char* values = keys + 4 * n;
    if (size_t(values + 8 * n - data) != size) {
        std::fprintf(stderr, "unexpected file size\n");
        return 1;
    }
    std::printf("%s: %zu entries\n", rguPath.c_str(), n);

    auto find = [&](uint32_t key) -> long {
        size_t lo = 0, hi = n;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            uint32_t k = readBE32(keys + 4 * mid);
            if (k < key) lo = mid + 1;
            else hi = mid;
        }
        return lo < n && readBE32(keys + 4 * lo) == key ? long(lo) : -1;
    };

    ::mkdir(outDir.c_str(), 0755);
    Solver out(ix);
    long missing = 0, found = 0;
    for (int x = 1; x <= kPieces; ++x)
        for (int y = 1; y <= kPieces; ++y) {
            std::vector<double>& v = out.values(x, y);
            v.assign(ix.classSize(x, y), 0.0);
            ix.forEach(x, y, [&](uint32_t i, const State& s) {
                long at = find(rguKey(s));
                if (at < 0) {
                    if (++missing <= 5)
                        std::fprintf(stderr, "missing: %s %s %d %d\n", formatSquares(s.board[0]).c_str(),
                                     formatSquares(s.board[1]).c_str(), s.waiting[0], s.waiting[1]);
                    return;
                }
                ++found;
                v[i] = readBEDouble(values + 8 * size_t(at)) / 100.0;
            });
            out.save(outDir, x, y);
            v.clear();
            v.shrink_to_fit();
        }
    ::munmap(const_cast<unsigned char*>(data), size);
    ::close(fd);
    std::printf("%ld of our states found, %ld missing; %zu table entries unused "
                "(positions where the opponent has already won)\n",
                found, missing, n - size_t(found));
    return missing ? 1 : 0;
}

}  // namespace ur
