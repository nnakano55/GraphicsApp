// Single translation unit that emits the stb_image and tinyobjloader
// function bodies. Every other TU includes the headers as declarations only.
// Do NOT define these IMPLEMENTATION macros anywhere else, or the linker
// will report multiple-definition errors.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// tinyobjloader's embedded fast_float marks functions constexpr under C++20
// that call its non-constexpr tinyobj_ff::distance(). GCC/Clang tolerate it;
// MSVC rejects it (C3615). Fall back to tinyobjloader's own float parser there.
#ifdef _MSC_VER
#define TINYOBJLOADER_DISABLE_FAST_FLOAT
#endif

#define TINYOBJLOADER_IMPLEMENTATION
#include <tiny_obj_loader.h>
