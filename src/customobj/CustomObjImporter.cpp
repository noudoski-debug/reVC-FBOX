#include "common.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>

#include "CustomObjImporter.h"

#include "ModelInfo.h"
#include "SimpleModelInfo.h"
#include "ColModel.h"
#include "ColBox.h"
#include "ColSphere.h"
#include "SurfaceTable.h"
#include "Streaming.h"
#include "Object.h"
#include "World.h"
#include "FileMgr.h"
#include "VisibilityPlugins.h"
#include "crossplatform.h"
#include "Console.h"

int CCustomObjImporter::ms_nextModelId = -1;
int CCustomObjImporter::ms_numCustomModels = 0;

namespace {

struct MaterialInfo
{
	std::string name;
	RwRGBA color;
	std::string texture;	// diffuse texture name (no path/extension), empty = none
	MaterialInfo() { color.red = color.green = color.blue = color.alpha = 255; }
};

struct OutVertex
{
	RwV3d pos;
	RwV3d normal;
	RwTexCoords uv;
};

struct CornerRef
{
	int v;	// index into positions
	int t;	// index into texCoords or -1
	int n;	// index into normals or -1
};

struct Triangle
{
	CornerRef c[3];
	int material;	// index into materials
};

// ---------------- small string helpers ----------------

static std::string Trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r\n");
	if(a == std::string::npos) return std::string();
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

static bool StartsWith(const std::string &s, const char *prefix)
{
	size_t n = strlen(prefix);
	return s.size() >= n && s.compare(0, n, prefix) == 0;
}

// case-insensitive suffix check
static bool HasExtensionCI(const std::string &name, const char *ext)
{
	size_t nl = name.size();
	size_t el = strlen(ext);
	if(nl < el) return false;
	for(size_t i = 0; i < el; i++){
		char a = name[nl - el + i];
		char b = ext[i];
		if(a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
		if(b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
		if(a != b) return false;
	}
	return true;
}

static std::string BaseName(const std::string &path)
{
	size_t slash = path.find_last_of("/\\");
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

static std::string StripExtension(const std::string &name)
{
	size_t dot = name.find_last_of('.');
	size_t slash = name.find_last_of("/\\");
	if(dot != std::string::npos && (slash == std::string::npos || dot > slash))
		return name.substr(0, dot);
	return name;
}

static std::string DirName(const std::string &path)
{
	size_t slash = path.find_last_of("/\\");
	return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

// texture name for RenderWare: drop directory and extension
static std::string TextureName(const std::string &ref)
{
	return StripExtension(BaseName(Trim(ref)));
}

// ---------------- MTL parsing ----------------

static void ParseMTL(const std::string &filename, std::vector<MaterialInfo> &materials,
                     std::map<std::string, int> &matByName)
{
	FILE *f = fcaseopen(filename.c_str(), "rb");
	if(!f) return;
	char line[1024];
	int cur = -1;
	while(fgets(line, sizeof(line), f)){
		std::string s = Trim(line);
		if(s.empty() || s[0] == '#') continue;
		if(StartsWith(s, "newmtl")){
			MaterialInfo mi;
			mi.name = Trim(s.substr(6));
			materials.push_back(mi);
			cur = (int)materials.size() - 1;
			matByName[mi.name] = cur;
		} else if(cur >= 0 && StartsWith(s, "Kd")){
			float r = 1.0f, g = 1.0f, b = 1.0f;
			if(sscanf(s.c_str() + 2, "%f %f %f", &r, &g, &b) >= 1){
				MaterialInfo &m = materials[cur];
				m.color.red = (RwUInt8)(r < 0.0f ? 0 : r > 1.0f ? 255 : r * 255.0f + 0.5f);
				m.color.green = (RwUInt8)(g < 0.0f ? 0 : g > 1.0f ? 255 : g * 255.0f + 0.5f);
				m.color.blue = (RwUInt8)(b < 0.0f ? 0 : b > 1.0f ? 255 : b * 255.0f + 0.5f);
				m.color.alpha = 255;
			}
		} else if(cur >= 0 && StartsWith(s, "map_Kd")){
			// last token on the line is the texture filename
			size_t last = s.find_last_of(" \t");
			std::string tex = last == std::string::npos ? s.substr(6) : s.substr(last + 1);
			materials[cur].texture = TextureName(tex);
		}
	}
	fclose(f);
}

// ---------------- OBJ parsing ----------------

static int ParseIndex(const char *tok, int count)
{
	// OBJ indices are 1-based; negative means relative to end
	int idx = atoi(tok);
	if(idx > 0) return idx - 1;
	if(idx < 0) return count + idx;
	return -1;
}

static CornerRef ParseCorner(const char *tok, int numV, int numT, int numN)
{
	CornerRef ref;
	ref.v = -1; ref.t = -1; ref.n = -1;
	char buf[256];
	strncpy(buf, tok, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = '\0';

	char *slash1 = strchr(buf, '/');
	if(!slash1){
		ref.v = ParseIndex(buf, numV);
		return ref;
	}
	*slash1 = '\0';
	ref.v = ParseIndex(buf, numV);
	char *tex = slash1 + 1;
	char *slash2 = strchr(tex, '/');
	if(slash2){
		*slash2 = '\0';
		char *norm = slash2 + 1;
		if(*norm) ref.n = ParseIndex(norm, numN);
	}
	if(*tex) ref.t = ParseIndex(tex, numT);
	return ref;
}

// find first atomic in a clump
static RpAtomic *FindFirstAtomicCB(RpAtomic *atomic, void *data)
{
	RpAtomic **slot = (RpAtomic**)data;
	if(*slot == nil) *slot = atomic;
	return atomic;
}

} // namespace

// ---------------- core ----------------

int CCustomObjImporter::AllocModelId(void)
{
	// hand out free slots at the top of the table, descending
	int id = ms_nextModelId;
	if(id < 0){
		for(int i = MODELINFOSIZE - 1; i > 0; i--){
			if(CModelInfo::GetModelInfo(i) == nil){
				id = i;
				break;
			}
		}
	}
	if(id <= 0) return -1;
	ms_nextModelId = id - 1;
	return id;
}

int CCustomObjImporter::RegisterClump(RpClump *clump, const char *name,
                                      const CVector &colMin, const CVector &colMax)
{
	if(clump == nil) return -1;

	int id = AllocModelId();
	if(id < 0){
		RpClumpDestroy(clump);
		return -1;
	}

	// pull the first atomic out of the clump and use it as the model template
	RpAtomic *firstAtomic = nil;
	RpClumpForAllAtomics(clump, FindFirstAtomicCB, &firstAtomic);

	if(firstAtomic == nil){
		RpClumpDestroy(clump);
		return -1;
	}

	RpClumpRemoveAtomic(clump, firstAtomic);
	RpAtomicSetFrame(firstAtomic, RwFrameCreate());
	RpClumpDestroy(clump);	// frame tree of clump no longer needed

	CSimpleModelInfo *mi = CModelInfo::AddSimpleModel(id);
	if(mi == nil){
		RpAtomicDestroy(firstAtomic);
		return -1;
	}

	char safeName[MAX_MODEL_NAME];
	memset(safeName, 0, sizeof(safeName));
	if(name == nil || name[0] == '\0') name = "customobj";
	strncpy(safeName, name, MAX_MODEL_NAME - 1);
	mi->SetModelName(safeName);
	mi->SetTexDictionary("generic");
	mi->SetNumAtomics(1);
	CVisibilityPlugins::SetAtomicRenderCallback(firstAtomic, nil);
	mi->SetAtomic(0, firstAtomic);	// takes ownership
	CVisibilityPlugins::SetAtomicModelInfo(firstAtomic, mi);

	// collision: sphere + box from mesh bounds (memory freed by CColModel dtor)
	CColModel *col = new CColModel;
	CVector center = (colMin + colMax) * 0.5f;
	CVector half = (colMax - colMin) * 0.5f;
	float radius = half.Magnitude();
	if(radius < 0.01f) radius = 0.01f;

	col->boundingSphere.center = center;
	col->boundingSphere.radius = radius;
	col->boundingBox.min = colMin;
	col->boundingBox.max = colMax;
	col->numSpheres = 1;
	col->numBoxes = 1;
	col->numTriangles = 0;
	col->numLines = 0;
	col->level = 0;
	col->ownsCollisionVolumes = true;

	col->spheres = (CColSphere*)RwMalloc(sizeof(CColSphere) * 1);
	col->spheres[0].Set(radius, center, SURFACE_DEFAULT, 0);
	col->boxes = (CColBox*)RwMalloc(sizeof(CColBox) * 1);
	col->boxes[0].Set(colMin, colMax, SURFACE_DEFAULT, 0);
	col->lines = nil;
	col->vertices = nil;
	col->triangles = nil;
	col->trianglePlanes = nil;

	mi->SetColModel(col, true);

	float lod = radius * 2.0f + 100.0f;
	if(lod < 100.0f) lod = 100.0f;
	mi->m_lodDistances[0] = lod;
	mi->m_isBigBuilding = 0;

	// make sure streaming never tries to fetch a file for this id
	if(id < NUMSTREAMINFO){
		CStreamingInfo *si = &CStreaming::ms_aInfoForModel[id];
		si->m_loadState = STREAMSTATE_LOADED;
		si->m_flags |= STREAMFLAGS_DONT_REMOVE | STREAMFLAGS_SCRIPTOWNED;
		si->m_position = 0;
		si->m_size = 0;
		si->m_nextID = -1;
	}

	ms_numCustomModels++;
	return id;
}

int CCustomObjImporter::LoadOBJ(const char *path, const char *name)
{
	if(path == nil) return -1;

	FILE *f = fcaseopen(path, "rb");
	if(!f){
		debug("CustomObjImporter: cannot open %s\n", path);
		return -1;
	}

	std::vector<RwV3d> positions;
	std::vector<RwV3d> normals;
	std::vector<RwTexCoords> texCoords;
	std::vector<Triangle> triangles;
	std::vector<MaterialInfo> materials;
	std::map<std::string, int> matByName;
	int curMaterial = 0;

	// output mesh (split per unique v/vt/vn combination)
	std::vector<OutVertex> outVerts;
	std::vector<unsigned int> outIndices;	// 3 per triangle, parallel to triangles
	std::map<std::string, int> vertMap;
	bool sawNormals = false;
	bool sawTexCoords = false;

	materials.push_back(MaterialInfo());	// index 0 = default
	matByName[""] = 0;

	CVector colMin(1e30f, 1e30f, 1e30f);
	CVector colMax(-1e30f, -1e30f, -1e30f);

	char line[4096];
	std::string objDir = DirName(path);

	while(fgets(line, sizeof(line), f)){
		// strip CR/LF
		size_t len = strlen(line);
		while(len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = '\0';

		// skip leading whitespace
		char *s = line;
		while(*s == ' ' || *s == '\t') s++;
		if(*s == '\0' || *s == '#') continue;

		if(s[0] == 'v' && (s[1] == ' ' || s[1] == '\t')){
			RwV3d p; p.x = p.y = p.z = 0.0f;
			float w = 1.0f;
			if(sscanf(s + 1, "%f %f %f %f", &p.x, &p.y, &p.z, &w) >= 3){
				positions.push_back(p);
				if(p.x < colMin.x) colMin.x = p.x;
				if(p.y < colMin.y) colMin.y = p.y;
				if(p.z < colMin.z) colMin.z = p.z;
				if(p.x > colMax.x) colMax.x = p.x;
				if(p.y > colMax.y) colMax.y = p.y;
				if(p.z > colMax.z) colMax.z = p.z;
			}
		} else if(s[0] == 'v' && s[1] == 't'){
			RwTexCoords uv; uv.u = 0.0f; uv.v = 0.0f;
			float w = 0.0f;
			if(sscanf(s + 2, "%f %f %f", &uv.u, &uv.v, &w) >= 1){
				// OBJ V is bottom-up; VC textures are top-down
				uv.v = 1.0f - uv.v;
				texCoords.push_back(uv);
				sawTexCoords = true;
			}
		} else if(s[0] == 'v' && s[1] == 'n'){
			RwV3d n; n.x = n.y = n.z = 0.0f;
			if(sscanf(s + 2, "%f %f %f", &n.x, &n.y, &n.z) >= 1){
				normals.push_back(n);
				sawNormals = true;
			}
		} else if(s[0] == 'f' && (s[1] == ' ' || s[1] == '\t')){
			// tokenise corners
			char *p = s + 1;
			std::vector<CornerRef> corners;
			while(*p){
				while(*p == ' ' || *p == '\t') p++;
				if(*p == '\0' || *p == '#') break;
				char tok[256];
				int ti = 0;
				while(*p && *p != ' ' && *p != '\t' && ti < (int)sizeof(tok)-1)
					tok[ti++] = *p++;
				tok[ti] = '\0';
				CornerRef ref = ParseCorner(tok, (int)positions.size(), (int)texCoords.size(), (int)normals.size());
				if(ref.v >= 0 && ref.v < (int)positions.size())
					corners.push_back(ref);
			}
			// triangulate polygon fan
			for(size_t k = 1; k + 1 < corners.size(); k++){
				Triangle tri;
				tri.c[0] = corners[0];
				tri.c[1] = corners[k];
				tri.c[2] = corners[k + 1];
				tri.material = curMaterial;
				triangles.push_back(tri);

				// build output vertices
				for(int c = 0; c < 3; c++){
					CornerRef ref = tri.c[c];
					char keybuf[96];
					snprintf(keybuf, sizeof(keybuf), "%d/%d/%d", ref.v, ref.t, ref.n);
					std::string key = keybuf;
					std::map<std::string, int>::iterator it = vertMap.find(key);
					int outIdx;
					if(it != vertMap.end()){
						outIdx = it->second;
					} else {
						OutVertex ov;
						ov.pos = positions[ref.v];
						ov.normal.x = ov.normal.y = ov.normal.z = 0.0f;
						ov.uv.u = ov.uv.v = 0.0f;
						if(ref.t >= 0 && ref.t < (int)texCoords.size()) ov.uv = texCoords[ref.t];
						if(ref.n >= 0 && ref.n < (int)normals.size()) ov.normal = normals[ref.n];
						outVerts.push_back(ov);
						outIdx = (int)outVerts.size() - 1;
						vertMap[key] = outIdx;
					}
					outIndices.push_back((unsigned int)outIdx);
				}
			}
		} else if(StartsWith(std::string(s), "usemtl")){
			std::string mname = Trim(std::string(s).substr(6));
			std::map<std::string, int>::iterator it = matByName.find(mname);
			if(it != matByName.end()){
				curMaterial = it->second;
			} else {
				MaterialInfo mi;
				mi.name = mname;
				materials.push_back(mi);
				curMaterial = (int)materials.size() - 1;
				matByName[mname] = curMaterial;
			}
		} else if(StartsWith(std::string(s), "mtllib")){
			std::string mtlfile = Trim(std::string(s).substr(6));
			size_t sp = mtlfile.find_first_of(" \t");
			if(sp != std::string::npos) mtlfile = mtlfile.substr(0, sp);
			bool absolute = !mtlfile.empty() && (mtlfile[0] == '/' || mtlfile[0] == '\\' ||
			                 (mtlfile.size() > 1 && mtlfile[1] == ':'));
			std::string full = absolute ? mtlfile : (objDir + "/" + mtlfile);
			ParseMTL(full, materials, matByName);
			if(curMaterial >= (int)materials.size()) curMaterial = 0;
		}
		// 'o', 'g', 's', 'l' etc are ignored
	}
	fclose(f);

	if(positions.empty() || triangles.empty() || outVerts.empty()){
		debug("CustomObjImporter: %s has no geometry\n", path);
		return -1;
	}

	if(outIndices.size() != triangles.size() * 3){
		debug("CustomObjImporter: internal index mismatch\n");
		return -1;
	}

	// generate smooth normals when file had none
	if(!sawNormals){
		for(size_t i = 0; i < outVerts.size(); i++){
			outVerts[i].normal.x = outVerts[i].normal.y = outVerts[i].normal.z = 0.0f;
		}
		for(size_t t = 0; t < triangles.size(); t++){
			unsigned int i0 = outIndices[t*3+0];
			unsigned int i1 = outIndices[t*3+1];
			unsigned int i2 = outIndices[t*3+2];
			RwV3d &a = outVerts[i0].pos;
			RwV3d &b = outVerts[i1].pos;
			RwV3d &c = outVerts[i2].pos;
			float e1x = b.x - a.x, e1y = b.y - a.y, e1z = b.z - a.z;
			float e2x = c.x - a.x, e2y = c.y - a.y, e2z = c.z - a.z;
			float nx = e1y*e2z - e1z*e2y;
			float ny = e1z*e2x - e1x*e2z;
			float nz = e1x*e2y - e1y*e2x;
			// area-weighted accumulate
			outVerts[i0].normal.x += nx; outVerts[i0].normal.y += ny; outVerts[i0].normal.z += nz;
			outVerts[i1].normal.x += nx; outVerts[i1].normal.y += ny; outVerts[i1].normal.z += nz;
			outVerts[i2].normal.x += nx; outVerts[i2].normal.y += ny; outVerts[i2].normal.z += nz;
		}
	}
	// normalise normals, guard zero-length
	for(size_t i = 0; i < outVerts.size(); i++){
		float nx = outVerts[i].normal.x, ny = outVerts[i].normal.y, nz = outVerts[i].normal.z;
		float len = sqrtf(nx*nx + ny*ny + nz*nz);
		if(len > 1e-8f){ nx /= len; ny /= len; nz /= len; }
		else { nx = 0.0f; ny = 0.0f; nz = 1.0f; }
		outVerts[i].normal.x = nx; outVerts[i].normal.y = ny; outVerts[i].normal.z = nz;
	}

	// build materials
	int numMaterials = (int)materials.size();
	if(numMaterials < 1) numMaterials = 1;
	std::vector<RpMaterial*> rwMaterials;
	for(int m = 0; m < numMaterials; m++){
		RpMaterial *mat = RpMaterialCreate();
		RwRGBA col;
		col.red = materials[m].color.red;
		col.green = materials[m].color.green;
		col.blue = materials[m].color.blue;
		col.alpha = 255;
		RpMaterialSetColor(mat, &col);
		if(!materials[m].texture.empty()){
			RwTexture *tex = RwTextureRead(materials[m].texture.c_str(), nil);
			if(tex) RpMaterialSetTexture(mat, tex);
		}
		rwMaterials.push_back(mat);
	}

	// sanitize triangle material indices
	for(size_t t = 0; t < triangles.size(); t++){
		if(triangles[t].material < 0 || triangles[t].material >= numMaterials)
			triangles[t].material = 0;
	}

	RwUInt32 format = rpGEOMETRYPOSITIONS | rpGEOMETRYNORMALS | rpGEOMETRYLIGHT |
	                  rpGEOMETRYMODULATEMATERIALCOLOR;
	if(sawTexCoords) format |= rpGEOMETRYTEXTURED;

	// RenderWare uses 16-bit vertex indices
	if(outVerts.size() > 65535){
		debug("CustomObjImporter: %s has %d verts (>65535), cannot build geometry\n",
		      path, (int)outVerts.size());
		for(size_t m = 0; m < rwMaterials.size(); m++) RpMaterialDestroy(rwMaterials[m]);
		return -1;
	}

	RpGeometry *geo = RpGeometryCreate((RwInt32)outVerts.size(), (RwInt32)triangles.size(), format);
	if(geo == nil){
		for(size_t m = 0; m < rwMaterials.size(); m++) RpMaterialDestroy(rwMaterials[m]);
		return -1;
	}

	RpGeometryLock(geo, rpGEOMETRYLOCKALL);

	RpMorphTarget *mt = RpGeometryGetMorphTarget(geo, 0);
	RwV3d *verts = RpMorphTargetGetVertices(mt);
	RwV3d *norms = RpMorphTargetGetVertexNormals(mt);
	RwTexCoords *uvs = (format & rpGEOMETRYTEXTURED) ? RpGeometryGetVertexTexCoords(geo, rwTEXTURECOORDINATEINDEX0) : nil;

	for(size_t i = 0; i < outVerts.size(); i++){
		verts[i] = outVerts[i].pos;
		if(norms) norms[i] = outVerts[i].normal;
		if(uvs){ uvs[i].u = outVerts[i].uv.u; uvs[i].v = outVerts[i].uv.v; }
	}

	RpTriangle *tris = RpGeometryGetTriangles(geo);
	for(size_t t = 0; t < triangles.size(); t++){
		unsigned int i0 = outIndices[t*3+0];
		unsigned int i1 = outIndices[t*3+1];
		unsigned int i2 = outIndices[t*3+2];
		RpGeometryTriangleSetVertexIndices(geo, &tris[t], (RwUInt16)i0, (RwUInt16)i1, (RwUInt16)i2);
		RpGeometryTriangleSetMaterial(geo, &tris[t], rwMaterials[triangles[t].material]);
	}

	RpGeometryUnlock(geo);

	// bounding sphere
	RwSphere sphere;
	RpMorphTargetCalcBoundingSphere(mt, &sphere);
	RpMorphTargetSetBoundingSphere(mt, &sphere);

	// our own refs no longer needed; geometry keeps its own
	for(size_t m = 0; m < rwMaterials.size(); m++) RpMaterialDestroy(rwMaterials[m]);

	// build atomic + clump
	RwFrame *atomicFrame = RwFrameCreate();
	RpAtomic *atomic = RpAtomicCreate();
	RpAtomicSetGeometry(atomic, geo, 0);
	RpAtomicSetFrame(atomic, atomicFrame);
	RpGeometryDestroy(geo);	// atomic holds a ref

	RwFrame *clumpFrame = RwFrameCreate();
	RpClump *clump = RpClumpCreate();
	RpClumpSetFrame(clump, clumpFrame);
	RwFrameAddChild(clumpFrame, atomicFrame);
	RpClumpAddAtomic(clump, atomic);

	std::string modelName;
	if(name) modelName = name;
	else modelName = StripExtension(BaseName(path));
	if(modelName.empty()) modelName = "customobj";

	if(colMin.x > colMax.x){ colMin = CVector(0,0,0); colMax = CVector(0,0,0); }

	int id = RegisterClump(clump, modelName.c_str(), colMin, colMax);
	if(id < 0) return -1;

	debug("CustomObjImporter: loaded %s as model %d (%d tris, %d verts, %d materials)\n",
	      path, id, (int)triangles.size(), (int)outVerts.size(), numMaterials);
	return id;
}

int CCustomObjImporter::LoadAllFromFolder(const char *folder)
{
	if(folder == nil) return 0;
	int count = 0;

	std::string pattern = std::string(folder) + "/*.obj";
	WIN32_FIND_DATA fd;
	HANDLE h = FindFirstFile(pattern.c_str(), &fd);
	if(h != INVALID_HANDLE_VALUE && h != nil){
		do {
			std::string fname = fd.cFileName;
			if(fname.empty() || fname[0] == '.') continue;
			if(!HasExtensionCI(fname, ".obj")) continue;
			std::string full = std::string(folder) + "/" + fname;
			if(LoadOBJ(full.c_str(), nil) >= 0) count++;
		} while(FindNextFile(h, &fd));
		FindClose(h);
	}
	return count;
}

CObject *CCustomObjImporter::SpawnObject(int modelId, const CVector &pos)
{
	if(modelId < 0 || modelId >= MODELINFOSIZE) return nil;
	if(CModelInfo::GetModelInfo(modelId) == nil) return nil;

	CObject *obj = new CObject(modelId, true);
	if(obj == nil) return nil;
	obj->ObjectCreatedBy = GAME_OBJECT;
	obj->SetPosition(pos);
	obj->GetMatrix().UpdateRW();
	CWorld::Add(obj);
	return obj;
}

CObject *CCustomObjImporter::LoadAndSpawn(const char *path, const CVector &pos)
{
	int id = LoadOBJ(path, nil);
	if(id < 0) return nil;
	return SpawnObject(id, pos);
}

void CCustomObjImporter::Initialise(void)
{
	const char *root = CFileMgr::GetRootDirName();
	if(root == nil || root[0] == '\0') root = ".";
	size_t rl = strlen(root);
	const char *sep = (rl > 0 && (root[rl-1] == '/' || root[rl-1] == '\\')) ? "" : "/";

	char folder[MAX_PATH];
	int n = 0;

	// <root>/CUSTOMOBJ
	snprintf(folder, sizeof(folder), "%s%sCUSTOMOBJ", root, sep);
	n = LoadAllFromFolder(folder);
	// lowercase variant
	if(n == 0){
		snprintf(folder, sizeof(folder), "%s%scustomobj", root, sep);
		n = LoadAllFromFolder(folder);
	}
	// relative to process working directory (already the game root)
	if(n == 0) n = LoadAllFromFolder("CUSTOMOBJ");
	if(n == 0) n = LoadAllFromFolder("customobj");

	if(n > 0){
		char msg[128];
		snprintf(msg, sizeof(msg), "CustomObjImporter: %d custom object(s) loaded", n);
		cprintf("%s", msg);
		debug("%s\n", msg);
	}
}
