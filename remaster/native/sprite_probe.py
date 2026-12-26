"""Observe sprite ownership at the exact stores used by the pinned raster."""

def observe(code):
    def inject(marker, replacement):
        nonlocal code
        if code.count(marker) != 1:
            raise ValueError(f"Unexpected sprite hook {marker}")
        code = code.replace(marker, replacement)

    marker = "static u8 obj_mosaic[256];"
    inject(marker, """
// Like obj_attr, these are scratch buffers for the serial 2D scanline.
static u8 sdWinner[MARGIN + 256 + MARGIN];
static int sdSlot;
static bool sdTracking;
static void sdNoteSprite(int y, int i, const Sprite &s, const u8 *oam, const u16 *palette, u32 base) {
    auto &entry = sd::materials()->objects.slotsById[i];
    if (entry.status == 2) return;
    const bool first = !entry.status;
    const int16_t transform[] = {s.pa,s.pb,s.pc,s.pd};
    if (first) {
        entry.status = 1;
        entry.overlaps = 0;
        entry.width = s.w;
        entry.height = s.h;
        entry.x = s.x;
        entry.fractionX = sd::spriteFraction(i,oam+8*i);
        memcpy(entry.matrix,transform,sizeof transform);
        memcpy(entry.attr,oam+8*i,sizeof entry.attr);
        memcpy(entry.palette,palette,sizeof entry.palette);
        memset(entry.lines,0,sizeof entry.lines);
    } else if (memcmp(entry.attr,oam+8*i,sizeof entry.attr) ||
               entry.fractionX != sd::spriteFraction(i,oam+8*i) ||
               (s.affine && memcmp(entry.matrix,transform,sizeof transform)) ||
               memcmp(entry.palette,palette,sizeof entry.palette)) {
        entry.status = 2;
        return;
    }
    for (int n = 0; n < s.w*s.h; n+=64) {
        const u8 *tile=obj_ptr(0,base+n);
        if (first) memcpy(entry.pixels+n,tile,64);
        else if (memcmp(entry.pixels+n,tile,64)) {
            entry.status=2;
            return;
        }
    }
    entry.lines[y/32] |= 1u << (y%32);
}
""" + marker)
    marker = "        obj_colour[MARGIN + x] = (u16) c, obj_attr[MARGIN + x] = (u8) attr;"
    inject(marker, """
        if (sdTracking) {
            if (obj_attr[MARGIN+x]&OBJ_ON) sd::materials()->objects.slotsById[sdSlot].overlaps=1;
            sdWinner[MARGIN+x]=sdSlot;
        }
""" + marker)
    marker = "        u8 *f = obj_attr + MARGIN + x;"
    inject(marker, marker + """
        if (sdTracking) {
            // The native OBJ line holds one winner. Do not erase a
            // sprite which would expose a discarded lower OBJ.
            unsigned overlap=_mm_movemask_epi8(_mm_slli_epi16(
                _mm_and_si128(on,_mm_loadl_epi64((const __m128i*)f)),1))&255;
            if (x<0) overlap &= 255u << -x;
            if (x>248) overlap &= 255u >> (x-248);
            if (overlap) sd::materials()->objects.slotsById[sdSlot].overlaps=1;
            auto *ids=(__m128i *)(sdWinner+MARGIN+x);
            _mm_storel_epi64(ids,select(on,_mm_set1_epi8((char)sdSlot),_mm_loadl_epi64(ids)));
        }""")
    marker = "    if (mosaic) memset(obj_mosaic, 0, 256);"
    inject(marker, marker + """
    sdTracking = !e && sd::materials() && !mosaic && (dispcnt==0xc8211f3d || dispcnt==0xc821173d);
    if (!e && sd::materials() && mosaic)
        for(auto &slot:sd::materials()->objects.slotsById) slot.status=2;""")
    marker = "        int ly = (y - s.y) & 0xff, attr = s.prio | OBJ_ON;"
    inject(marker, marker + """
        sdSlot=i;
        if (sdTracking && (!s.eight || s.mode || s.mosaic || s.w>32 || s.h>32))
            sd::materials()->objects.slotsById[i].status=2;""")
    marker = "            const u16 *pal = o.ext ? o.ext + s.pal * 256 : o.pal;"
    inject(marker, marker + """
            if (sdTracking && !s.mode && !s.mosaic && s.w<=32 && s.h<=32)
                sdNoteSprite(y,i,s,g.oam,pal,base);""")
    marker = "                tiles->blend[y] = bldcnt;"
    inject(marker, marker + """
                auto &out=tiles->objects.rows[y];
                for(int x=0;x<256;++x) {
                    const bool ink=top_a[x]==16;
                    unsigned bgTag=ink?sec_a[x]:top_a[x];
                    int priority=(bgTag==2 || bgTag==4 || bgTag==8)
                        ? (record->cnt[__builtin_ctz(bgTag)]&3) : 4;
                    // BG0 wins ties against other BGs but loses ties to OBJ.
                    bool polygon=has3d && (win_mask[x]&1) && (record->cnt[0]&3)<=priority;
                    out.layer[x]=bgTag | (polygon?64:0);
                    out.rgb[x]=ink?rgb6(sec_c[x]):0;
                    out.limit[x]=(win_mask[x]&16)?priority+1:0;
                    out.rank[x]=512;
                    if (sprites && (obj_attr[MARGIN+x]&OBJ_ON) && (win_mask[x]&16))
                        out.rank[x]=128*(obj_attr[MARGIN+x]&3)+sdWinner[MARGIN+x];
                }""")
    return code
