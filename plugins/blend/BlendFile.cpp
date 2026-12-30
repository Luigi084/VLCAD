#include "BlendFile.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <memory>

#include "Inflate.h"
#include "Text.h"
#include "zstd/zstd.h"

namespace blend {
namespace {

constexpr size_t kMaxSize = size_t(8) << 30;   // garde-fou contre un fichier compressé piégé

[[noreturn]] void damaged(const std::string& detail) {
    throw FormatError{trf("Fichier Blender abîmé ou d'une version inconnue (%1).", {detail})};
}

std::string unzstd(std::string_view in) {
    const std::unique_ptr<ZSTD_DStream, size_t (*)(ZSTD_DStream*)> s(ZSTD_createDStream(), ZSTD_freeDStream);
    std::string out, chunk(ZSTD_DStreamOutSize(), '\0');
    ZSTD_inBuffer src{in.data(), in.size(), 0};
    size_t state = 0;
    while (src.pos < src.size || state != 0) {
        ZSTD_outBuffer dst{chunk.data(), chunk.size(), 0};
        const size_t before = src.pos;
        state = ZSTD_decompressStream(s.get(), &dst, &src);
        if (ZSTD_isError(state) || out.size() + dst.pos > kMaxSize) throw FormatError{tr("Fichier compressé illisible.")};
        if (dst.pos == 0 && src.pos == before) throw FormatError{tr("Fichier compressé illisible.")};   // tronqué
        out.append(chunk.data(), dst.pos);
    }
    return out;
}

std::string gunzip(std::string_view in) {
    const auto at = [&](size_t i) { return i < in.size() ? uint8_t(in[i]) : 0; };
    const int flags = at(3);
    size_t p = 10;
    if (flags & 4) p += 2 + size_t(at(p) | at(p + 1) << 8);
    for (const int f : {8, 16})
        if (flags & f) {   // nom, commentaire
            while (p < in.size() && in[p]) ++p;
            ++p;
        }
    if (flags & 2) p += 2;
    std::string out;
    if (p >= in.size() || !inflate(in.substr(p), kMaxSize, out)) throw FormatError{tr("Fichier compressé illisible.")};
    return out;
}

} // namespace

uint64_t BlendFile::raw(std::string_view d, size_t at, size_t bytes) const {
    if (at > d.size() || bytes > d.size() - at) damaged("offset");
    uint64_t v = 0;
    for (size_t i = 0; i < bytes; ++i) v |= uint64_t(uint8_t(d[at + i])) << (8 * (m_big ? bytes - 1 - i : i));
    return v;
}

double BlendFile::read(std::string_view d, size_t at, const std::string& type) const {
    if (type == "float") return double(std::bit_cast<float>(uint32_t(raw(d, at, 4))));
    if (type == "double") return std::bit_cast<double>(raw(d, at, 8));
    if (type == "int") return int32_t(raw(d, at, 4));
    if (type == "short") return int16_t(raw(d, at, 2));
    if (type == "ushort") return double(raw(d, at, 2));
    if (type == "char" || type == "uchar") return double(raw(d, at, 1));
    if (type == "int8_t") return int8_t(raw(d, at, 1));
    if (type == "int64_t") return double(int64_t(raw(d, at, 8)));
    if (const auto it = m_sizes.find(type); it != m_sizes.end() && (it->second == 1 || it->second == 2 || it->second == 4 || it->second == 8))
        return double(raw(d, at, it->second));
    damaged(type);
}

BlendFile::BlendFile(std::string data) : m_data(std::move(data)) {
    const auto starts = [&](std::string_view s) { return m_data.compare(0, s.size(), s) == 0; };
    if (starts("\x28\xB5\x2F\xFD")) m_data = unzstd(m_data);
    else if (starts("\x1F\x8B")) m_data = gunzip(m_data);
    if (!starts("BLENDER") || m_data.size() < 32) throw FormatError{tr("Ce n'est pas un fichier Blender.")};
    // « BLENDER_v279 » : taille des pointeurs, ordre des octets, version. Blender 5 : « BLENDER17-01v0500 ».
    size_t p = 12;
    bool large = false;
    if (m_data[7] == '_' || m_data[7] == '-') {
        m_ptr = m_data[7] == '_' ? 4 : 8;
        m_big = m_data[8] == 'V';
        m_version = std::atoi(m_data.substr(9, 3).c_str());
    } else {
        p = size_t(std::atoi(m_data.substr(7, 2).c_str()));
        if (p != 17 || m_data.substr(9, 4) != "-01v") damaged(m_data.substr(7, 10));
        large = true;
        m_version = std::atoi(m_data.substr(13, 4).c_str());
    }

    const std::string_view d(m_data);
    const size_t head = large ? 32 : 16 + m_ptr;
    std::vector<uint32_t> types;
    std::string_view dna;
    size_t owner = 0;
    while (p + head <= d.size()) {
        Block b;
        const std::string_view h = d.substr(p, head);
        for (size_t i = 0; i < 4; ++i) b.code = b.code << 8 | uint8_t(h[i]);
        uint64_t length = 0;
        uint32_t type = 0;
        if (large) {
            type = uint32_t(raw(h, 4, 4));
            b.address = raw(h, 8, 8);
            length = raw(h, 16, 8);
            b.count = size_t(raw(h, 24, 8));
        } else {
            length = raw(h, 4, 4);
            b.address = raw(h, 8, m_ptr);
            type = uint32_t(raw(h, 8 + m_ptr, 4));
            b.count = size_t(raw(h, 12 + m_ptr, 4));
        }
        p += head;
        if (b.code == 0x454E4442) break;   // ENDB
        if (length > d.size() - p) damaged("bloc");
        b.data = d.substr(p, size_t(length));
        p += size_t(length);
        if (b.code == 0x444E4131) {        // DNA1
            dna = b.data;
            continue;
        }
        if (b.code != 0x44415441) owner = m_blocks.size();   // pas DATA : nouveau bloc principal
        b.owner = owner;
        if (b.address) m_byAddress.emplace(b.address, m_blocks.size());
        m_blocks.push_back(b);
        types.push_back(type);
    }
    if (dna.empty()) damaged("DNA");
    readDna(dna);
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (types[i] < m_structs.size()) m_blocks[i].type = &m_structs[types[i]];
}

void BlendFile::readDna(std::string_view d) {
    size_t p = 4;   // « SDNA »
    const auto section = [&](std::string_view tag) {
        p = (p + 3) / 4 * 4;
        if (d.substr(std::min(p, d.size()), 4) != tag) damaged("DNA " + std::string(tag));
        p += 4;
    };
    const auto strings = [&] {
        const size_t n = size_t(raw(d, p, 4));
        p += 4;
        if (n > d.size()) damaged("DNA");
        std::vector<std::string> v(n);
        for (std::string& s : v) {
            const size_t e = d.find('\0', p);
            if (e == std::string_view::npos) damaged("DNA");
            s = d.substr(p, e - p);
            p = e + 1;
        }
        return v;
    };
    section("NAME");
    const std::vector<std::string> names = strings();
    section("TYPE");
    const std::vector<std::string> types = strings();
    section("TLEN");
    std::vector<size_t> sizes(types.size());
    for (size_t& s : sizes) { s = size_t(raw(d, p, 2)); p += 2; }
    for (size_t i = 0; i < types.size(); ++i) m_sizes[types[i]] = sizes[i];
    section("STRC");
    const size_t n = size_t(raw(d, p, 4));
    p += 4;
    if (n > d.size()) damaged("DNA");
    m_structs.resize(n);
    for (Struct& s : m_structs) {
        const size_t t = size_t(raw(d, p, 2)), nf = size_t(raw(d, p + 2, 2));
        p += 4;
        if (t >= types.size()) damaged("DNA");
        s.name = types[t];
        s.size = sizes[t];
        size_t offset = 0;
        for (size_t i = 0; i < nf; ++i, p += 4) {
            const size_t ft = size_t(raw(d, p, 2)), fn = size_t(raw(d, p + 2, 2));
            if (ft >= types.size() || fn >= names.size()) damaged("DNA");
            std::string name = names[fn];
            Field f;
            f.type = types[ft];
            f.offset = offset;
            f.pointer = name[0] == '*' || name[0] == '(';   // « (*fonction)() » : un pointeur aussi
            for (size_t b = name.find('['); b != std::string::npos; b = name.find('[', b + 1)) f.count *= size_t(std::max(0, std::atoi(name.c_str() + b + 1)));
            name.erase(std::min(name.find('['), name.size()));
            name.erase(0, std::min(name.find_first_not_of("*("), name.size()));
            offset += f.count * (f.pointer ? m_ptr : sizes[ft]);
            s.fields.emplace(std::move(name), std::move(f));
        }
    }
    for (const Struct& s : m_structs) m_byName.emplace(s.name, &s);
}

const BlendFile::Block* BlendFile::find(uint64_t address, size_t owner) const {
    if (!address) return nullptr;
    const Block* other = nullptr;
    const auto [a, b] = m_byAddress.equal_range(address);
    for (auto it = a; it != b; ++it) {
        const Block& k = m_blocks[it->second];
        if (k.owner == owner) return &k;
        if (!other || k.owner == it->second) other = &k;   // de préférence un bloc principal
    }
    return other;
}

BlendFile::View BlendFile::view(const Block& b, size_t index) const {
    return b.type ? viewAs(b, b.type->name, index) : View();
}

BlendFile::View BlendFile::viewAs(const Block& b, const std::string& type, size_t index) const {
    const auto it = m_byName.find(type);
    if (it == m_byName.end() || !it->second->size || index >= b.data.size() / it->second->size) return {};
    return View(this, it->second, b.data.substr(index * it->second->size, it->second->size), b.owner);
}

const BlendFile::Struct* BlendFile::structure(const std::string& type) const {
    const auto it = m_byName.find(type);
    return it == m_byName.end() ? nullptr : it->second;
}

size_t BlendFile::sizeOf(const std::string& type) const {
    const auto it = m_sizes.find(type);
    return it == m_sizes.end() ? 0 : it->second;
}

const BlendFile::Field* BlendFile::View::find(const std::string& field) const {
    if (!m_t) return nullptr;
    const auto it = m_t->fields.find(field);
    return it == m_t->fields.end() ? nullptr : &it->second;
}

double BlendFile::View::number(const std::string& field, size_t index) const {
    const Field* f = find(field);
    if (!f || f->pointer || index >= f->count) return 0;
    return m_f->read(m_d, f->offset + index * m_f->sizeOf(f->type), f->type);
}

uint64_t BlendFile::View::pointer(const std::string& field) const {
    const Field* f = find(field);
    return f && f->pointer ? m_f->raw(m_d, f->offset, m_f->m_ptr) : 0;
}

std::string BlendFile::View::text(const std::string& field) const {
    const Field* f = find(field);
    if (!f || f->pointer || f->offset + f->count > m_d.size()) return {};
    const std::string_view s = m_d.substr(f->offset, f->count);
    return std::string(s.substr(0, s.find('\0')));
}

BlendFile::View BlendFile::View::sub(const std::string& field) const {
    const Field* f = find(field);
    if (!f || f->pointer) return {};
    const auto it = m_f->m_byName.find(f->type);
    if (it == m_f->m_byName.end() || f->offset + it->second->size > m_d.size()) return {};
    return View(m_f, it->second, m_d.substr(f->offset, it->second->size), m_owner);
}

const BlendFile::Block* BlendFile::View::target(const std::string& field) const { return m_f ? m_f->find(pointer(field), m_owner) : nullptr; }

BlendFile::View BlendFile::View::follow(const std::string& field) const {
    const Block* b = target(field);
    return b ? m_f->view(*b) : View();
}

} // namespace blend
