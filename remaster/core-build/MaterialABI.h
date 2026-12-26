#pragma once

namespace singledeck {
// Version 1 of the optional singledeck_set_materials_v1 C entry point.
// The caller owns the array and byte ranges only for the synchronous call.
// A null array detaches the client. A non-null array with zero entries
// explicitly opts into native rendering for unresolved cartridge assets.
struct MaterialUpload {
    unsigned style, page, polygon;
    const unsigned char *image;
    unsigned bytes;
    const unsigned char *palette;
    unsigned colors;
};
using SetMaterials = unsigned (*)(const MaterialUpload*,unsigned);
}
