#ifndef __GTA_CUSTOMOBJIMPORTER_H__
#define __GTA_CUSTOMOBJIMPORTER_H__

#include "common.h"

class CObject;

// Importer for custom world objects from Wavefront OBJ (.obj) files.
//
// A loaded OBJ is turned into a single RenderWare clump wrapped in a
// CSimpleModelInfo registered under a freshly allocated model id.  The
// model can then be instanced any number of times with SpawnObject(),
// exactly like a stock game object.  Triangles are grouped per material,
// normals are taken from vn if present (smooth normals are generated
// otherwise) and texture coordinates from vt.  Materials are read from
// the referenced .mtl file (Kd colour, optional map_Kd texture name
// resolved through the game's normal texture pipeline, i.e. a loaded
// TXD / bundled texture).  A simple box + sphere collision model is
// generated automatically from the mesh bounds.
//
// "and so on": CSimpleModelInfo models registered here behave like any
// other model, so they can also be used with CObject::CObject(id, true),
// CStreaming, scripts, etc.  LoadAllFromFolder() picks up every *.obj
// in a folder automatically.

class CCustomObjImporter
{
public:
	// Parse `path` and register a new custom model. Returns the model id
	// (>= 0) or -1 on failure. `name` may be nil to derive from filename.
	static int LoadOBJ(const char *path, const char *name = nil);

	// Register an already built clump under a fresh model id. Takes over
	// ownership of `clump`. Returns model id or -1.
	static int RegisterClump(RpClump *clump, const char *name,
	                         const CVector &colMin, const CVector &colMax);

	// Load every *.obj in `folder`. Returns number registered.
	static int LoadAllFromFolder(const char *folder);

	// Create an in-world object for `modelId` at `pos`. Returns nil on failure.
	static CObject *SpawnObject(int modelId, const CVector &pos);

	// One-shot convenience: LoadOBJ + SpawnObject.
	static CObject *LoadAndSpawn(const char *path, const CVector &pos);

	// Called once after RenderWare is up; scans <root>/CUSTOMOBJ and
	// <root>/customobj for *.obj files.
	static void Initialise(void);

	// Highest model id handed out so far + 1 accounting; -1 if none.
	static int GetNextModelId(void) { return ms_nextModelId; }

private:
	static int AllocModelId(void);

	static int ms_nextModelId;
	static int ms_numCustomModels;
};

#endif // __GTA_CUSTOMOBJIMPORTER_H__
