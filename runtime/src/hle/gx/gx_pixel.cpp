// gx_pixel.cpp - Pixel Processing, Blending, and Fog
#include "gx_internal.h"

// Aurora defines the EFB peeks and pokes with C linkage, but this header has no extern "C" guard of its own.
extern "C" {
#include <dolphin/gx/GXCpu2Efb.h>
}

// ============================================================================
// Blend Mode
// ============================================================================

extern "C" void GX__SetBlendMode_8017277c(uint32_t t, uint32_t s, uint32_t d, uint32_t op) {
    GX_DEFER_CALL(GX__SetBlendMode_8017277c, t, s, d, op);
    GXSetBlendMode(static_cast<GXBlendMode>(t), static_cast<GXBlendFactor>(s),
                   static_cast<GXBlendFactor>(d), static_cast<GXLogicOp>(op));
}
PPC_NATIVE_OVERRIDE_VOID(805CFE00, GX__SetBlendMode_8017277c, (uint32_t t, uint32_t s, uint32_t d, uint32_t op), (t, s, d, op));

extern "C" void GX__SetColorUpdate_801727cc(uint32_t en) {
    GX_DEFER_CALL(GX__SetColorUpdate_801727cc, en);
    GXSetColorUpdate(static_cast<GXBool>(en));
}
PPC_NATIVE_OVERRIDE_VOID(805CFE50, GX__SetColorUpdate_801727cc, (uint32_t en), (en));

extern "C" void GX__SetAlphaUpdate_801727f8(uint32_t en) {
    GX_DEFER_CALL(GX__SetAlphaUpdate_801727f8, en);
    GXSetAlphaUpdate(static_cast<GXBool>(en));
}
PPC_NATIVE_OVERRIDE_VOID(805CFE80, GX__SetAlphaUpdate_801727f8, (uint32_t en), (en));

// ============================================================================
// Z Buffer
// ============================================================================

extern "C" void GX__SetZMode_80172824(uint32_t ce, uint32_t f, uint32_t ue) {
    GX_DEFER_CALL(GX__SetZMode_80172824, ce, f, ue);
    GXSetZMode(static_cast<GXBool>(ce), static_cast<GXCompare>(f), static_cast<GXBool>(ue));
}
PPC_NATIVE_OVERRIDE_VOID(805CFEB0, GX__SetZMode_80172824, (uint32_t ce, uint32_t f, uint32_t ue), (ce, f, ue));

extern "C" void GX__SetZCompLoc_80172858(uint32_t bt) {
    GX_DEFER_CALL(GX__SetZCompLoc_80172858, bt);
    GXSetZCompLoc(static_cast<GXBool>(bt));
}
PPC_NATIVE_OVERRIDE_VOID(805CFEF0, GX__SetZCompLoc_80172858, (uint32_t bt), (bt));

// ============================================================================
// Pixel Format and Dither
// ============================================================================

extern "C" void GX__SetPixelFmt_80172888(uint32_t pf, uint32_t zf) {
    GX_DEFER_CALL(GX__SetPixelFmt_80172888, pf, zf);
    GXSetPixelFmt(static_cast<GXPixelFmt>(pf), static_cast<GXZFmt16>(zf));
}
PPC_NATIVE_OVERRIDE_VOID(805CFF20, GX__SetPixelFmt_80172888, (uint32_t pf, uint32_t zf), (pf, zf));

extern "C" void GX__SetDither_80172930(uint32_t d) {
    GX_DEFER_CALL(GX__SetDither_80172930, d);
    GXSetDither(static_cast<GXBool>(d));
}
PPC_NATIVE_OVERRIDE_VOID(805CFFD0, GX__SetDither_80172930, (uint32_t d), (d));

extern "C" void GX__SetDstAlpha_8017295c(uint32_t en, uint32_t a) {
    GX_DEFER_CALL(GX__SetDstAlpha_8017295c, en, a);
    GXSetDstAlpha(static_cast<GXBool>(en), static_cast<u8>(a));
}
PPC_NATIVE_OVERRIDE_VOID(805D0000, GX__SetDstAlpha_8017295c, (uint32_t en, uint32_t a), (en, a));

// ============================================================================
// Fog and Alpha Compare
// ============================================================================

extern "C" void GX__SetFog_801722cc(uint32_t t, float sz, float ez, float nz, float fz, uint32_t cp) {
    const GXColor color = DecodeGxColor(Memory::Read32(cp));
    GxWorker::Run([=] { GXSetFog((GXFogType)t, sz, ez, nz, fz, color); });
}
PPC_NATIVE_OVERRIDE_VOID(805CFAC0, GX__SetFog_801722cc, (uint32_t t, float sz, float ez, float nz, float fz, uint32_t cp), (t, sz, ez, nz, fz, cp));

extern "C" void GX__SetAlphaCompare_80172088(uint32_t c0, uint32_t r0, uint32_t op, uint32_t c1, uint32_t r1) {
    GX_DEFER_CALL(GX__SetAlphaCompare_80172088, c0, r0, op, c1, r1);
    g_alphaCompareValid = true;
    GXSetAlphaCompare((GXCompare)c0, (u8)r0, (GXAlphaOp)op, (GXCompare)c1, (u8)r1);
}
PPC_NATIVE_OVERRIDE_VOID(805CF860, GX__SetAlphaCompare_80172088, (uint32_t c0, uint32_t r0, uint32_t op, uint32_t c1, uint32_t r1), (c0, r0, op, c1, r1));

extern "C" void GX__SetZTexture_801720c0(uint32_t op, uint32_t f, uint32_t b) {
    GX_DEFER_CALL(GX__SetZTexture_801720c0, op, f, b); GXSetZTexture((GXZTexOp)op, (GXTexFmt)f, b); }
PPC_NATIVE_OVERRIDE_VOID(805CF8A0, GX__SetZTexture_801720c0, (uint32_t op, uint32_t f, uint32_t b), (op, f, b));

// ============================================================================
// Culling and Clipping
// ============================================================================

extern "C" void GX__SetCullMode_8016f3b8(uint32_t m) {
    GX_DEFER_CALL(GX__SetCullMode_8016f3b8, m);
    GXSetCullMode(static_cast<GXCullMode>(m));
}
PPC_NATIVE_OVERRIDE_VOID(805CCA20, GX__SetCullMode_8016f3b8, (uint32_t m), (m));

extern "C" void GX__SetCoPlanar_8016f3e0(uint32_t en) {
    GX_DEFER_CALL(GX__SetCoPlanar_8016f3e0, en); GXSetCoPlanar((GXBool)en); }
PPC_NATIVE_OVERRIDE_VOID(805CCA50, GX__SetCoPlanar_8016f3e0, (uint32_t en), (en));

extern "C" void GX__SetClipMode_8017351c(uint32_t m) {
    GX_DEFER_CALL(GX__SetClipMode_8017351c, m); GXSetClipMode((GXClipMode)m); }
PPC_NATIVE_OVERRIDE_VOID(805D09A0, GX__SetClipMode_8017351c, (uint32_t m), (m));

// GXSetFogRangeAdj(enable, center, table): the table is ten big-endian u16, read now (the worker runs later).
extern "C" void GX__SetFogRangeAdj_805cfcf0(uint32_t enable, uint32_t center, uint32_t tp) {
    GXFogAdjTable table{};
    if (tp) {
        for (int i = 0; i < 10; ++i) table.r[i] = Memory::Read16(tp + 2u * i);
    }
    GxWorker::Run([enable, center, table, tp]() mutable {
        GXSetFogRangeAdj(static_cast<GXBool>(enable), static_cast<u16>(center), tp ? &table : nullptr);
    });
}
PPC_NATIVE_OVERRIDE_VOID(805CFCF0, GX__SetFogRangeAdj_805cfcf0, (uint32_t enable, uint32_t center, uint32_t tp), (enable, center, tp));

extern "C" void GX__PokeAlphaRead_805cc130(uint32_t mode) {
    GxWorker::Run([mode] { GXPokeAlphaRead(static_cast<GXAlphaReadMode>(mode)); });
}
PPC_NATIVE_OVERRIDE_VOID(805CC130, GX__PokeAlphaRead_805cc130, (uint32_t mode), (mode));

// EFB peeks answer at once with what Aurora has drawn so far (the Star Bits pointer and talk balloons read depth).
extern "C" void GX__PeekARGB_805cc250(uint32_t x, uint32_t y, uint32_t out) {
    GX_SYNC_INLINE();
    u32 value = 0;
    GXPeekARGB(static_cast<u16>(x), static_cast<u16>(y), &value);
    if (out) Memory::Write32(out, value);
}
PPC_NATIVE_OVERRIDE_VOID(805CC250, GX__PeekARGB_805cc250, (uint32_t x, uint32_t y, uint32_t out), (x, y, out));

extern "C" void GX__PeekZ_805cc270(uint32_t x, uint32_t y, uint32_t out) {
    GX_SYNC_INLINE();
    u32 value = 0;
    GXPeekZ(static_cast<u16>(x), static_cast<u16>(y), &value);
    if (out) Memory::Write32(out, value);
}
PPC_NATIVE_OVERRIDE_VOID(805CC270, GX__PeekZ_805cc270, (uint32_t x, uint32_t y, uint32_t out), (x, y, out));
