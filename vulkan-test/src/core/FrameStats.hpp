#pragma once

// Main-loop CPU phases for one frame, in milliseconds. Filled by
// Application::mainLoop(); the renderer's own breakdown of drawFrameMs lives
// in RenderStats.
//
// The phases should add up to roughly workMs. frameMs is larger than workMs by
// whatever the loop spends outside them (pollEvents, and under FIFO the
// present wait hidden inside drawFrame). When frameMs is pinned to the display
// refresh interval, you are vsync-bound and none of the other numbers matter
// until you turn vsync off.
struct FrameTimings {
    float frameMs = 0.0f;       // start of this iteration to start of the next
    float workMs = 0.0f;        // sum of the phases below

    float updateMs = 0.0f;      // beginUiFrame + UI widgets + input/camera
    float uploadMs = 0.0f;      // AssetManager::processGpuUploads + publishTexture
    float buildListMs = 0.0f;   // buildRenderList (includes culling)
    float drawFrameMs = 0.0f;   // Renderer::drawFrame, end to end
};
