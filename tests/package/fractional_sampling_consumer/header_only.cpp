#include "render_core/software_renderer.h"

int main() {
    jellyframe::DisplayCommand command(jellyframe::DisplayCommandType::Image);
    command.sampling_rect = {1, 2, 3, 4};
    return command.sampling_rect.width == 3 &&
        JELLYFRAME_RENDER_CORE_FRACTIONAL_SAMPLING_API_VERSION == 1 ? 0 : 1;
}
