// Known-answer self-test for niagara's asset loaders (upstream ships no tests). Built by build.sh with
// normal flags, run by test.sh. Each check loads a fixed input and compares what the loader produced
// against values recorded from upstream's code (counts, decoded pixels, a checksum of the output),
// so a loader that does nothing, or does something different, fails.
//
//   niagara_selftest <repo root> <scratch dir>
// Prints one "PASS <name>" / "FAIL <name>: ..." line per check and a final
// "SELFTEST passed=<n> failed=<n>" line.
#include "scene.h"
#include "common.h"
#include "textures.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

static int passed = 0, failed = 0;

static void check(bool ok, const char* name, const std::string& detail = "")
{
	if (ok)
	{
		printf("PASS %s\n", name);
		passed++;
	}
	else
	{
		printf("FAIL %s: %s\n", name, detail.c_str());
		failed++;
	}
}

static uint64_t fnv(const void* data, size_t size, uint64_t h = 1469598103934665603ull)
{
	const unsigned char* p = static_cast<const unsigned char*>(data);
	for (size_t i = 0; i < size; ++i)
		h = (h ^ p[i]) * 1099511628211ull;
	return h;
}

template <typename T>
static uint64_t fnvv(const std::vector<T>& v, uint64_t h = 1469598103934665603ull)
{
	return v.empty() ? h : fnv(v.data(), v.size() * sizeof(T), h);
}

static uint64_t geometryHash(const Geometry& g)
{
	uint64_t h = fnvv(g.vertices);
	h = fnvv(g.indices, h);
	h = fnvv(g.meshlets, h);
	h = fnvv(g.meshletdata, h);
	h = fnvv(g.meshes, h);
	return h;
}

static std::string fmt(const char* f, unsigned long long a, unsigned long long b = 0, unsigned long long c = 0, unsigned long long d = 0)
{
	char buf[256];
	snprintf(buf, sizeof(buf), f, a, b, c, d);
	return buf;
}

struct Scene
{
	Geometry geometry;
	std::vector<Material> materials;
	std::vector<MeshDraw> draws;
	std::vector<Light> lights;
	std::vector<std::string> texturePaths;
	std::vector<Animation> animations;
	std::vector<Keyframe> keyframes;
	Camera camera = {};
	vec3 sun = vec3(0, 0, 1);
};

int main(int argc, char** argv)
{
	if (argc != 3)
	{
		fprintf(stderr, "usage: %s <repo root> <scratch dir>\n", argv[0]);
		return 2;
	}
	std::string root = argv[1], tmp = argv[2];
	bool dump = getenv("SELFTEST_DUMP") != NULL;

	// 1. glTF/GLB scene: the Khronos Box sample bundled with cgltf.
	Scene box;
	box.materials.resize(1);
	bool ok = loadScene(box.geometry, box.materials, box.draws, box.lights, box.texturePaths, box.animations, box.keyframes, box.camera, box.sun, (root + "/extern/cgltf/fuzz/data/Box.glb").c_str());
	if (ok)
		buildSceneOmm(box.geometry, box.materials, box.draws, box.texturePaths, 4, 1);
	uint64_t boxHash = geometryHash(box.geometry);
	if (dump)
		printf("box: ok=%d meshes=%d draws=%d materials=%d vertices=%d indices=%d meshlets=%d meshletdata=%d lods=%d hash=%llx\n", ok, int(box.geometry.meshes.size()), int(box.draws.size()), int(box.materials.size()), int(box.geometry.vertices.size()), int(box.geometry.indices.size()), int(box.geometry.meshlets.size()), int(box.geometry.meshletdata.size()), ok && !box.geometry.meshes.empty() ? int(box.geometry.meshes[0].lodCount) : -1, (unsigned long long)boxHash);
	check(ok && box.geometry.meshes.size() == 1 && box.draws.size() == 1 && box.materials.size() == 2, "gltf-box-structure",
	    fmt("ok=%llu meshes=%llu draws=%llu materials=%llu", ok, box.geometry.meshes.size(), box.draws.size(), box.materials.size()));
	check(box.geometry.vertices.size() == 24 && box.geometry.indices.size() == 36 && box.geometry.meshlets.size() == 1, "gltf-box-geometry",
	    fmt("vertices=%llu indices=%llu meshlets=%llu", box.geometry.vertices.size(), box.geometry.indices.size(), box.geometry.meshlets.size()));
	check(boxHash == 0x87f9b05a4c086419ull, "gltf-box-hash", fmt("hash=%llx", boxHash));

	// 2. OBJ meshes.
	const struct
	{
		const char* file;
		size_t vertices, indices;
		uint64_t hash;
	} objs[] = {
	    {"quad2.obj", 8, 12, 0x219877321bd4ad0bull},
	    {"tetra.obj", 4, 12, 0x2e7d6225a34458a6ull},
	};
	for (auto& o : objs)
	{
		Geometry g;
		bool lok = loadMesh(g, (root + "/mayhem/selftest/" + o.file).c_str());
		uint64_t h = geometryHash(g);
		if (dump)
			printf("%s: ok=%d meshes=%d vertices=%d indices=%d meshlets=%d hash=%llx\n", o.file, lok, int(g.meshes.size()), int(g.vertices.size()), int(g.indices.size()), int(g.meshlets.size()), (unsigned long long)h);
		std::string name = std::string("obj-") + o.file;
		check(lok && g.meshes.size() == 1 && g.vertices.size() == o.vertices && g.indices.size() == o.indices && h == o.hash, name.c_str(),
		    fmt("ok=%llu vertices=%llu indices=%llu hash=%llx", lok, g.vertices.size(), g.indices.size(), h));
	}

	// 3. DDS textures: BC1 8x8 with a 4-level mip chain, BC7 (DX10 header) 8x4.
	const struct
	{
		const char* file;
		unsigned int w, h, levels;
		uint64_t hash;
		unsigned int pixel0;
	} dds[] = {
	    {"bc1-8x8-mips.dds", 8, 8, 4, 0xb855561205e9bf99ull, 0xff0000ffu},
	    {"bc7-dx10-8x4.dds", 8, 4, 1, 0x5243242bac18da9bull, 0x137c224du},
	};
	for (auto& d : dds)
	{
		unsigned int w = 0, h = 0, levels = 0;
		unsigned char* rgba = decodeImageRGBA((root + "/mayhem/selftest/" + d.file).c_str(), -1, w, h, levels);
		size_t bytes = 0;
		for (unsigned int i = 0; i < levels; ++i)
		{
			unsigned int mw = w >> i ? w >> i : 1, mh = h >> i ? h >> i : 1;
			bytes += size_t(mw) * mh * 4;
		}
		uint64_t hash = rgba ? fnv(rgba, bytes) : 0;
		unsigned int p0 = 0;
		if (rgba)
			memcpy(&p0, rgba, 4);
		if (dump)
			printf("%s: ok=%d w=%u h=%u levels=%u hash=%llx pixel0=%08x\n", d.file, rgba != NULL, w, h, levels, (unsigned long long)hash, p0);
		std::string name = std::string("dds-") + d.file;
		check(rgba && w == d.w && h == d.h && levels == d.levels && hash == d.hash && p0 == d.pixel0, name.c_str(),
		    fmt("w=%llu h=%llu levels=%llu hash=%llx", w, h, levels, hash));
		delete[] rgba;
	}

	// A DDS file that is not BC1/2/3/7 (here: no magic) must be rejected.
	{
		unsigned int w = 0, h = 0, levels = 0;
		unsigned char* rgba = decodeImageRGBA((root + "/mayhem/selftest/quad2.obj").c_str(), -1, w, h, levels);
		check(rgba == NULL, "dds-reject-non-dds");
		delete[] rgba;
	}

	// 4. Scene cache round trip (compressed and plain) of the Box scene: save, load, compare.
	for (int compressed = 0; compressed < 2; ++compressed)
	{
		std::string path = tmp + (compressed ? "/box-compressed.cache" : "/box.cache");
		bool sok = saveSceneCache(path.c_str(), box.geometry, box.materials, box.draws, box.lights, box.texturePaths, box.animations, box.keyframes, box.camera, box.sun, 42, false, compressed, false);
		Scene c;
		bool lok = sok && loadSceneCache(path.c_str(), c.geometry, c.materials, c.draws, c.lights, c.texturePaths, c.animations, c.keyframes, c.camera, c.sun, 42, false, 4);
		uint64_t h = geometryHash(c.geometry);
		std::string name = compressed ? "cache-roundtrip-compressed" : "cache-roundtrip-plain";
		// The plain cache reproduces the scene byte for byte. The compressed one keeps the counts; its
		// contents come back through meshopt's codecs, so they are checked against the value recorded
		// from upstream's code.
		bool same = c.geometry.vertices.size() == box.geometry.vertices.size() && c.geometry.indices.size() == box.geometry.indices.size() &&
		            c.geometry.meshlets.size() == box.geometry.meshlets.size() && c.geometry.meshes.size() == box.geometry.meshes.size();
		uint64_t expected = compressed ? 0x8a51dbb14c9d35d1ull : boxHash;
		check(lok && same && h == expected && c.draws.size() == box.draws.size() && c.materials.size() == box.materials.size(), name.c_str(),
		    fmt("save=%llu load=%llu same=%llu hash=%llx", sok, lok, same, h));

		// The same file under a different hashMeta (the source file changed) must be rejected.
		Scene r;
		bool rok = sok && loadSceneCache(path.c_str(), r.geometry, r.materials, r.draws, r.lights, r.texturePaths, r.animations, r.keyframes, r.camera, r.sun, 43, false, 4);
		check(sok && !rok, (name + "-stale-hash").c_str());
	}

	printf("SELFTEST passed=%d failed=%d\n", passed, failed);
	return failed ? 1 : 0;
}
