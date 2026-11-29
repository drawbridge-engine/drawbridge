#include <editorui/editorui.hpp>
#include <utils/debug.hpp>
#include <entity.hpp>
#include <component/modeldraw.hpp>
#include <renderer.hpp>
#include <imgui/imgui_internal.h>
#include <utils/logger.hpp>
#include <utils/debug.hpp>
#include <resources.hpp>

using namespace Engine;

void consoleLog(std::string log) {
    EditorUI::logLines.push_back(log);
}

void EditorUI::init() {
    // make the ui cam

    // imgui's context is within libengine.dll/so, so we need to make sure
    // we are using the correct context.
    ImGui::SetCurrentContext(Debug::DebugUI::get().getImGuiContext());
    
    m_projectDir = ResourceManager::getBinaryDir().generic_string() + '/' + resource_defaultProjectDir;
    if (!std::filesystem::exists(m_projectDir)) {
        if (std::error_code ec; !std::filesystem::create_directory(m_projectDir, ec)) {
            log().logError("Failed to create directory '{}'! Error: {}", m_projectDir.generic_string(), ec.message());
        }
        else {
            log().logInfo("Created new project directory at {}.", m_projectDir.generic_string());
        }

    }


    // start copying the logger logs 
    // TODO : rename this function lol
    Logging::Logger::copyLog = consoleLog;
    log().logInfo("Begun log intercepting.");

    m_uiCam = Entity::create("__EditorCam")->addComponent<Camera>();
    m_uiCam->m_clearCol = fm::col(0.1f, 0.1f, 0.1f, 1.0f);
    
    m_uiCam->getEntity()->transform.addPosition({0, 1, -3});
    m_uiCam->getEntity()->transform.addRotationX(10);

    Renderer::get().setWndSize({1920, 1080});
    Renderer::get().m_drawView = false; 

    m_uiCam->m_framebuffer->m_postProcessSteps.push_back(ShaderProgram::createProgramFromPath("sharedassets=>shaders/postprocess.glsl"));
    m_uiCam->m_framebuffer->setResizeWithWnd(false);


    // get a ptr to the imgui io (shortcut really)
    m_io = &Debug::DebugUI::get().getIO();

    glEnable(GL_LINE_SMOOTH);

    auto worldGrid = Entity::create("__Editor_WorldGrid")->addComponent<ModelDraw>();
    worldGrid->m_renderData.m_cullFaceEnabled = false;
    worldGrid->m_model = Model::primitive(Primitive::Plane);
    worldGrid->m_material->m_program = ShaderProgram::createProgramFromPath("sharedassets=>shaders/shader_world_grid.glsl");
    worldGrid->m_material->m_data.m_hasTransparency = true;

    auto worldGridEntity = worldGrid->getEntity();
    worldGridEntity->transform.setScale({500.f, 500.f, 1.f});
    worldGridEntity->transform.setRotationX(-90.f);

    log().logInfo("WorldGrid: {}", worldGridEntity->m_name);

    /*
    // TESTING
    auto cube = Entity::create("Cube")->addComponent<ModelDraw>();
    cube->m_model = Model::primitive(Primitive::Cube);
    cube->m_material->setAlbedoTx(Texture2D::createTextureFromPath("sharedassets=>textures/me trying to flirt.png"));

    cube->getEntity().addChild(Entity::create("TestChild"));

    log().logInfo("Trying to serialise resource...");
    ResourceManager::saveResource(&cube->getEntity(), proj_"entity.meta");
    */

    //log().logInfo("Trying to deserialise resource...");
    auto e = ResourceManager::loadResource<Entity>(proj_"entity.meta");
}

void EditorUI::lateUpdate(double delta) {

    ImGuiWindowFlags flags = {
          ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoTitleBar
        | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoScrollWithMouse
        | ImGuiWindowFlags_NoCollapse
    };

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    auto dockerID = ImGui::GetID("EditorDockspace");

    if (!ImGui::DockBuilderGetNode(dockerID)) {
        // clear out any existing layout states for this ID
        ImGui::DockBuilderRemoveNode(dockerID); 
        ImGui::DockBuilderAddNode(dockerID, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockerID, ImGui::GetWindowSize());

        ImGuiID dockIDMain = dockerID;
        ImGuiID dockIDLeft;
        ImGuiID dockIDBottom;
        ImGuiID dockIDRight;

        ImGui::DockBuilderSplitNode(dockIDMain, ImGuiDir_Right, 0.2f, &dockIDRight, &dockIDMain);
        ImGui::DockBuilderSplitNode(dockIDMain, ImGuiDir_Down, 0.2f, &dockIDBottom, &dockIDMain);
        ImGui::DockBuilderSplitNode(dockIDMain, ImGuiDir_Left, 0.2f, &dockIDLeft, &dockIDMain);

        // bind our specific window titles to these localized layout slots
        ImGui::DockBuilderDockWindow("WorldViewport", dockIDMain);
        ImGui::DockBuilderDockWindow("Console", dockIDBottom);
        ImGui::DockBuilderDockWindow("Hierarchy", dockIDLeft);
        ImGui::DockBuilderDockWindow("Properties", dockIDRight);

        ImGui::DockBuilderFinish(dockerID);
    }

    if (ImGui::DockSpaceOverViewport(dockerID, viewport)) {

        drawViewport(flags); // "Viewport"
        drawConsole(flags);
        Debug::DebugUI::get().drawPropertyEditor(); // "Tools"

    }
    // we bound textures via ID this frame (imgui did) 
    // so fix the texture unit state
    Texture2D::m_unitStateBroken = true;

}

void EditorUI::drawViewport(ImGuiWindowFlags flags) {

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::Begin("WorldViewport"), NULL, ImGuiWindowFlags_NoCollapse) {
        // get the window viewport available size
        ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();

        if (ImGui::IsWindowHovered()) {
            // allow mouse controls
        }

        // guard against collapsed windows
        if (viewportPanelSize.x > 0.0f && viewportPanelSize.y > 0.0f) {
            fm::uvec2 targetSize = {
                static_cast<uint32_t>(viewportPanelSize.x),
                static_cast<uint32_t>(viewportPanelSize.y)
            };

            // set the framebuffer size
            if (m_uiCam->m_framebuffer->setSize(targetSize)) {
                Renderer::get().m_viewportDirty = true;
            }

            // draw the camera view
            ImGui::Image(
                (ImTextureID)(intptr_t)m_uiCam->m_framebuffer->getRenderTexture()->getTextureID(),
                viewportPanelSize,
                ImVec2(0, 1),
                ImVec2(1, 0)
            );
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();

}

void EditorUI::drawConsole(ImGuiWindowFlags flags)
{
    static bool autoScroll = true;
    if (ImGui::Begin("Console"), NULL, ImGuiWindowFlags_NoCollapse) {

        ImGui::Checkbox("AutoScroll", &autoScroll);
        ImGui::BeginChild("Scroll");

        // get the window viewport available size
        ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();

        // guard against collapsed windows
        if (viewportPanelSize.x > 0.0f && viewportPanelSize.y > 0.0f) {
            fm::uvec2 targetSize = {
                static_cast<uint32_t>(viewportPanelSize.x),
                static_cast<uint32_t>(viewportPanelSize.y)
            };

            if(ImGui::BeginTable("ImGuiTable", 1, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {

                ImGui::PushStyleColor(ImGuiCol_TableRowBg,    ImVec4(0.25f, 0.25f, 0.25f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(0.20f, 0.20f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.8f, 0.8f, 0.8f, 1.f));

                ImGuiListClipper listClipper;
                listClipper.Begin(logLines.size());

                while(listClipper.Step())
                {
                    for (int i = listClipper.DisplayStart; i < listClipper.DisplayEnd; i++) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::Text(logLines[i].c_str());
                        
                    }
                }
                listClipper.End();

                if (autoScroll) {
                    ImGui::SetScrollHereY(0.0f);
                }

                ImGui::PopStyleColor();
                ImGui::PopStyleColor();
                ImGui::PopStyleColor();
                ImGui::EndTable();
            }
                
        }

        ImGui::EndChild();
    }
    ImGui::End();
}