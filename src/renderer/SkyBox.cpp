#include "common.h"

#include "SkyBox.h"

#include "Camera.h"
#include "Timecycle.h"
#include "Game.h"

bool CSkyBox::ms_enabled = true;
float CSkyBox::ms_size = 9000.0f;
RwTexture *CSkyBox::ms_texture = nil;

namespace {

// 24 verts (4 per face), inward-facing, vertical gradient top/bottom per face.
// Order per face: bottom-left, bottom-right, top-right, top-left (as seen from inside).

static void SetV(RwIm3DVertex &v, float x, float y, float z, float u, float vv,
                 RwUInt8 r, RwUInt8 g, RwUInt8 b)
{
	RwIm3DVertexSetPos(&v, x, y, z);
	RwIm3DVertexSetU(&v, u);
	RwIm3DVertexSetV(&v, vv);
	RwIm3DVertexSetRGBA(&v, r, g, b, 255);
}

static RwUInt8 Clamp8(int v) { return (RwUInt8)(v < 0 ? 0 : v > 255 ? 255 : v); }

} // namespace

void CSkyBox::Render(void)
{
	if(!ms_enabled)
		return;
	if(!CGame::CanSeeOutSideFromCurrArea())
		return;

	CVector cam = TheCamera.GetPosition();
	float s = ms_size;
	if(s < 1.0f) s = 1.0f;

	RwUInt8 topR = Clamp8(CTimeCycle::GetSkyTopRed());
	RwUInt8 topG = Clamp8(CTimeCycle::GetSkyTopGreen());
	RwUInt8 topB = Clamp8(CTimeCycle::GetSkyTopBlue());
	RwUInt8 botR = Clamp8(CTimeCycle::GetSkyBottomRed());
	RwUInt8 botG = Clamp8(CTimeCycle::GetSkyBottomGreen());
	RwUInt8 botB = Clamp8(CTimeCycle::GetSkyBottomBlue());

	// eight cube corners relative to camera
	float x0 = cam.x - s, x1 = cam.x + s;
	float y0 = cam.y - s, y1 = cam.y + s;
	float z0 = cam.z - s, z1 = cam.z + s;

	RwIm3DVertex v[24];

	// +X face (inward normal -X): BL(x1,y0,z0) BR(x1,y1,z0) TR(x1,y1,z1) TL(x1,y0,z1)
	SetV(v[0],  x1, y0, z0, 0,1, botR,botG,botB); SetV(v[1],  x1, y1, z0, 1,1, botR,botG,botB);
	SetV(v[2],  x1, y1, z1, 1,0, topR,topG,topB); SetV(v[3],  x1, y0, z1, 0,0, topR,topG,topB);
	// -X face: BL(x0,y1,z0) BR(x0,y0,z0) TR(x0,y0,z1) TL(x0,y1,z1)
	SetV(v[4],  x0, y1, z0, 0,1, botR,botG,botB); SetV(v[5],  x0, y0, z0, 1,1, botR,botG,botB);
	SetV(v[6],  x0, y0, z1, 1,0, topR,topG,topB); SetV(v[7],  x0, y1, z1, 0,0, topR,topG,topB);
	// +Y face: BL(x1,y1,z0) BR(x0,y1,z0) TR(x0,y1,z1) TL(x1,y1,z1)
	SetV(v[8],  x1, y1, z0, 0,1, botR,botG,botB); SetV(v[9],  x0, y1, z0, 1,1, botR,botG,botB);
	SetV(v[10], x0, y1, z1, 1,0, topR,topG,topB); SetV(v[11], x1, y1, z1, 0,0, topR,topG,topB);
	// -Y face: BL(x0,y0,z0) BR(x1,y0,z0) TR(x1,y0,z1) TL(x0,y0,z1)
	SetV(v[12], x0, y0, z0, 0,1, botR,botG,botB); SetV(v[13], x1, y0, z0, 1,1, botR,botG,botB);
	SetV(v[14], x1, y0, z1, 1,0, topR,topG,topB); SetV(v[15], x0, y0, z1, 0,0, topR,topG,topB);
	// +Z face (top): BL(x0,y0,z1) BR(x1,y0,z1) TR(x1,y1,z1) TL(x0,y1,z1)
	SetV(v[16], x0, y0, z1, 0,1, topR,topG,topB); SetV(v[17], x1, y0, z1, 1,1, topR,topG,topB);
	SetV(v[18], x1, y1, z1, 1,0, topR,topG,topB); SetV(v[19], x0, y1, z1, 0,0, topR,topG,topB);
	// -Z face (bottom): BL(x0,y1,z0) BR(x1,y1,z0) TR(x1,y0,z0) TL(x0,y0,z0)
	SetV(v[20], x0, y1, z0, 0,1, botR,botG,botB); SetV(v[21], x1, y1, z0, 1,1, botR,botG,botB);
	SetV(v[22], x1, y0, z0, 1,0, botR,botG,botB); SetV(v[23], x0, y0, z0, 0,0, botR,botG,botB);

	static RwImVertexIndex indices[36] = {
		0,1,2, 0,2,3,    4,5,6, 4,6,7,    8,9,10, 8,10,11,
		12,13,14, 12,14,15,  16,17,18, 16,18,19,  20,21,22, 20,22,23
	};

	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
	if(ms_texture)
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)RwTextureGetRaster(ms_texture));
	else
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)nil);

	if(RwIm3DTransform(v, 24, nil, rwIM3D_VERTEXXYZ|rwIM3D_VERTEXRGBA|rwIM3D_VERTEXUV)){
		RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST, indices, 36);
		RwIm3DEnd();
	}

	// restore sensible defaults for subsequent sky/world rendering
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLBACK);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)nil);
}
