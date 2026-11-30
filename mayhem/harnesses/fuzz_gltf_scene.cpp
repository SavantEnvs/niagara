// glTF/GLB scene loader: loadScene() (cgltf parse + load_buffers + validate, meshopt decompression,
// vertex loading, appendMesh/meshlet/LOD build, materials, nodes, lights, animations, camera),
// then buildSceneOmm() over the loaded scene, exactly as niagara.cpp does for a scene on the
// command line. The input is staged as a .glb file (cgltf sniffs GLB vs JSON glTF by content).
#include "input_file.h"

#include "scene.h"

#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	std::string path = writeInput(data, size, ".glb");

	// The default configuration of niagara.cpp (CLRT unset): the input bytes stay untouched.
	Geometry geometry;
	std::vector<Material> materials;
	std::vector<MeshDraw> draws;
	std::vector<Light> lights;
	std::vector<std::string> texturePaths;
	std::vector<Animation> animations;
	std::vector<Keyframe> keyframes;
	Camera camera = {};
	vec3 sunDirection = vec3(0, 0, 1);

	// loadScene's contract (niagara.cpp): materials[0] is the dummy material, added by the caller.
	Material dummy = {};
	dummy.diffuseFactor = vec4(0.5f, 0.5f, 0.5f, 1);
	materials.push_back(dummy);

	if (!loadScene(geometry, materials, draws, lights, texturePaths, animations, keyframes, camera, sunDirection, path.c_str()))
		return 0;

	buildSceneOmm(geometry, materials, draws, texturePaths, 4, 1);
	return 0;
}
