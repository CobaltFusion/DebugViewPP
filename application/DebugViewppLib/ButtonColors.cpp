#include "DebugViewppLib/ButtonColors.h"

namespace fusion {
namespace debugviewpp {

ButtonColors GetButtonColors(const ThemePalette& p, ButtonState state, bool isDefault)
{
    ButtonColors colors{p.buttonFace, p.buttonText, isDefault ? p.selectionBackground : p.separator};
    switch (state)
    {
    case ButtonState::Hot: colors.face = p.buttonFaceHot; break;
    case ButtonState::Pressed: colors.face = p.buttonFacePressed; break;
    case ButtonState::Disabled:
        colors.face = p.buttonFaceDisabled;
        colors.text = p.textDisabled;
        break;
    case ButtonState::Normal: break;
    }
    return colors;
}

} // namespace debugviewpp
} // namespace fusion
