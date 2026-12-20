#include "fileexplorerpro/duplicates.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>

namespace fep {

namespace {

// ---------------------------------------------------------------------------
// Self-contained SHA-256 implementation (public domain style, written for FEP)
// ---------------------------------------------------------------------------

class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        state_[0] = 0x6a09e667u; state_[1] = 0xbb67ae85u;
        state_[2] = 0x3c6ef372u; state_[3] = 0xa54ff53au;
        state_[4] = 0x510e527fu; state_[5] = 0x9b05688cu;
        state_[6] = 0x1f83d9abu; state_[7] = 0x5be0cd19u;
        buffer_size_ = 0;
        total_size_ = 0;
    }

    void update(const std::uint8_t* data, std::size_t len) {
        total_size_ += len;
        while (len > 0) {
            std::size_t to_copy = std::min(len, buffer_.size() - buffer_size_);
            std::memcpy(buffer_.data() + buffer_size_, data, to_copy);
            buffer_size_ += to_copy;
            data += to_copy;
            len -= to_copy;
            if (buffer_size_ == buffer_.size()) {
                transform(buffer_.data());
                buffer_size_ = 0;
            }
        }
    }

    std::array<std::uint8_t, 32> final() {
        std::uint64_t bit_len = total_size_ * 8;
        std::uint8_t pad = 0x80;
        update(&pad, 1);
        std::uint8_t zero = 0;
        while (buffer_size_ != 56) {
            update(&zero, 1);
        }
        std::uint8_t len_bytes[8];
        for (int i = 0; i < 8; ++i) {
            len_bytes[7 - i] = static_cast<std::uint8_t>(bit_len & 0xFF);
            bit_len >>= 8;
        }
        update(len_bytes, 8);

        std::array<std::uint8_t, 32> digest{};
        for (int i = 0; i < 8; ++i) {
            digest[i * 4 + 0] = static_cast<std::uint8_t>((state_[i] >> 24) & 0xFF);
            digest[i * 4 + 1] = static_cast<std::uint8_t>((state_[i] >> 16) & 0xFF);
            digest[i * 4 + 2] = static_cast<std::uint8_t>((state_[i] >> 8) & 0xFF);
            digest[i * 4 + 3] = static_cast<std::uint8_t>(state_[i] & 0xFF);
        }
        return digest;
    }

private:
    static std::uint32_t rotr(std::uint32_t x, int n) {
        return (x >> n) | (x << (32 - n));
    }

    void transform(const std::uint8_t* block) {
        static const std::uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
            0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
            0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
            0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
            0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
            0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
            0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
        };

        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(block[i * 4 + 0]) << 24) |
                   (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) |
                   (static_cast<std::uint32_t>(block[i * 4 + 3]));
        }
        for (int i = 16; i < 64; ++i) {
            std::uint32_t s0 = rotr(w[i-15], 7) ^ rotr(w[i-15], 18) ^ (w[i-15] >> 3);
            std::uint32_t s1 = rotr(w[i-2], 17) ^ rotr(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }

        std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        std::uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];

        for (int i = 0; i < 64; ++i) {
            std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            std::uint32_t ch = (e & f) ^ (~e & g);
            std::uint32_t temp1 = h + S1 + ch + K[i] + w[i];
            std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            std::uint32_t temp2 = S0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::uint32_t state_[8];
    std::array<std::uint8_t, 64> buffer_{};
    std::size_t buffer_size_ = 0;
    std::uint64_t total_size_ = 0;
};

std::string to_hex_lower(const std::uint8_t* data, std::size_t len) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(hex[(data[i] >> 4) & 0xF]);
        out.push_back(hex[data[i] & 0xF]);
    }
    return out;
}

void report_progress(const DuplicateFinder::Progress& progress,
                     std::uintmax_t files, std::uintmax_t dirs,
                     std::uintmax_t bytes, const Path& current) {
    if (progress) {
        ScanProgress p;
        p.files = files;
        p.directories = dirs;
        p.bytes = bytes;
        p.current_path = wide_to_utf8(current);
        progress(p);
    }
}

} // namespace

std::string DuplicateFinder::sha256_file(const Path& path, std::string& error) {
    error.clear();
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "Cannot open file: " + wide_to_utf8(path);
        return {};
    }

    Sha256 hasher;
    std::array<char, 65536> buffer{};
    while (file) {
        file.read(buffer.data(), buffer.size());
        std::streamsize count = file.gcount();
        if (count > 0) {
            hasher.update(reinterpret_cast<const std::uint8_t*>(buffer.data()),
                          static_cast<std::size_t>(count));
        }
    }
    if (file.bad()) {
        error = "Error while reading file: " + wide_to_utf8(path);
        return {};
    }

    auto digest = hasher.final();
    return to_hex_lower(digest.data(), digest.size());
}

std::vector<DuplicateGroup> DuplicateFinder::find(const Path& root, Progress progress,
                                                  const std::atomic_bool* cancelled,
                                                  std::string* error) const {
    if (error) error->clear();
    std::vector<DuplicateGroup> groups;

    std::error_code ec;
    if (!std::filesystem::exists(root, ec) || ec) {
        if (error) *error = "Root path does not exist: " + wide_to_utf8(root);
        return groups;
    }
    if (!std::filesystem::is_directory(root, ec)) {
        if (error) *error = "Root path is not a directory: " + wide_to_utf8(root);
        return groups;
    }

    // Pass 1: collect all files grouped by size
    std::multimap<std::uintmax_t, FileEntry> by_size;
    std::uintmax_t files_scanned = 0;
    std::uintmax_t dirs_scanned = 0;
    std::uintmax_t total_bytes = 0;

    std::function<void(const Path&)> scan_dir = [&](const Path& dir) {
        if (cancelled && cancelled->load()) return;

        std::error_code ec2;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec2)) {
            if (ec2) {
                if (error) *error = "Error iterating directory: " + ec2.message();
                return;
            }
            if (cancelled && cancelled->load()) return;

            const auto& dir_entry = entry;
            std::error_code ec3;
            if (dir_entry.is_directory(ec3) && !ec3) {
                ++dirs_scanned;
                scan_dir(dir_entry.path());
            } else if (dir_entry.is_regular_file(ec3) && !ec3) {
                FileEntry fe = entry_from_path(dir_entry.path());
                by_size.insert({fe.size, std::move(fe)});
                ++files_scanned;
                total_bytes += fe.size;
            }
        }
        report_progress(progress, files_scanned, dirs_scanned, total_bytes, dir);
    };

    scan_dir(root);

    if (cancelled && cancelled->load()) {
        if (error) *error = "Scan cancelled";
        return {};
    }

    // Pass 2: for sizes with more than one file, compute SHA-256
    // Build size -> count map first
    std::map<std::uintmax_t, std::size_t> size_counts;
    for (const auto& [size, entry] : by_size) {
        ++size_counts[size];
    }

    // Group by hash for candidate sizes
    std::map<std::string, DuplicateGroup> hash_groups;
    std::uintmax_t hashed_files = 0;

    for (const auto& [size, count] : size_counts) {
        if (count < 2) continue; // unique size, can't be duplicate
        if (cancelled && cancelled->load()) {
            if (error) *error = "Scan cancelled";
            return {};
        }

        // Collect all files of this size
        std::vector<FileEntry> candidates;
        auto range = by_size.equal_range(size);
        for (auto it = range.first; it != range.second; ++it) {
            candidates.push_back(it->second);
        }

        for (const auto& fe : candidates) {
            if (cancelled && cancelled->load()) {
                if (error) *error = "Scan cancelled";
                return {};
            }

            std::string hash_error;
            std::string hash = sha256_file(fe.path, hash_error);
            if (!hash_error.empty()) {
                // Skip files we can't hash but continue
                continue;
            }
            ++hashed_files;

            auto& group = hash_groups[hash];
            group.hash = hash;
            group.size = size;
            group.files.push_back(fe);
        }

        report_progress(progress, files_scanned, dirs_scanned, total_bytes, root);
    }

    // Filter to groups with 2+ files
    for (auto& [hash, group] : hash_groups) {
        if (group.files.size() >= 2) {
            // Sort files by path for deterministic output
            std::sort(group.files.begin(), group.files.end(),
                      [](const FileEntry& a, const FileEntry& b) {
                          return a.path < b.path;
                      });
            groups.push_back(std::move(group));
        }
    }

    // Sort groups by size descending (largest duplicates first)
    std::sort(groups.begin(), groups.end(),
              [](const DuplicateGroup& a, const DuplicateGroup& b) {
                  return a.size > b.size;
              });

    if (progress) {
        ScanProgress p;
        p.files = files_scanned;
        p.directories = dirs_scanned;
        p.bytes = total_bytes;
        p.current_path = wide_to_utf8(root);
        progress(p);
    }

    return groups;
}

} // namespace fep
