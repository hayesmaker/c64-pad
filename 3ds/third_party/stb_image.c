/* stb_image (public domain, https://github.com/nothings/stb, v2.34 at
   21866938dc8288aec83f31bb02e655a0d3847cd7): tracing pictures. Built on
   its own without -Werror, as third-party code. */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#include "stb_image.h"
