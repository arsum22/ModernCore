
#include "retained/draw_pass.h"

#include <fstream>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace mc::retained;

namespace {

int g_failures = 0;

void Check(bool cond, const char *what)
{
	if (!cond) {
		++g_failures;
		printf("  FAIL: %s\n", what);
	}
}

DrawPassInputs Make(bool texHasAlpha, bool hasVertexAlpha, bool hasPrelit, bool zWrite,
                    bool alphaRefZero, bool carPipe, uint8_t matAlpha)
{
	DrawPassInputs in{};
	in.texHasAlpha    = texHasAlpha;
	in.hasVertexAlpha = hasVertexAlpha;
	in.hasPrelit   = hasPrelit;
	in.zWrite         = zWrite;
	in.alphaRefZero   = alphaRefZero;
	in.carPipe        = carPipe;
	in.matAlpha       = matAlpha;
	return in;
}

const char *Name(DrawPassKind k)
{
	switch (k) {
	case DrawPassKind::Solid:       return "Solid";
	case DrawPassKind::Cutout:      return "Cutout";
	case DrawPassKind::Transparent: return "Transparent";
	}
	return "?";
}

void ExpectPass(DrawPassInputs in, DrawPassKind want, const char *what)
{
	const DrawPassKind got = SelectDrawPass(in);
	if (got != want) {
		++g_failures;
		printf("  FAIL: %s (got %s, want %s)\n", what, Name(got), Name(want));
	}
}

void ExpectTranslucent(DrawPassInputs in, bool want, const char *what)
{
	if (IsTranslucentDraw(in) != want) {
		++g_failures;
		printf("  FAIL: %s\n", what);
	}
}


bool ReadFile(const char *path, char *out, size_t cap)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	f.read(out, static_cast<std::streamsize>(cap - 1u));
	const auto n = static_cast<size_t>(f.gcount());
	out[n] = '\0';
	return n > 0u;
}

} // namespace

int main()
{
	puts("[retained_pass_select]");


	ExpectPass(Make(false, true, true, true, true, false, 255u), DrawPassKind::Cutout,
	           "lit vertex alpha + prelit stream blends");
	ExpectTranslucent(Make(false, true, true, true, true, false, 255u), true,
	                  "lit vertex alpha + prelit stream is translucent");


	ExpectPass(Make(false, true, false, true, true, false, 255u), DrawPassKind::Solid,
	           "vertex alpha without prelit stream stays opaque");
	ExpectTranslucent(Make(false, true, false, true, true, false, 255u), false,
	                  "vertex alpha without prelit stream is not translucent");

	ExpectPass(Make(true, false, false, true, true, false, 255u), DrawPassKind::Cutout,
	           "texture alpha keeps the cutout pass");
	ExpectPass(Make(false, false, false, true, true, false, 100u), DrawPassKind::Transparent,
	           "material alpha with zero ALPHAREF stays transparent");
	ExpectPass(Make(false, false, true, true, false, false, 100u), DrawPassKind::Cutout,
	           "material alpha with a live ALPHAREF stays cutout");
	ExpectPass(Make(false, false, false, false, true, false, 255u), DrawPassKind::Transparent,
	           "ZWrite off always stays transparent");


	ExpectPass(Make(false, false, false, true, true, true, 100u), DrawPassKind::Cutout,
	           "car pipe keeps ZWrite but still blends material alpha");
	ExpectPass(Make(false, true, false, true, true, true, 255u), DrawPassKind::Solid,
	           "car pipe with vertex alpha and no prelit stream stays solid");
	ExpectPass(Make(false, true, true, true, true, true, 255u), DrawPassKind::Cutout,
	           "car pipe vertex alpha blends with prelighting");

	uint8_t minAlpha = 255u;
	for (int blend = 0; blend < 2; ++blend) {
		for (int va = 0; va < 2; ++va) {
			DrawPassInputs in = Make(false, va != 0, blend != 0, true, true, false, minAlpha);
			ExpectTranslucent(in, (va != 0 && blend != 0),
			                  "translucency tracks vertex alpha AND prelit only");
		}
	}


	static char src[1 << 20];
	if (ReadFile("src/gfx/retained_shaders.cpp", src, sizeof(src))) {
		Check(strstr(src, "saturate(mCol.rgb * lit + extraPrelit), vCol.a * mCol.a") != nullptr,
		      "rigid lit VS keeps prelit vertex alpha");
		Check(strstr(src, "saturate(mCol.rgb * (aCol * aProp + sCol * (dProp * ndotl) + prelitAdd)), vCol.a * mCol.a") != nullptr,
		      "merged-opaque lit VS keeps prelit vertex alpha");
		static char cap[1 << 20];
		Check(ReadFile("src/retained/leaf_capture.cpp", cap, sizeof(cap)), "missing capture source");
			Check(strstr(cap, "DebugSessionRecordVertexAlphaDraw(BlendsVertexAlpha(passIn) ? 1u : 2u)") != nullptr,
			      "leaf capture reports the vertex-alpha blend split");
	} else {
		Check(false, "missing shader source");
	}

	if (g_failures) {
		printf("[retained_pass_select] %d failure(s)\n", g_failures);
		return 1;
	}
	puts("[retained_pass_select] OK");
	return 0;
}
