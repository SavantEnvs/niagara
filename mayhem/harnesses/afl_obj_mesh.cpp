// Wavefront OBJ mesh loader: loadMesh() (fast_obj_read, triangulation + index lookups in loadObj,
// appendMesh: remap/simplify/LOD/meshlet build), exactly as niagara.cpp calls it for each .obj named
// on its command line. An AFL file-input target (afl-clang-fast), run as `afl_obj_mesh <file>`:
// loadMesh crashes on any OBJ without faces, including the empty file, so an in-process libFuzzer
// target could never get past its first input.
#include "scene.h"

#include <stdio.h>

int main(int argc, char** argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: %s <mesh.obj>\n", argv[0]);
		return 2;
	}

	Geometry geometry;
	if (!loadMesh(geometry, argv[1]))
		return 1;

	printf("%s: %d meshes, %d vertices, %d meshlets\n", argv[1], int(geometry.meshes.size()), int(geometry.vertices.size()), int(geometry.meshlets.size()));
	return 0;
}
