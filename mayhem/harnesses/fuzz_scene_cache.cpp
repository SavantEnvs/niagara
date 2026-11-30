// Binary scene cache (.cache) loader: loadSceneCache() — header check, counted arrays, meshopt
// vertex/index/meshlet decoders for the compressed form, texture path table. Called with the
// arguments niagara.cpp uses by default (hashMeta 0 is what saveSceneCache writes for the seeds,
// clrtMode off, 4 OMM states); the seeds were written by saveSceneCache from glTF scenes.
#include "input_file.h"

#include "scene.h"

#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	std::string path = writeInput(data, size, ".cache");

	Geometry geometry;
	std::vector<Material> materials;
	std::vector<MeshDraw> draws;
	std::vector<Light> lights;
	std::vector<std::string> texturePaths;
	std::vector<Animation> animations;
	std::vector<Keyframe> keyframes;
	Camera camera = {};
	vec3 sunDirection = vec3(0, 0, 1);

	loadSceneCache(path.c_str(), geometry, materials, draws, lights, texturePaths, animations, keyframes, camera, sunDirection, 0, false, 4);
	return 0;
}
