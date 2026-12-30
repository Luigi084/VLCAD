#pragma once
#include <cstddef>

namespace blend {

// Scène vide écrite par Blender 4.0 (template/), compressée (deflate).
extern const size_t kTemplateSize, kTemplatePacked;
extern const unsigned char kTemplate[];

} // namespace blend
