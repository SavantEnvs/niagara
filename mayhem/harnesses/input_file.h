// Shared helper for the niagara harnesses: every niagara loader takes a file PATH, not a buffer,
// so each input is written to a file in a private per-process scratch directory (created once
// under $TMPDIR, default /tmp) and the loader is pointed at it. The file keeps a fixed name with the
// extension the loader expects; glTF external buffer/image URIs resolve relative to it, i.e. inside
// this private directory, so one input cannot pick up files written for another.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>

static const std::string& scratchDir()
{
	static std::string dir;
	if (dir.empty())
	{
		const char* tmp = getenv("TMPDIR");
		std::string templ = std::string(tmp && *tmp ? tmp : "/tmp") + "/niagara-fuzz-XXXXXX";
		char* buf = strdup(templ.c_str());
		if (!mkdtemp(buf))
		{
			perror("mkdtemp");
			abort();
		}
		dir = buf;
		free(buf);
	}
	return dir;
}

// Writes data to <scratch>/input<ext> (overwriting the previous input) and returns the path.
static std::string writeInput(const uint8_t* data, size_t size, const char* ext)
{
	std::string path = scratchDir() + "/input" + ext;
	FILE* f = fopen(path.c_str(), "wb");
	if (!f)
	{
		perror("fopen");
		abort();
	}
	if (size && fwrite(data, 1, size, f) != size)
	{
		perror("fwrite");
		abort();
	}
	fclose(f);
	return path;
}
