/**
 *    Name:         stb_truetype.c
 *    Description:  stb_truetype's implementation, in a translation unit of its own so satasset's code keeps its
 *                  warnings and stb_truetype builds with the ones it was written for (#695), as stb_image.c does.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

// stb_truetype.h is v1.26 as Sean Barrett published it (public domain, or MIT at the user's choice) with Dear
// ImGui's three fixes, each marked "[DEAR IMGUI]" (a CFF FDSelect with no match, a division by zero, an unused
// value), copied unchanged from xemu's subprojects/imgui/imstb_truetype.h (xemu-project/imgui at b911105f).
// satasset rasterizes the fonts of the game being built, files its author chose, so the header's warning about
// untrusted font files is the build's own input.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
