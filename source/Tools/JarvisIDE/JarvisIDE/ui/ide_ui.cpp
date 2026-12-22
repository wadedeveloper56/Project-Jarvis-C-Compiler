#include "ide_ui.h"

#include <imgui.h>
#include <imgui_internal.h>

namespace
{
constexpr char kSolutionExplorerWindow[] = "Solution Explorer";
constexpr char kEditorWindow[] = "Editor";
constexpr char kOutputWindow[] = "Output";
constexpr char kProblemsWindow[] = "Problems";
constexpr char kDockspaceId[] = "JarvisWorkspaceDockspace";

const ImVec4 kTextColor{ 0.91f, 0.93f, 0.97f, 1.0f };
const ImVec4 kMutedTextColor{ 0.57f, 0.62f, 0.70f, 1.0f };
const ImVec4 kSurfaceColor{ 0.10f, 0.11f, 0.14f, 1.0f };
const ImVec4 kRaisedSurfaceColor{ 0.13f, 0.15f, 0.18f, 1.0f };
const ImVec4 kAccentColor{ 0.24f, 0.52f, 0.91f, 1.0f };
}

bool IdeUi::Initialize()
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	contextCreated_ = ImGui::GetCurrentContext() != nullptr;
	if (!contextCreated_)
	{
		return false;
	}

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
	io.IniFilename = nullptr;
	ApplyTheme();
	return true;
}

void IdeUi::Shutdown()
{
	if (contextCreated_)
	{
		ImGui::DestroyContext();
		contextCreated_ = false;
	}
}

void IdeUi::Draw()
{
	if (!contextCreated_)
	{
		return;
	}

	DrawMenuBar();
	DrawDockspace();
	DrawSolutionExplorer();
	DrawEditor();
	DrawOutput();
	DrawProblems();
}

void IdeUi::ApplyTheme()
{
	ImGui::StyleColorsDark();

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 5.0f;
	style.ChildRounding = 4.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 5.0f;
	style.ScrollbarRounding = 6.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;
	style.WindowPadding = ImVec2(10.0f, 9.0f);
	style.FramePadding = ImVec2(8.0f, 5.0f);
	style.ItemSpacing = ImVec2(8.0f, 7.0f);
	style.IndentSpacing = 18.0f;
	style.WindowBorderSize = 1.0f;
	style.FrameBorderSize = 0.0f;

	ImVec4* colors = style.Colors;
	colors[ImGuiCol_Text] = kTextColor;
	colors[ImGuiCol_TextDisabled] = kMutedTextColor;
	colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.082f, 0.105f, 1.0f);
	colors[ImGuiCol_ChildBg] = kSurfaceColor;
	colors[ImGuiCol_PopupBg] = ImVec4(0.11f, 0.12f, 0.15f, 0.98f);
	colors[ImGuiCol_Border] = ImVec4(0.22f, 0.24f, 0.28f, 1.0f);
	colors[ImGuiCol_FrameBg] = kRaisedSurfaceColor;
	colors[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.21f, 0.26f, 1.0f);
	colors[ImGuiCol_FrameBgActive] = ImVec4(0.20f, 0.25f, 0.32f, 1.0f);
	colors[ImGuiCol_TitleBg] = kSurfaceColor;
	colors[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.14f, 0.18f, 1.0f);
	colors[ImGuiCol_MenuBarBg] = ImVec4(0.09f, 0.10f, 0.13f, 1.0f);
	colors[ImGuiCol_ScrollbarBg] = ImVec4(0.07f, 0.08f, 0.10f, 1.0f);
	colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.24f, 0.27f, 0.32f, 1.0f);
	colors[ImGuiCol_CheckMark] = kAccentColor;
	colors[ImGuiCol_SliderGrab] = kAccentColor;
	colors[ImGuiCol_Button] = ImVec4(0.16f, 0.20f, 0.26f, 1.0f);
	colors[ImGuiCol_ButtonHovered] = ImVec4(0.21f, 0.29f, 0.40f, 1.0f);
	colors[ImGuiCol_ButtonActive] = ImVec4(0.17f, 0.34f, 0.55f, 1.0f);
	colors[ImGuiCol_Header] = ImVec4(0.16f, 0.22f, 0.30f, 1.0f);
	colors[ImGuiCol_HeaderHovered] = ImVec4(0.20f, 0.29f, 0.40f, 1.0f);
	colors[ImGuiCol_HeaderActive] = ImVec4(0.18f, 0.34f, 0.52f, 1.0f);
	colors[ImGuiCol_Separator] = ImVec4(0.22f, 0.25f, 0.30f, 1.0f);
	colors[ImGuiCol_SeparatorHovered] = kAccentColor;
	colors[ImGuiCol_SeparatorActive] = kAccentColor;
	colors[ImGuiCol_ResizeGrip] = ImVec4(0.24f, 0.52f, 0.91f, 0.25f);
	colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.24f, 0.52f, 0.91f, 0.70f);
	colors[ImGuiCol_ResizeGripActive] = kAccentColor;
	colors[ImGuiCol_Tab] = ImVec4(0.10f, 0.12f, 0.16f, 1.0f);
	colors[ImGuiCol_TabHovered] = ImVec4(0.20f, 0.31f, 0.46f, 1.0f);
	colors[ImGuiCol_TabSelected] = ImVec4(0.15f, 0.19f, 0.25f, 1.0f);
	colors[ImGuiCol_DockingPreview] = ImVec4(0.24f, 0.52f, 0.91f, 0.55f);
	colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.06f, 0.07f, 0.09f, 1.0f);
}

void IdeUi::DrawMenuBar()
{
	if (!ImGui::BeginMainMenuBar())
	{
		return;
	}

	if (ImGui::BeginMenu("File"))
	{
		ImGui::MenuItem("New File", "Ctrl+N", false, false);
		ImGui::MenuItem("Open Folder", "Ctrl+K Ctrl+O", false, false);
		ImGui::Separator();
		ImGui::MenuItem("Exit", nullptr, false, false);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Edit"))
	{
		ImGui::MenuItem("Undo", "Ctrl+Z", false, false);
		ImGui::MenuItem("Redo", "Ctrl+Y", false, false);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("View"))
	{
		ImGui::MenuItem("Solution Explorer", nullptr, false, false);
		ImGui::MenuItem("Output", nullptr, false, false);
		ImGui::MenuItem("Problems", nullptr, false, false);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Build"))
	{
		ImGui::MenuItem("Build", "Ctrl+Shift+B", false, false);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Help"))
	{
		ImGui::MenuItem("About Jarvis", nullptr, false, false);
		ImGui::EndMenu();
	}

	ImGui::EndMainMenuBar();
}

void IdeUi::DrawDockspace()
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImGuiID dockspaceId = ImGui::GetID(kDockspaceId);
	if (ImGui::DockBuilderGetNode(dockspaceId) == nullptr)
	{
		ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->WorkSize);

		ImGuiID solutionExplorerNode{};
		ImGuiID editorAndOutputNode{};
		ImGuiID outputNode{};
		ImGui::DockBuilderSplitNode(dockspaceId, ImGuiDir_Left, 0.23f, &solutionExplorerNode, &editorAndOutputNode);
		ImGui::DockBuilderSplitNode(editorAndOutputNode, ImGuiDir_Down, 0.25f, &outputNode, &editorAndOutputNode);
		ImGui::DockBuilderDockWindow(kSolutionExplorerWindow, solutionExplorerNode);
		ImGui::DockBuilderDockWindow(kEditorWindow, editorAndOutputNode);
		ImGui::DockBuilderDockWindow(kOutputWindow, outputNode);
		ImGui::DockBuilderDockWindow(kProblemsWindow, outputNode);
		ImGui::DockBuilderFinish(dockspaceId);
	}

	ImGui::DockSpaceOverViewport(dockspaceId, viewport, ImGuiDockNodeFlags_None);
}

void IdeUi::DrawSolutionExplorer()
{
	if (!ImGui::Begin(kSolutionExplorerWindow))
	{
		ImGui::End();
		return;
	}

	ImGui::TextColored(kAccentColor, "WORKSPACE");
	ImGui::Separator();
	ImGui::Spacing();
	ImGui::TextWrapped("No folder or solution is open.");
	ImGui::TextDisabled("Open a workspace to browse files and projects.");
	ImGui::End();
}

void IdeUi::DrawEditor()
{
	if (!ImGui::Begin(kEditorWindow))
	{
		ImGui::End();
		return;
	}

	ImGui::Text("Welcome to Jarvis");
	ImGui::Separator();
	ImGui::Spacing();
	ImGui::TextDisabled("A workspace-aware C++ development environment.");
	ImGui::Spacing();
	ImGui::BulletText("Open a folder or solution to get started.");
	ImGui::BulletText("Use the dockable panels to arrange your workspace.");
	ImGui::End();
}

void IdeUi::DrawOutput()
{
	if (!ImGui::Begin(kOutputWindow))
	{
		ImGui::End();
		return;
	}

	if (ImGui::BeginTabBar("OutputTabs"))
	{
		if (ImGui::BeginTabItem("Build"))
		{
			ImGui::TextDisabled("Build and tool output will appear here.");
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Debug"))
		{
			ImGui::TextDisabled("Debug output will appear here.");
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
}

void IdeUi::DrawProblems()
{
	if (!ImGui::Begin(kProblemsWindow))
	{
		ImGui::End();
		return;
	}

	ImGui::TextDisabled("No diagnostics to show.");
	ImGui::End();
}
