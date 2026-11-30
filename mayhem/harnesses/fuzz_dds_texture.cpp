// DDS texture decoder: decodeImageRGBA() — DDS/DX10 header parsing, format selection, mip size
// arithmetic and bcdec BC1/BC2/BC3/BC7 block decoding. This is the CPU path scene loading uses for
// textures (buildSceneOmm); the GPU upload path loadImage() needs a VkDevice and shares the header code.
// mip = -1 decodes the whole mip chain (every level the header declares), the widest path through the
// decoder; the whole input is the file.
#include "input_file.h"

#include "common.h"
#include "textures.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	std::string path = writeInput(data, size, ".dds");

	unsigned int width = 0, height = 0, levels = 0;
	unsigned char* rgba = decodeImageRGBA(path.c_str(), -1, width, height, levels);
	delete[] rgba;
	return 0;
}
