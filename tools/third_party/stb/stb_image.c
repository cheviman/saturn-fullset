/**
 *    Name:         stb_image.c
 *    Description:  stb_image's implementation, in a translation unit of its own so satasset's code keeps
 *                  its warnings and stb_image builds with the ones it was written for (#33).
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

// stb_image.h is v2.27 as Sean Barrett published it (public domain, or MIT at the user's choice),
// copied unchanged from xemu's ui/thirdparty/stb_image. Only PNG is built: it is the one source format
// the SDK converts (satasset).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
