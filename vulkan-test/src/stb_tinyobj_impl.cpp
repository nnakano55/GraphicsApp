// Single translation unit that emits the stb_image and tinyobjloader
// function bodies. Every other TU includes the headers as declarations only.
// Do NOT define these IMPLEMENTATION macros anywhere else, or the linker
// will report multiple-definition errors.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define TINYOBJLOADER_IMPLEMENTATION
#include <tiny_obj_loader.h>
