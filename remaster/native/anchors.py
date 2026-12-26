"""Carry projected X fractions through both OAM lists without changing DS draws."""

def observe_anchors(source):
    def hook(marker, replacement, count=1):
        nonlocal source
        if source.count(marker) != count:
            raise ValueError(f"Unexpected OAM producer: {marker}")
        source = source.replace(marker, replacement)
    marker = "void ResetOamBuffers(void) {"
    hook(marker, """
extern "C" void sd_reset_anchors();
extern "C" void sd_entries(int, int, int, int, unsigned);
extern "C" void sd_upload_anchor(unsigned, unsigned, const void *);
""" + marker + "\n    sd_reset_anchors();")
    marker = "    anchorColumn = (s32) ((((s64) anchorColumn * gInverseZoomX) + 0x800) >> 12) >> 12;"
    hook(marker, """    const unsigned subX = (unsigned)((((s64) anchorColumn * gInverseZoomX) + 0x800) >> 12) & 4095;
""" + marker)
    marker = "        AddMainOamEntriesUnscaled(entries, anchorColumn, anchorRow, flags, addend, listRecordIndex, optionBits);"
    hook(marker, """        const int first = gMainFirstNextIndex, second = gMainSecondNextIndex;
""" + marker + """
        sd_entries(first, gMainFirstNextIndex, second, (s16)gMainSecondNextIndex, subX);""")
    marker = "            gMainOamRecords[destIndex].mTileBits = gMainEntryPool[sourceIndex].mTileBits;"
    hook(marker, marker + """
            sd_upload_anchor(sourceIndex, destIndex, &gMainOamRecords[destIndex]);""", 2)
    return source
