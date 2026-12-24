#pragma once

#include "raylib.h"

namespace cp14::ui::theme {

// Mirrors the tokens in web/theme.css so the HUD and the browser shell read as one system.
inline constexpr Color bg{7, 11, 15, 255};
inline constexpr Color bgDeep{4, 7, 10, 255};
inline constexpr Color surface{13, 20, 27, 255};
inline constexpr Color surfaceRaised{18, 28, 38, 255};
inline constexpr Color border{36, 50, 64, 255};
inline constexpr Color borderStrong{53, 73, 91, 255};
inline constexpr Color text{232, 238, 242, 255};
inline constexpr Color textMuted{147, 164, 178, 255};
inline constexpr Color textFaint{109, 126, 140, 255};
inline constexpr Color amber{255, 176, 0, 255};
inline constexpr Color amberStrong{255, 194, 51, 255};
inline constexpr Color onAmber{23, 16, 6, 255};
inline constexpr Color danger{229, 72, 77, 255};
inline constexpr Color focusBlue{123, 212, 255, 255};

inline constexpr float textXs = 12.0f;
inline constexpr float textSm = 14.0f;
inline constexpr float textBase = 16.0f;
inline constexpr float textLg = 20.0f;
inline constexpr float textXl = 28.0f;
inline constexpr float text2xl = 40.0f;
inline constexpr float text3xl = 56.0f;

inline constexpr float radiusSm = 2.0f;

}  // namespace cp14::ui::theme
