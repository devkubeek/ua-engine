////////////////////////////////////////////////////////////////////////////////
//
//  PipelineRecipe.h
//  UA build: what a render pipeline is made of, as a line of text. Pipelines that a match needed are written to a file, so that the
//  next one can make them behind the load screen. Shaders are named by a hash of their code: handles differ from run to run.
//
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GraphicsDriver/IGfxBackend.h"

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace GeneralsX
{
namespace Graphics
{
namespace Common
{

struct PipelineRecipe
{
	bool isFfp             = false;
	uint32_t colorFormat   = 0u;
	uint32_t depthFormat   = 0u;
	uint32_t sampleCount   = 1u;
	bool alphaBlendEnable  = false;
	uint32_t srcBlend      = 0u;
	uint32_t dstBlend      = 0u;
	uint32_t blendOp       = 0u;
	uint32_t colorWriteMask = 0x0fu;
	uint64_t vertexShader  = 0u;	///< hash of its code, 0 = the built-in one
	uint64_t pixelShader   = 0u;
	RHI::GfxVertexLayout layout = {};
};

inline uint64_t hashShaderCode(const uint32_t *words, uint32_t count, uint64_t h = 14695981039346656037ull)
{
	for (uint32_t i = 0u; i < count; ++i)
	{
		h ^= words[i];
		h *= 1099511628211ull;
	}
	return h ? h : 1ull;
}

inline uint32_t recipeChecksum(const std::string &text)
{
	uint32_t h = 2166136261u;
	for (const char c : text)
	{
		h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
	}
	return h;
}

/// One line without its end. The checksum comes last: a line that was cut or changed is not used.
inline std::string pipelineRecipeToLine(const PipelineRecipe &r)
{
	char part[256];
	std::snprintf(part, sizeof(part), "1 %u %u %u %u %u %u %u %u %u %" PRIx64 " %" PRIx64 " %u %u %u %u",
		r.isFfp ? 1u : 0u, r.colorFormat, r.depthFormat, r.sampleCount, r.alphaBlendEnable ? 1u : 0u,
		r.srcBlend, r.dstBlend, r.blendOp, r.colorWriteMask, r.vertexShader, r.pixelShader,
		r.layout.fvfKey, r.layout.stride, r.layout.preTransformed ? 1u : 0u, r.layout.attributeCount);
	std::string line = part;
	for (uint32_t i = 0u; i < r.layout.attributeCount && i < r.layout.attributes.size(); ++i)
	{
		const RHI::GfxVertexAttribute &a = r.layout.attributes[i];
		std::snprintf(part, sizeof(part), " %u:%u:%u", static_cast<uint32_t>(a.semantic), static_cast<uint32_t>(a.format), a.offset);
		line += part;
	}
	std::snprintf(part, sizeof(part), " #%08x", recipeChecksum(line));
	return line + part;
}

inline bool pipelineRecipeFromLine(const std::string &line, PipelineRecipe &out)
{
	const size_t mark = line.rfind(" #");
	if (mark == std::string::npos ||
		std::strtoul(line.c_str() + mark + 2, nullptr, 16) != recipeChecksum(line.substr(0, mark)))
	{
		return false;
	}
	PipelineRecipe r;
	unsigned version = 0u, ffp = 0u, blend = 0u, pre = 0u;
	int used = 0;
	if (std::sscanf(line.c_str(), "%u %u %u %u %u %u %u %u %u %u %" SCNx64 " %" SCNx64 " %u %u %u %u%n",
			&version, &ffp, &r.colorFormat, &r.depthFormat, &r.sampleCount, &blend,
			&r.srcBlend, &r.dstBlend, &r.blendOp, &r.colorWriteMask, &r.vertexShader, &r.pixelShader,
			&r.layout.fvfKey, &r.layout.stride, &pre, &r.layout.attributeCount, &used) != 16 ||
		version != 1u || r.layout.attributeCount > r.layout.attributes.size())
	{
		return false;
	}
	r.isFfp = ffp != 0u;
	r.alphaBlendEnable = blend != 0u;
	r.layout.preTransformed = pre != 0u;
	const char *at = line.c_str() + used;
	for (uint32_t i = 0u; i < r.layout.attributeCount; ++i)
	{
		unsigned semantic = 0u, format = 0u, offset = 0u;
		if (std::sscanf(at, " %u:%u:%u%n", &semantic, &format, &offset, &used) != 3 ||
			semantic > static_cast<unsigned>(RHI::GfxVertexAttrSemantic::TexCoord3) ||
			format > static_cast<unsigned>(RHI::GfxVertexAttrFormat::ColorBGRA8))
		{
			return false;
		}
		r.layout.attributes[i].semantic = static_cast<RHI::GfxVertexAttrSemantic>(semantic);
		r.layout.attributes[i].format = static_cast<RHI::GfxVertexAttrFormat>(format);
		r.layout.attributes[i].offset = offset;
		at += used;
	}
	out = r;
	return true;
}

} // namespace Common
} // namespace Graphics
} // namespace GeneralsX
