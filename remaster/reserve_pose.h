#pragma once
#include "power_art.h"
#include <QRect>
#include <optional>

// A2DE reserve motion is derived only from this lower LCD crop. The
// image digest covers the inner disc, including the paper behind the item.
struct ReservePose {
  std::optional<PowerArt::Id> kind;
  qreal scale;
  int rise;

  static ReservePose resolve(quint64 disc, const QRect &ink, bool flowerColors) {
    // Use one display scale for both mushrooms. The Mini spans 32 rows
    // at rest versus 48 for Super. Its bottom edge rests eight rows higher.
    if(blueShell(disc)) return motion(PowerArt::Shell,ink,40,51,36);
    if(miniMushroom(disc)) return motion(PowerArt::Mini,ink,48,47,32);
    if(superMushroom(disc)) return motion(PowerArt::Super,ink,48,55,40);
    if(partialFlower(disc)) return motion(PowerArt::Fire,ink,47,55,39);
    if(flowerColors) return {PowerArt::Fire,ink.height()/47.,0};
    return {std::nullopt,1.,0};
  }

private:
  static ReservePose motion(PowerArt::Id kind, const QRect &ink, qreal referenceHeight,
                            int baseline, int exitBottom) {
    // The top of a departing icon is clipped. Recover its position from
    // the last visible row and retain its resting size behind the rim.
    if(ink.top()==6 && ink.bottom()<=exitBottom)
      return {kind,kind==PowerArt::Mini ? 32./referenceHeight : 1.,baseline-ink.bottom()};
    return {kind,ink.height()/referenceHeight,0};
  }

  // Blue Shell reward, press and release. The last two clipped
  // silhouettes move up 15 and 31 rows from the resting baseline.
  static bool blueShell(quint64 disc) {
    switch(disc) {
    case 0x972367572018b9b0ULL:
    case 0x17d5676b644b09b4ULL:
    case 0x1d2c2e88f6c1db5fULL:
    case 0x642e82e897b2bce5ULL:
    case 0xa12868ded5a77860ULL:
    case 0x4b96bec894f40453ULL:
    case 0x2157993adbdd6d80ULL:
    case 0xa4ec3a3bea7a3615ULL:
    case 0xdc276311aceb16c8ULL:
    case 0xa9b9a11f0f0bdde5ULL:
    case 0xc1c5e3d3f8e94a45ULL:
    case 0xe313e529c523db4eULL:
    case 0xb84aff3a1affdf7ULL:
    case 0x82bc3e9491302876ULL:
    case 0xbbb5c5e7d349b6bcULL:
    case 0xcd6d77450d01b44dULL:
    case 0x2b4ab2c87617f6d7ULL:
    case 0x4f20674dc5b7c985ULL:
    case 0xb1796eef72e529c2ULL:
    case 0xb03ead5c44774ca0ULL:
    case 0x68c3c00067646992ULL:
    case 0x7a41a5e086b9dc9ULL:
    case 0x511c7cf7b4e4819ULL:
    case 0xad0e5b150a32527dULL:
    case 0x3dec1acd4f5fdfb9ULL:
    case 0xe695deae56113bbfULL:
    case 0x7a1489962154055bULL:
      return true;
    default: return false;
    }
  }

  // A2DE red Toad House reward and 1-2 touch release. Use the full
  // visible pattern so a Blue Shell cannot match by color alone.
  static bool miniMushroom(quint64 disc) {
    switch(disc) {
    case 0x45bafea15d4a769bULL:
    case 0x3ec3294e2e84d009ULL:
    case 0x6eb092e7bb62d123ULL:
    case 0x6130f8a49c7037bdULL:
    case 0x4f50fb5a599d965fULL:
    case 0xa4f6c88ef15d733bULL:
    case 0x147302f637c1b9a4ULL:
    case 0xbca8ec3bd7aa42e0ULL:
    case 0xd20dc7ce79146663ULL:
    case 0x87549042ca7eea30ULL:
    case 0x02962b0172e2265dULL:
    case 0x356fc1f63a1195f0ULL:
    case 0x01d77faf702cd0e9ULL:
    case 0xf0c358eaafbb9035ULL:
    case 0xa4fbb2456c6a1b5bULL:
    case 0x80e4554fd8368361ULL:
    case 0xed66f68ff39d9b40ULL:
    case 0xe8aa0cc09b5203b0ULL:
    case 0xf0b0f6e877666598ULL:
    case 0x9b2158359e0a19dcULL:
    case 0x897952e954e53940ULL:
    case 0xa500ee60f59d87d4ULL:
    case 0xbc5c42527ab8e932ULL:
    case 0x670e9ba0dc023ba8ULL:
    case 0x3b7b3cf3b3a40d83ULL:
    case 0xa7363a92f783a260ULL:
      return true;
    default: return false;
    }
  }

  // Match the displayed mushroom across the native size and clipping
  // changes. Its red cap alone cannot distinguish it from other items.
  static bool superMushroom(quint64 disc) {
    switch(disc) {
    // Arrival through the resting pose
    case 0x0fb4c6380f5c1fffULL:
    case 0x9bf84a81d57eb4c2ULL:
    case 0x9bf5d6eccb70e511ULL:
    case 0xd3114627bd612094ULL:
    case 0x2e4f551550eb0c91ULL:
    case 0x5273c2cef467d74fULL:
    case 0x51dc2bb9a7ae6502ULL:
    case 0xf685554b2a5a1e20ULL:
    case 0x897a71bafbf82ebdULL:
    case 0x540f8d96f483b2feULL:
    case 0x13be3ad1910aee90ULL:
    case 0xe2df90fab045cc80ULL:
    case 0xfeb51b7ca4c464a9ULL:
    case 0xdbfa728bce2268e5ULL:
    case 0x369a83535631bf02ULL:
    case 0x08c9bdc4937e9b33ULL:
    case 0x82362a15019f532aULL:
    case 0xbc14c4894006cea2ULL:
    case 0x7ec2e6ac7e4de50dULL:
    case 0x5c69cfa13501d52fULL:
    case 0xa208eb20fc343da0ULL:
    // Additional press sizes
    case 0x24aee371bb31737aULL:
    case 0x04a35734b4b633f4ULL:
    case 0x906a3041a5717fd8ULL:
    case 0xddbcfe6e4569f447ULL:
    // Departure
    case 0x2a03197290ecd73fULL:
    case 0xa143627ccb2e4d86ULL:
    case 0x1efb25e0e608bbe6ULL:
      return true;
    default: return false;
    }
  }

  // At the start and end of a reserve animation the visible fragment
  // lacks enough color for the full-size detector. Match the A2DE inner
  // disc, including paper, independently of the previous frame.
  static bool partialFlower(quint64 disc) {
    switch(disc) {
    case 0x046c82a15a78423dULL: // arrival at 3, 7, 11, 14 and 18 pixels
    case 0xa8e4494f555456c2ULL:
    case 0x6b7a81d59341cbf7ULL:
    case 0x4fb0d7d68c4a46b4ULL:
    case 0xccbc5f40c96c199dULL:
    case 0x59198ba06ce53ee4ULL: // three stages of departure through the rim
    case 0x3014098d11e33dfeULL:
    case 0xaf35e3b7b64cdf10ULL:
      return true;
    default: return false;
    }
  }
};
