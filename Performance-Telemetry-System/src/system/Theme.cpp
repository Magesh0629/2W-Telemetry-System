#include "Theme.h"

namespace pts {

const Theme& theme(ThemeId id) {
  static constexpr Theme kThemes[themeCount()] = {
      // Dark / Cyan GT
      {
          "CYAN GT",
          rgb565(8, 11, 16),     // background  #080B10
          rgb565(15, 20, 29),    // panel       #0F141D
          rgb565(22, 30, 43),    // surface     #161E2B
          rgb565(42, 56, 77),    // border      #2A384D
          rgb565(244, 248, 255), // text        #F4F8FF
          rgb565(132, 150, 174), // muted       #8496AE
          rgb565(0, 229, 255),   // accent      #00E5FF
          rgb565(0, 78, 94),     // accentDim   #004E5E
          rgb565(56, 189, 248),  // cold        #38BDF8
          rgb565(255, 179, 0),   // warning     #FFB300
          rgb565(255, 45, 70),   // danger      #FF2D46
          rgb565(74, 20, 28),    // dangerDim   #4A141C
          rgb565(0, 230, 118),   // ok          #00E676
          rgb565(30, 41, 59)     // grid        #1E293B
      },
      // Race Red / Corsa
      {
          "CORSA RED",
          rgb565(10, 7, 8),      // background  #0A0708
          rgb565(20, 13, 15),    // panel       #140D0F
          rgb565(31, 20, 23),    // surface     #1F1417
          rgb565(64, 38, 44),    // border      #40262C
          rgb565(255, 245, 246), // text        #FFF5F6
          rgb565(168, 136, 142), // muted       #A8888E
          rgb565(255, 42, 60),   // accent      #FF2A3C
          rgb565(92, 18, 26),    // accentDim   #5C121A
          rgb565(56, 189, 248),  // cold        #38BDF8
          rgb565(255, 171, 0),   // warning     #FFAB00
          rgb565(255, 23, 68),   // danger      #FF1744
          rgb565(82, 16, 26),    // dangerDim   #52101A
          rgb565(34, 229, 138),  // ok          #22E58A
          rgb565(46, 29, 34)     // grid        #2E1D22
      },
      // BMW M Sport Blue
      {
          "M SPORT",
          rgb565(7, 11, 18),     // background  #070B12
          rgb565(13, 21, 34),    // panel       #0D1522
          rgb565(20, 31, 50),    // surface     #141F32
          rgb565(38, 59, 92),    // border      #263B5C
          rgb565(242, 247, 255), // text        #F2F7FF
          rgb565(132, 155, 189), // muted       #849BBD
          rgb565(28, 155, 255),  // accent      #1C9BFF
          rgb565(14, 58, 102),   // accentDim   #0E3A66
          rgb565(103, 232, 249), // cold        #67E8F9
          rgb565(255, 196, 0),   // warning     #FFC400
          rgb565(239, 35, 60),   // danger      #EF233C
          rgb565(78, 18, 30),    // dangerDim   #4E121E
          rgb565(16, 217, 129),  // ok          #10D981
          rgb565(28, 43, 68)     // grid        #1C2B44
      },
      // KTM Ready To Race Orange
      {
          "READY RACE",
          rgb565(11, 9, 7),      // background  #0B0907
          rgb565(21, 16, 12),    // panel       #15100C
          rgb565(33, 25, 19),    // surface     #211913
          rgb565(66, 48, 34),    // border      #423022
          rgb565(255, 248, 242), // text        #FFF8F2
          rgb565(171, 148, 129), // muted       #AB9481
          rgb565(255, 106, 0),   // accent      #FF6A00
          rgb565(94, 40, 0),     // accentDim   #5E2800
          rgb565(56, 189, 248),  // cold        #38BDF8
          rgb565(255, 204, 0),   // warning     #FFCC00
          rgb565(255, 38, 56),   // danger      #FF2638
          rgb565(82, 20, 24),    // dangerDim   #521418
          rgb565(46, 224, 125),  // ok          #2EE07D
          rgb565(48, 36, 27)     // grid        #30241B
      },
      // Night Vision Green
      {
          "NVG GREEN",
          rgb565(4, 8, 5),       // background  #040805
          rgb565(9, 18, 11),     // panel       #09120B
          rgb565(14, 28, 17),    // surface     #0E1C11
          rgb565(28, 56, 35),    // border      #1C3823
          rgb565(214, 255, 224), // text        #D6FFE0
          rgb565(98, 163, 115),  // muted       #62A373
          rgb565(43, 255, 99),   // accent      #2BFF63
          rgb565(14, 79, 32),    // accentDim   #0E4F20
          rgb565(52, 211, 153),  // cold        #34D399
          rgb565(234, 212, 32),  // warning     #EAD420
          rgb565(255, 64, 64),   // danger      #FF4040
          rgb565(72, 22, 22),    // dangerDim   #481616
          rgb565(43, 255, 99),   // ok          #2BFF63
          rgb565(20, 42, 26)     // grid        #142A1A
      }};

  return kThemes[static_cast<uint8_t>(id) % themeCount()];
}

}  // namespace pts
