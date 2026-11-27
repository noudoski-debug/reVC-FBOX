#ifndef __GTA_SKYBOX_H__
#define __GTA_SKYBOX_H__

// Proper 3D skybox for FBOX.
//
// Renders a large inward-facing cube centred on the camera with vertex
// colours taken from CTimeCycle (sky top / sky bottom), drawn first with
// depth writes disabled and no fog so it sits behind the world.  Optional
// cubemap/sky texture: assign SetTexture(); each face is UV-mapped.  Falls
// back to a vertical gradient when no texture is set.  Safe no-op indoors.
//
// Call CSkyBox::Render() at the start of sky rendering (CClouds::Render).

class CSkyBox
{
public:
	static bool ms_enabled;
	static float ms_size;			// half-extent in world units
	static RwTexture *ms_texture;	// optional; not owned

	static void SetTexture(RwTexture *tex) { ms_texture = tex; }
	static void SetEnabled(bool e) { ms_enabled = e; }
	static void SetSize(float s) { ms_size = s; }

	static void Render(void);
};

#endif // __GTA_SKYBOX_H__
