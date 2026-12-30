#include "modding.h"
#include "recompconfig.h"

#include "system/graphic.h"
#include "system/sceneGraph.h"

extern u16 sceneNodeCounter;
extern SceneNode sceneNodes[MAX_SCENE_NODES];

static f32 getZoom(void) {
    return (f32)(recomp_get_config_double("camera_fov") / 33.0);
}

RECOMP_HOOK("setupCameraMatrices")
void applyFov(Gfx* dl, Camera* camera, SceneMatrices* matrices) {
    f32 zoom = getZoom();

    camera->l = -160.0f * zoom;
    camera->r = 160.0f * zoom;
    camera->t = -120.0f * zoom;
    camera->b = 120.0f * zoom;
}

RECOMP_HOOK("renderSceneGraph")
void keepUiScale(Gfx* dl, SceneMatrices* matrices) {
    f32 zoom = getZoom();
    u16 i;

    for (i = 0; i < sceneNodeCounter; i++) {
        SceneNode* node = &sceneNodes[i];

        if (!(node->flags & SCENE_NODE_ACTIVE) ||
            !(node->flags & SCENE_NODE_TRANSFORM_EXEMPT)) {
            continue;
        }

        node->positions.x *= zoom;
        node->positions.y *= zoom;

        if (node->flags & SCENE_NODE_UPDATE_SCALE) {
            node->scaling.x *= zoom;
            node->scaling.y *= zoom;
        } else {
            node->flags |= SCENE_NODE_UPDATE_SCALE;
            node->scaling.x = zoom;
            node->scaling.y = zoom;
            node->scaling.z = 1.0f;
        }
    }
}
